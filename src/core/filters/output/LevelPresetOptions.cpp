// SPDX-License-Identifier: GPL-3.0-or-later
#include "LevelPresetOptions.h"

#include <algorithm>
#include <cmath>

namespace output {
LevelPresetOptions::LevelPresetOptions(const QDomElement& el) {
  if (el.isNull() || el.attribute("version").toInt() != version) {
    return;
  }
  enabled = el.attribute("enabled") == "1";
  bool ok = false;
  const int l = el.attribute("lighten", "60").toInt(&ok);
  lighten = ok ? std::clamp(l, 0, 100) : 60;
  autoContrast = el.attribute("autoContrast", "1") == "1";
  const int m = el.attribute("midtones", "75").toInt(&ok);
  midtones = ok ? std::clamp(m, 0, 100) : 75;
  const int d = el.attribute("darkenInk", "0").toInt(&ok);
  darkenInk = ok ? std::clamp(d, 0, 100) : 0;
}

void LevelPresetOptions::appendXml(QDomDocument& doc, QDomElement& parent) const {
  if (!enabled) {
    return;
  }
  QDomElement el = doc.createElement("level-presets");
  el.setAttribute("version", version);
  el.setAttribute("enabled", "1");
  el.setAttribute("lighten", lighten);
  el.setAttribute("autoContrast", autoContrast ? "1" : "0");
  el.setAttribute("midtones", midtones);
  if (darkenInk != 0) {
    el.setAttribute("darkenInk", darkenInk);
  }
  parent.appendChild(el);
}

namespace levels {
std::array<unsigned char, 256> lut(int black, int white, double gamma) {
  black = std::clamp(black, 0, 254);
  white = std::clamp(white, black + 1, 255);
  if (!(gamma > 0) || !std::isfinite(gamma)) {
    gamma = 1.0;
  }
  std::array<unsigned char, 256> out{};
  for (int i = 0; i < 256; ++i) {
    const double t = std::clamp((i - black) / double(white - black), 0.0, 1.0);
    out[i] = static_cast<unsigned char>(std::clamp(std::floor(255.0 * std::pow(t, 1.0 / gamma) + 0.5), 0.0, 255.0));
  }
  return out;
}

double midtoneGamma(int amount) {
  amount = std::clamp(amount, 0, 100);
  if (amount == 0) {
    return 1.0;
  }
  // The handle sits at 128 of 255 for gamma 1 (Photoshop shows 1.00). Moved left to p, the
  // input p becomes output middle gray: (p / 255)^(1 / gamma) = 0.5.
  return std::log((128.0 - amount) / 255.0) / std::log(0.5);
}

AutoRange autoContrastRange(const std::array<qint64, 256>& histogram) {
  qint64 total = 0;
  for (qint64 n : histogram)
    total += n;
  AutoRange range;
  if (total <= 0) {
    range.black = fallbackBlack;
    range.fallback = true;
    return range;
  }
  const double clip = total * 0.0015;
  qint64 cum = 0;
  int black = 0;
  for (; black < 256; ++black) {
    cum += histogram[black];
    if (cum > clip)
      break;
  }
  cum = 0;
  int white = 0;
  for (; white < 256; ++white) {
    cum += histogram[white];
    if (cum >= total - clip)
      break;
  }
  black = std::min(black, 255);
  white = std::min(white, 255);
  // Text pages measure about 40-60. A blank page has only paper to measure, which would be
  // stretched to black; it gets the typical black point instead.
  if (black > 110 || white - black < 64) {
    range.black = fallbackBlack;
    range.white = std::max(white, fallbackBlack + 64);
    range.fallback = true;
    return range;
  }
  range.black = black;
  range.white = white;
  return range;
}

namespace {
bool isGrayTable(const QVector<QRgb>& table) {
  for (int i = 0; i < table.size(); ++i) {
    if (qRed(table[i]) != qGreen(table[i]) || qGreen(table[i]) != qBlue(table[i]))
      return false;
  }
  return true;
}

bool isBitonal(const QImage& image) {
  return image.format() == QImage::Format_Mono || image.format() == QImage::Format_MonoLSB;
}

QImage asRgb(const QImage& image) {
  if (image.format() == QImage::Format_RGB32 || image.format() == QImage::Format_ARGB32)
    return image;
  return image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);
}

// Every channel value counted once (gray images: each pixel once), as Photoshop's
// monochromatic Auto Contrast does.
std::array<qint64, 256> histogramOf(const QImage& image) {
  std::array<qint64, 256> h{};
  if (image.format() == QImage::Format_Indexed8 || image.format() == QImage::Format_Grayscale8) {
    std::array<qint64, 256> idx{};
    for (int y = 0; y < image.height(); ++y) {
      const uchar* line = image.constScanLine(y);
      for (int x = 0; x < image.width(); ++x)
        ++idx[line[x]];
    }
    if (image.format() == QImage::Format_Grayscale8)
      return idx;
    const auto table = image.colorTable();
    const bool gray = isGrayTable(table);
    for (int i = 0; i < 256 && i < table.size(); ++i) {
      if (!idx[i])
        continue;
      if (gray) {
        h[qGray(table[i])] += idx[i];
      } else {
        h[qRed(table[i])] += idx[i];
        h[qGreen(table[i])] += idx[i];
        h[qBlue(table[i])] += idx[i];
      }
    }
    return h;
  }
  const QImage rgb = asRgb(image);
  for (int y = 0; y < rgb.height(); ++y) {
    const auto* line = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
    for (int x = 0; x < rgb.width(); ++x) {
      ++h[qRed(line[x])];
      ++h[qGreen(line[x])];
      ++h[qBlue(line[x])];
    }
  }
  return h;
}
}  // namespace

std::array<unsigned char, 256> pageLut(const QImage& image, const LevelPresetOptions& options, AutoRange* range) {
  const auto step1 = lut(0, 255 - std::clamp(options.lighten, 0, 100), 1.0);
  const double gamma = midtoneGamma(options.midtones);
  std::array<unsigned char, 256> step2;
  if (options.autoContrast) {
    const auto before = histogramOf(image);
    std::array<qint64, 256> after{};
    for (int i = 0; i < 256; ++i)
      after[step1[i]] += before[i];
    const AutoRange found = autoContrastRange(after);
    if (range)
      *range = found;
    step2 = lut(found.black, found.white, gamma);
  } else {
    if (range)
      *range = AutoRange();
    step2 = lut(0, 255, gamma);
  }
  std::array<unsigned char, 256> out{};
  for (int i = 0; i < 256; ++i)
    out[i] = step2[step1[i]];
  return out;
}

QImage apply(const QImage& image, const std::array<unsigned char, 256>& map) {
  if (image.isNull() || isBitonal(image)) {
    return image;
  }
  if (image.format() == QImage::Format_Grayscale8
      || (image.format() == QImage::Format_Indexed8 && isGrayTable(image.colorTable())
          && image.colorTable().size() == 256 && [&] {
               const auto t = image.colorTable();
               for (int i = 0; i < 256; ++i)
                 if (qGray(t[i]) != i)
                   return false;
               return true;
             }())) {
    // STA's linear gray palette stays as it is; the pixel values change.
    QImage out = image.copy();
    for (int y = 0; y < out.height(); ++y) {
      uchar* line = out.scanLine(y);
      for (int x = 0; x < out.width(); ++x)
        line[x] = map[line[x]];
    }
    return out;
  }
  if (image.format() == QImage::Format_Indexed8) {
    QImage out = image.copy();
    auto table = out.colorTable();
    for (QRgb& c : table)
      c = qRgba(map[qRed(c)], map[qGreen(c)], map[qBlue(c)], qAlpha(c));
    out.setColorTable(table);
    return out;
  }
  QImage out = asRgb(image).copy();
  for (int y = 0; y < out.height(); ++y) {
    auto* line = reinterpret_cast<QRgb*>(out.scanLine(y));
    for (int x = 0; x < out.width(); ++x) {
      const QRgb c = line[x];
      line[x] = qRgba(map[qRed(c)], map[qGreen(c)], map[qBlue(c)], qAlpha(c));
    }
  }
  out.setDotsPerMeterX(image.dotsPerMeterX());
  out.setDotsPerMeterY(image.dotsPerMeterY());
  return out;
}
namespace {
// Brightness as Qt's qGray weighs it, and per brightness the factor the colour is scaled by.
std::array<double, 256> inkFactors(int amount) {
  const double s = std::clamp(amount, 0, 100) / 100.0;
  std::array<double, 256> factor{};
  for (int l = 0; l < 256; ++l) {
    if (l == 0 || l >= inkKnee) {
      factor[l] = 1.0;
      continue;
    }
    const double t = 1.0 - double(l) / inkKnee;
    factor[l] = (l - s * l * t * t) / l;
  }
  return factor;
}

inline uchar scaled(int value, double factor) {
  return static_cast<uchar>(std::clamp(int(std::floor(value * factor + 0.5)), 0, 255));
}
}  // namespace

QImage darkenInk(const QImage& image, int amount) {
  if (amount <= 0 || image.isNull() || isBitonal(image)) {
    return image;
  }
  const auto factor = inkFactors(amount);
  if (image.format() == QImage::Format_Grayscale8 || image.format() == QImage::Format_Indexed8) {
    const bool gray = image.format() == QImage::Format_Grayscale8 || isGrayTable(image.colorTable());
    QImage out = image.copy();
    if (gray && image.format() == QImage::Format_Indexed8) {
      // The gray palette stays linear; pixel values change through the palette's gray level.
      const auto table = image.colorTable();
      std::array<uchar, 256> map{};
      for (int i = 0; i < 256; ++i) {
        const int l = i < table.size() ? qGray(table[i]) : i;
        map[i] = scaled(l, factor[l]);
      }
      for (int y = 0; y < out.height(); ++y) {
        uchar* line = out.scanLine(y);
        for (int x = 0; x < out.width(); ++x)
          line[x] = map[line[x]];
      }
      return out;
    }
    if (gray) {
      for (int y = 0; y < out.height(); ++y) {
        uchar* line = out.scanLine(y);
        for (int x = 0; x < out.width(); ++x)
          line[x] = scaled(line[x], factor[line[x]]);
      }
      return out;
    }
    auto table = out.colorTable();
    for (QRgb& c : table) {
      const double f = factor[qGray(c)];
      c = qRgba(scaled(qRed(c), f), scaled(qGreen(c), f), scaled(qBlue(c), f), qAlpha(c));
    }
    out.setColorTable(table);
    return out;
  }
  QImage out = asRgb(image).copy();
  for (int y = 0; y < out.height(); ++y) {
    auto* line = reinterpret_cast<QRgb*>(out.scanLine(y));
    for (int x = 0; x < out.width(); ++x) {
      const QRgb c = line[x];
      const double f = factor[qGray(c)];
      if (f != 1.0)
        line[x] = qRgba(scaled(qRed(c), f), scaled(qGreen(c), f), scaled(qBlue(c), f), qAlpha(c));
    }
  }
  out.setDotsPerMeterX(image.dotsPerMeterX());
  out.setDotsPerMeterY(image.dotsPerMeterY());
  return out;
}

QImage applyPage(const QImage& image, const std::array<unsigned char, 256>& lut, const LevelPresetOptions& options) {
  return darkenInk(apply(image, lut), options.darkenInk);
}
}  // namespace levels
}  // namespace output
