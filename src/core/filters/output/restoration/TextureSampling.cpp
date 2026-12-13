// SPDX-License-Identifier: GPL-3.0-or-later
#include <Constants.h>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <array>
#include <cmath>
#include <opencv2/imgproc.hpp>
#include <stdexcept>
#include <tuple>
#include "PerformanceDiagnostics.h"
#include "TextureFill.h"
#include "TextureFillError.h"

namespace output {
std::vector<QPolygonF> findMarginTextureSources(const QImage& input,
                                                const QPolygonF& target,
                                                double ppm,
                                                const std::function<void()>& cancel,
                                                const QImage& missingPaper) {
  PerformanceDiagnostics::Scope timing("texture.sample.search");
  auto check = [&] {
    if (cancel)
      cancel();
  };
  check();
  if (input.isNull())
    throw std::runtime_error("Automatic texture: no page image available.");
  if (ppm <= 0)
    ppm = input.dotsPerMeterX() > 0 ? input.dotsPerMeterX() / 1000. : 300. / constants::INCH2MM;
  const QImage image = input.convertToFormat(QImage::Format_RGB32);
  const double scale = std::min(1., 1200. / std::max(image.width(), image.height()));
  const QImage small
      = image.scaled(std::max(1, qRound(image.width() * scale)), std::max(1, qRound(image.height() * scale)),
                     Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
  const int w = small.width(), h = small.height();
  const double sx = double(w) / image.width(), sy = double(h) / image.height();
  QTransform map;
  map.scale(sx, sy);
  // A repair is not a dirt mask: read the immutable page even underneath fills.
  std::vector<int> levels;
  for (int y = 0; y < h; y += 3) {
    check();
    for (int x = 0; x < w; x += 3)
      levels.push_back(qGray(small.pixel(x, y)));
  }
  std::sort(levels.begin(), levels.end());
  int lo = levels[levels.size() * 60 / 100], hi = levels[levels.size() * 85 / 100];
  if (hi < 45) {
    lo = levels[levels.size() * 90 / 100];
    hi = levels[levels.size() * 97 / 100];
  }
  lo = std::max(lo, hi - 24);
  cv::Vec3d reference(0, 0, 0);
  int count = 0;
  for (int y = 0; y < h; y += 3)
    for (int x = 0; x < w; x += 3) {
      auto p = small.pixel(x, y);
      int g = qGray(p);
      if (g >= lo && g <= hi) {
        reference += cv::Vec3d(qBlue(p), qGreen(p), qRed(p));
        ++count;
      }
    }
  if (!count || hi < 45)
    throw std::runtime_error("Automatic texture: cannot identify clean paper. Select a source manually.");
  reference /= count;
  const double luminance = (reference[2] * 11 + reference[1] * 16 + reference[0] * 5) / 32;
  // Ink, spots and stains differ from the paper around them. Compare with the local paper tone,
  // so margins that shade lighter or darker across the page still count as clean paper.
  cv::Mat gray(h, w, CV_32F);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x)
      gray.at<float>(y, x) = qGray(small.pixel(x, y));
  cv::Mat localTone;
  cv::GaussianBlur(gray, localTone, cv::Size(), std::max(1.5, 2.5 * ppm * std::sqrt(sx * sy)), 0,
                   cv::BORDER_REFLECT_101);
  auto badPixel = [&](QRgb p, float local) {
    const int g = qGray(p);
    return g < local - 36 || g > local + 36 || local < luminance - 60 || local > luminance + 50
           || std::abs(qBlue(p) - reference[0]) > 80 || std::abs(qGreen(p) - reference[1]) > 80
           || std::abs(qRed(p) - reference[2]) > 80;
  };
  auto localAt
      = [&](int x, int y) { return localTone.at<float>(std::min(h - 1, int(y * sy)), std::min(w - 1, int(x * sx))); };
  // Offcut has no scanned paper: whatever fills it (often one flat colour) must never be copied.
  const QImage missing
      = missingPaper.size() == input.size() ? missingPaper.convertToFormat(QImage::Format_Grayscale8) : QImage();
  const QImage missingSmall
      = missing.isNull() ? QImage() : missing.scaled(small.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
  cv::Mat bad(h, w, CV_8U);
  for (int y = 0; y < h; ++y) {
    if (y % 64 == 0)
      check();
    for (int x = 0; x < w; ++x)
      bad.at<uchar>(y, x) = badPixel(small.pixel(x, y), localTone.at<float>(y, x))
                            || (!missingSmall.isNull() && missingSmall.constScanLine(y)[x]);
  }
  cv::Mat badSum, sums, squares;
  cv::integral(bad, badSum, CV_32S);
  cv::Mat toneSum, toneSquares;
  cv::integral(localTone, toneSum, toneSquares, CV_64F, CV_64F);
  cv::Mat bgra(h, w, CV_8UC4, const_cast<uchar*>(small.constBits()), small.bytesPerLine()), bgr;
  cv::cvtColor(bgra, bgr, cv::COLOR_BGRA2BGR);
  cv::integral(bgr, sums, squares, CV_64F, CV_64F);
  QImage filled(small.size(), QImage::Format_Grayscale8);
  filled.fill(0);
  {
    QPainter p(&filled);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawPolygon(map.map(target), Qt::WindingFill);
  }
  const double area = cv::countNonZero(cv::Mat(h, w, CV_8U, filled.bits(), filled.bytesPerLine()));
  const double unit = ppm * std::sqrt(sx * sy),
               wanted = std::clamp(area * .15, std::max(144., 64 * unit * unit), std::max(144., 2500 * unit * unit));
  // The sample should look like the paper being replaced, not like the page as a whole: margins
  // are often darker (tanned) than the middle of the page. Measure the paper in and just around
  // the zone (its lighter, unmarked part); candidates are scored against that colour.
  cv::Vec3d zoneRef = reference;
  {
    cv::Mat around;
    cv::dilate(cv::Mat(h, w, CV_8U, filled.bits(), filled.bytesPerLine()), around,
               cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(2 * std::max(1, qRound(3 * unit)) + 1,
                                                                     2 * std::max(1, qRound(3 * unit)) + 1)));
    std::vector<float> zoneLevels;
    for (int y = 0; y < h; y += 2)
      for (int x = 0; x < w; x += 2)
        if (around.at<uchar>(y, x) && !(!missingSmall.isNull() && missingSmall.constScanLine(y)[x]))
          zoneLevels.push_back(gray.at<float>(y, x));
    if (zoneLevels.size() >= 40) {
      std::sort(zoneLevels.begin(), zoneLevels.end());
      const float zlo = zoneLevels[zoneLevels.size() * 40 / 100], zhi = zoneLevels[zoneLevels.size() * 85 / 100];
      cv::Vec3d total(0, 0, 0);
      int used = 0;
      for (int y = 0; y < h; y += 2)
        for (int x = 0; x < w; x += 2) {
          if (!around.at<uchar>(y, x) || (!missingSmall.isNull() && missingSmall.constScanLine(y)[x]))
            continue;
          const float g = gray.at<float>(y, x);
          if (g < zlo || g > zhi)
            continue;
          const auto p = small.pixel(x, y);
          total += cv::Vec3d(qBlue(p), qGreen(p), qRed(p));
          ++used;
        }
      if (used >= 20)
        zoneRef = total / double(used);
    }
  }
  auto sum = [](const cv::Mat& m, const QRect& r) {
    return m.at<cv::Vec3d>(r.y() + r.height(), r.x() + r.width()) - m.at<cv::Vec3d>(r.y(), r.x() + r.width())
           - m.at<cv::Vec3d>(r.y() + r.height(), r.x()) + m.at<cv::Vec3d>(r.y(), r.x());
  };
  std::vector<QSize> sizes;
  auto shape = [&](double a, double b) {
    QSize s(std::max(8, qRound(a * unit)), std::max(8, qRound(b * unit)));
    if (s.width() < w - 3 && s.height() < h - 3 && std::find(sizes.begin(), sizes.end(), s) == sizes.end())
      sizes.push_back(s);
  };
  for (double side : {50., 36., 26., 18., 12., 8., 4., 2.})
    shape(side, side);
  for (double narrow : {2., 4., 6., 10.})
    for (double length : {24., 48., 80., 120.}) {
      shape(narrow, length);
      shape(length, narrow);
    }
  // Margin-sized strips, so a large zone can take one big, detailed sample.
  for (double narrow : {12., 16., 20.})
    for (double length : {80., 120., 160.}) {
      shape(narrow, length);
      shape(length, narrow);
    }
  struct Candidate {
    double score;
    QRect rect;
  };
  std::vector<Candidate> candidates;
  // Distance to the zone itself, not its middle: the middle of a margin zone is the text block.
  cv::Mat outside, toTarget;
  cv::bitwise_not(cv::Mat(h, w, CV_8U, filled.bits(), filled.bytesPerLine()), outside);
  cv::distanceTransform(outside, toTarget, cv::DIST_L2, 3);
  for (auto size : sizes) {
    check();
    const int step = std::max({3, int(std::sqrt(double(w) * h / 6500)), std::min(size.width(), size.height()) / 4});
    for (int y = 1; y + size.height() < h; y += step) {
      check();
      for (int x = 1; x + size.width() < w; x += step) {
        const int x1 = x + size.width(), y1 = y + size.height();
        if (badSum.at<int>(y1, x1) - badSum.at<int>(y, x1) - badSum.at<int>(y1, x) + badSum.at<int>(y, x))
          continue;
        QRect rect(QPoint(x, y), size);
        double n = double(size.width()) * size.height();
        auto mean = sum(sums, rect) / n, variance = sum(squares, rect) / n;
        double color = 0, spread = 0;
        for (int c = 0; c < 3; ++c) {
          color += (mean[c] - zoneRef[c]) * (mean[c] - zoneRef[c]);
          spread += std::max(0., variance[c] - mean[c] * mean[c]);
        }
        if (spread > 3 * 18 * 18)
          continue;
        // Shading across the sample would be copied as blotches; keep its paper tone even.
        auto box = [&](const cv::Mat& m) {
          return m.at<double>(y + size.height(), x + size.width()) - m.at<double>(y, x + size.width())
                 - m.at<double>(y + size.height(), x) + m.at<double>(y, x);
        };
        const double toneMean = box(toneSum) / n, shading = std::max(0., box(toneSquares) / n - toneMean * toneMean);
        if (shading > 3 * 3)
          continue;
        const double away = toTarget.at<float>(std::min(h - 1, rect.center().y()), std::min(w - 1, rect.center().x()));
        // Tone like the paper being replaced counts for more than size: a large sample of lighter
        // paper from the middle of the page repairs a tanned margin worse than a small match.
        const double score = .25 * color + .08 * spread + 6 * shading + 12 * away / std::max(w, h)
                             + 160 * (1 - std::sqrt(std::min(n, wanted) / wanted));
        candidates.push_back({score, rect});
      }
    }
  }
  std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
    return std::make_tuple(a.score, a.rect.y(), a.rect.x(), a.rect.width(), a.rect.height())
           < std::make_tuple(b.score, b.rect.y(), b.rect.x(), b.rect.width(), b.rect.height());
  });
  std::vector<QPolygonF> result;
  std::vector<QRect> selected;
  double coverage = 0;
  quint64 inspected = 0;
  for (const auto& candidate : candidates) {
    check();
    const auto r = candidate.rect;
    bool overlap = false;
    for (auto s : selected)
      if (double(s.intersected(r).width()) * s.intersected(r).height()
          > .1 * std::min(double(s.width()) * s.height(), double(r.width()) * r.height())) {
        overlap = true;
        break;
      }
    if (overlap)
      continue;
    // The narrowest sample sets the quilting patch size; keep extras at least three quarters as wide as the best.
    if (!selected.empty()
        && 4 * std::min(r.width(), r.height()) < 3 * std::min(selected.front().width(), selected.front().height()))
      continue;
    // Cover every native pixel, including thin print that reduction could hide.
    QRect native(int(std::floor(r.x() / sx)), int(std::floor(r.y() / sy)), 0, 0);
    native.setRight(int(std::ceil((r.x() + r.width()) / sx)));
    native.setBottom(int(std::ceil((r.y() + r.height()) / sy)));
    native = native.intersected(image.rect());
    if (qint64(native.width()) * native.height() > 1500000)
      continue;
    // Allow isolated noise pixels (one per 2000), not marks.
    const qint64 allowed = qint64(native.width()) * native.height() / 2000;
    qint64 marks = 0;
    bool valid = true;
    for (int y = native.top(); y <= native.bottom() && valid; ++y) {
      if (y % 64 == 0)
        check();
      const auto* row = reinterpret_cast<const QRgb*>(image.constScanLine(y));
      const uchar* gone = missing.isNull() ? nullptr : missing.constScanLine(y);
      for (int x = native.left(); x <= native.right(); ++x) {
        ++inspected;
        if (gone && gone[x]) {
          valid = false;
          break;
        }
        if (badPixel(row[x], localAt(x, y)) && ++marks > allowed) {
          valid = false;
          break;
        }
      }
    }
    if (inspected > 32000000)
      break;
    if (!valid)
      continue;
    QRectF box(r.x() / sx, r.y() / sy, r.width() / sx, r.height() / sy);
    QPolygonF polygon{box.topLeft(), box.topRight(), box.bottomRight(), box.bottomLeft()};
    validateTextureSource(image.size(), target, polygon);
    result.push_back(polygon);
    selected.push_back(r);
    coverage += double(r.width()) * r.height();
    if (result.size() == 6 || coverage >= wanted)
      break;
  }
  if (result.empty())
    throw std::runtime_error("Automatic texture: no clean paper sample was found. Select a source manually.");
  if (qEnvironmentVariableIsSet("STA_TEXTURE_DONOR_REPORT")) {
    QJsonArray regions;
    for (auto polygon : result) {
      QJsonArray points;
      for (auto p : polygon)
        points.append(QJsonArray{p.x(), p.y()});
      regions.append(points);
    }
    QFile report(qEnvironmentVariable("STA_TEXTURE_DONOR_REPORT"));
    if (report.open(QIODevice::WriteOnly))
      report.write(
          QJsonDocument(QJsonObject{{"regions", regions}, {"native_pixels_inspected", qint64(inspected)}}).toJson());
  }
  timing.finish("complete", qint64(inspected * 4));
  return result;
}
QPolygonF findMarginTextureSource(const QImage& image,
                                  const QPolygonF& target,
                                  const std::vector<QPolygonF>&,
                                  double ppm) {
  return findMarginTextureSources(image, target, ppm).front();
}

// Preserve the established offcut preparation independently of interactive sampling.
QPolygonF findOffcutTextureSource(const QImage& image,
                                  const QPolygonF& target,
                                  const std::vector<QPolygonF>& exclusions,
                                  double pixelsPerMM,
                                  const std::function<void()>& cancel) {
  if (cancel)
    cancel();
  if (image.isNull())
    throw std::runtime_error("Automatic texture: no page image available.");
  if (pixelsPerMM <= 0)
    pixelsPerMM = image.dotsPerMeterX() > 0 ? image.dotsPerMeterX() / 1000.0 : 300.0 / constants::INCH2MM;
  double scale = std::min(1.0, 1200.0 / std::max(image.width(), image.height()));
  QImage small = image
                     .scaled(std::max(1, qRound(image.width() * scale)), std::max(1, qRound(image.height() * scale)),
                             Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                     .convertToFormat(QImage::Format_RGB32);
  const double sx = double(small.width()) / image.width(), sy = double(small.height()) / image.height();
  QTransform map;
  map.scale(sx, sy);
  const int w = small.width(), h = small.height(), pad = std::max(2, qRound(2 * pixelsPerMM * scale));
  QImage blocked(small.size(), QImage::Format_Grayscale8);
  blocked.fill(0);
  {
    QPainter p(&blocked);
    p.setBrush(Qt::white);
    p.setPen(QPen(Qt::white, 2 * pad));
    p.drawPolygon(map.map(target));
    for (const auto& zone : exclusions)
      p.drawPolygon(map.map(zone));
  }
  // Estimate nearby paper using the upper-middle luminance range, ignoring ink
  // and the bright tail containing staple holes. Fall back to the page if needed.
  QRect local = map.map(target)
                    .boundingRect()
                    .adjusted(-4 * pad, -4 * pad, 4 * pad, 4 * pad)
                    .toAlignedRect()
                    .intersected(small.rect());
  std::vector<int> levels;
  auto collect = [&](QRect area) {
    for (int y = area.top(); y <= area.bottom(); y += 2)
      for (int x = area.left(); x <= area.right(); x += 2)
        if (!blocked.constScanLine(y)[x])
          levels.push_back(qGray(small.pixel(x, y)));
  };
  collect(local);
  if (levels.size() < 20)
    collect(small.rect());
  if (levels.empty())
    throw std::runtime_error(
        "Automatic texture: no unfilled paper is available. Use Shift-drag and select a source manually.");
  std::sort(levels.begin(), levels.end());
  int lo = levels[levels.size() / 2], hi = levels[levels.size() * 85 / 100];
  if (hi < 45) {
    levels.clear();
    collect(small.rect());
    if (levels.empty())
      throw std::runtime_error("Automatic texture: no unfilled margin is available.");
    std::sort(levels.begin(), levels.end());
    lo = levels[levels.size() * 90 / 100];
    hi = levels[levels.size() * 97 / 100];
    local = small.rect();
  }
  cv::Vec3d reference(0, 0, 0);
  int n = 0;
  auto estimate = [&](QRect area) {
    for (int y = area.top(); y <= area.bottom(); y += 2)
      for (int x = area.left(); x <= area.right(); x += 2) {
        auto pixel = small.pixel(x, y);
        int g = qGray(pixel);
        if (!blocked.constScanLine(y)[x] && g >= lo && g <= hi) {
          reference += cv::Vec3d(qBlue(pixel), qGreen(pixel), qRed(pixel));
          ++n;
        }
      }
  };
  estimate(local);
  if (!n)
    estimate(small.rect());
  if (!n)
    throw std::runtime_error("Automatic texture: cannot estimate paper colour. Select a source manually.");
  reference /= n;
  double luminance = (reference[2] * 11 + reference[1] * 16 + reference[0] * 5) / 32;
  if (luminance < 45)
    throw std::runtime_error(
        "Automatic texture: the available area is too dark to identify clean paper. Select a source manually.");
  cv::Mat color(h, w, CV_8UC4, small.bits(), small.bytesPerLine()), bgr;
  cv::cvtColor(color, bgr, cv::COLOR_BGRA2BGR);
  cv::Mat sums, squares;
  cv::integral(bgr, sums, squares, CV_64F, CV_64F);
  cv::Mat bad(h, w, CV_8UC1), badSum;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      int g = qGray(small.pixel(x, y));
      bad.at<uchar>(y, x)
          = blocked.constScanLine(y)[x] || g < luminance - 28 || (luminance < 235 && g > luminance + 32) ? 1 : 0;
    }
  cv::integral(bad, badSum, CV_32S);
  auto rgbSum = [](const cv::Mat& mat, int x, int y, int side) {
    return mat.at<cv::Vec3d>(y + side, x + side) - mat.at<cv::Vec3d>(y, x + side) - mat.at<cv::Vec3d>(y + side, x)
           + mat.at<cv::Vec3d>(y, x);
  };
  double best = 1e100;
  QRect chosen;
  int base = std::clamp(qRound(8 * pixelsPerMM * scale), 16, 112), borderX = std::max(base, int(w * .16)),
      borderY = std::max(base, int(h * .16));
  for (int side : {base, std::max(12, base * 2 / 3), std::max(12, base / 2)}) {
    if (side > w - 4 || side > h - 4)
      continue;
    int step = std::max(3, side / 4);
    for (int y = 2; y + side < h - 2; y += step) {
      if (cancel)
        cancel();
      for (int x = 2; x + side < w - 2; x += step) {
        if (!(x + side <= borderX || x >= w - borderX || y + side <= borderY || y >= h - borderY))
          continue;
        int count = badSum.at<int>(y + side, x + side) - badSum.at<int>(y, x + side) - badSum.at<int>(y + side, x)
                    + badSum.at<int>(y, x);
        if (count > 0)
          continue;
        const double area = side * side;
        auto mean = rgbSum(sums, x, y, side) / area, variance = rgbSum(squares, x, y, side) / area;
        double score = 0, spread = 0;
        for (int c = 0; c < 3; ++c) {
          score += (mean[c] - reference[c]) * (mean[c] - reference[c]);
          spread += std::max(0.0, variance[c] - mean[c] * mean[c]);
        }
        if (spread > 3 * 18 * 18)
          continue;
        auto center = QPointF(x + side * .5, y + side * .5);
        auto delta = center - map.map(target).boundingRect().center();
        score += spread * .15 + delta.manhattanLength() * .005 + 20.0 * base / side;
        if (score < best) {
          best = score;
          chosen = QRect(x, y, side, side);
        }
      }
    }
  }
  if (chosen.isEmpty())
    throw std::runtime_error(
        "Automatic texture: no clean margin sample was found. Use Shift-drag and select a texture source manually.");
  QRectF box(chosen.x() / sx, chosen.y() / sy, chosen.width() / sx, chosen.height() / sy);
  QPolygonF result{box.topLeft(), box.topRight(), box.bottomRight(), box.bottomLeft()};
  validateTextureSource(image.size(), target, result);
  QPainterPath donor;
  donor.addPolygon(result);
  auto check = [&](const QPolygonF& polygon) {
    QPainterPath area;
    area.setFillRule(Qt::WindingFill);
    area.addPolygon(polygon);
    if (area.intersects(donor))
      throw TextureFillError("Offcut sample overlaps a fill zone.", TextureFillError::Kind::OverlappingSources);
  };
  check(target);
  for (auto polygon : exclusions)
    check(polygon);
  return result;
}
}  // namespace output
