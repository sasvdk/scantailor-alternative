// SPDX-License-Identifier: GPL-3.0-or-later
#include "TextureFill.h"
#include <Constants.h>
#include <tiffio.h>
#include <QBuffer>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QImageWriter>
#include <QLineF>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <random>
#include <stdexcept>
#include <vector>
#include "BinaryDilation.h"
#include "ImageLoader.h"
#include "TextureFillError.h"
#include "TiffWriter.h"
#include "ZoneSet.h"
#include "filters/output/FillColorProperty.h"
namespace output {
namespace {
void fail(const char* message) {
  throw std::runtime_error(message);
}

// A texture fill that cannot be made: Output::Task offers recovery for this type of error.
[[noreturn]] void failTexture(const char* message) {
  throw TextureFillError(message);
}
// Minimum-error seam through a vertical overlap. At each row the cut moves
// by at most one pixel; transposition gives the equivalent horizontal seam.
std::vector<int> seam(const cv::Mat& cost) {
  const int h = cost.rows, w = cost.cols;
  std::vector<float> previous(w), next(w);
  std::vector<int> parent(size_t(w) * h), cut(h);
  for (int x = 0; x < w; ++x)
    previous[x] = cost.at<float>(0, x);
  for (int y = 1; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      int best = x;
      for (int k = std::max(0, x - 1); k <= std::min(w - 1, x + 1); ++k)
        if (previous[k] < previous[best])
          best = k;
      next[x] = previous[best] + cost.at<float>(y, x);
      parent[size_t(y) * w + x] = best;
    }
    previous.swap(next);
  }
  cut[h - 1] = int(std::min_element(previous.begin(), previous.end()) - previous.begin());
  for (int y = h - 1; y > 0; --y)
    cut[y - 1] = parent[size_t(y) * w + cut[y]];
  return cut;
}
float difference(const cv::Vec4b& a, const cv::Vec4b& b) {
  float n = 0;
  for (int c = 0; c < 3; ++c) {
    float d = float(a[c]) - b[c];
    n += d * d;
  }
  return n;
}
// Push-pull interpolation of a sparse tone field. Cells with alpha 1 keep their value; the rest
// take a multi-scale weighted average of their measured surroundings, so a gap far from any
// measurement gets a smooth blend instead of the nearest cell's colour streaked across it.
cv::Mat pushPull(const cv::Mat& value, const cv::Mat& alpha) {
  if (value.rows <= 1 && value.cols <= 1)
    return value.clone();
  const cv::Size half((value.cols + 1) / 2, (value.rows + 1) / 2);
  cv::Mat sum = cv::Mat::zeros(half, CV_32FC3), weight = cv::Mat::zeros(half, CV_32F);
  for (int y = 0; y < value.rows; ++y)
    for (int x = 0; x < value.cols; ++x) {
      const float a = alpha.at<float>(y, x);
      sum.at<cv::Vec3f>(y / 2, x / 2) += value.at<cv::Vec3f>(y, x) * a;
      weight.at<float>(y / 2, x / 2) += a;
    }
  cv::Mat coarse = cv::Mat::zeros(half, CV_32FC3), coarseAlpha(half, CV_32F);
  for (int y = 0; y < half.height; ++y)
    for (int x = 0; x < half.width; ++x) {
      const float w = weight.at<float>(y, x);
      if (w > 0)
        coarse.at<cv::Vec3f>(y, x) = sum.at<cv::Vec3f>(y, x) / w;
      coarseAlpha.at<float>(y, x) = std::min(1.f, w);
    }
  cv::Mat up;
  cv::resize(pushPull(coarse, coarseAlpha), up, value.size(), 0, 0, cv::INTER_LINEAR);
  cv::Mat result(value.size(), CV_32FC3);
  for (int y = 0; y < value.rows; ++y)
    for (int x = 0; x < value.cols; ++x) {
      const float a = alpha.at<float>(y, x);
      result.at<cv::Vec3f>(y, x) = value.at<cv::Vec3f>(y, x) * a + up.at<cv::Vec3f>(y, x) * (1 - a);
    }
  return result;
}
// Grow only over a connected, strongly non-paper corner that meets both the
// requested repair and a physical page edge. The normal feather is then built
// around this complete replacement, rather than across white/black damage.
std::vector<QPolygonF> findMissingCorners(const QPolygonF& target,
                                          const QImage& evidence,
                                          const QImage& knownMissing,
                                          const cv::Scalar& paper,
                                          int feather,
                                          double pixelsPerMM,
                                          const std::function<void()>& cancel,
                                          const QImage& visible) {
  if (feather <= 0)
    return {};
  const double scale = std::min(1.0, 1600.0 / std::max(evidence.width(), evidence.height()));
  const QSize size(std::max(1, qRound(evidence.width() * scale)), std::max(1, qRound(evidence.height() * scale)));
  // Smooth reduction retains edge colour; large missing corners remain extreme.
  const auto small
      = evidence.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
  const auto current
      = visible.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
  QTransform map;
  map.scale(double(size.width()) / evidence.width(), double(size.height()) / evidence.height());
  QImage selected(size, QImage::Format_Grayscale8);
  selected.fill(0);
  {
    QPainter p(&selected);
    p.setPen(QPen(Qt::white, 2));
    p.setBrush(Qt::white);
    p.drawPolygon(map.map(target), Qt::WindingFill);
  }
  cv::Mat candidates(size.height(), size.width(), CV_8U, cv::Scalar(0));
  const bool brownPaper = std::min({paper[0], paper[1], paper[2]}) < 225;
  const bool lightPaper = (paper[0] + paper[1] + paper[2]) / 3 > 75;
  auto missingSmall = knownMissing.isNull() ? QImage()
                                            : knownMissing.scaled(size, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                                                  .convertToFormat(QImage::Format_Grayscale8);
  for (int y = 0; y < size.height(); ++y) {
    if (y % 128 == 0 && cancel)
      cancel();
    for (int x = 0; x < size.width(); ++x) {
      // Offcuts already belong to their explicit mask. Do not join separate
      // missing corners through the scanner background around the entire page.
      if (!missingSmall.isNull() && missingSmall.constScanLine(y)[x])
        continue;
      const auto v = small.pixel(x, y);
      const int lo = std::min({qRed(v), qGreen(v), qBlue(v)}), hi = std::max({qRed(v), qGreen(v), qBlue(v)});
      if ((brownPaper && lo >= 238 && hi - lo <= 16) || (lightPaper && hi <= 28 && hi - lo <= 12))
        candidates.at<uchar>(y, x) = 255;
    }
  }
  cv::Mat labels, stats, centers;
  const int count = cv::connectedComponentsWithStats(candidates, labels, stats, centers, 8, CV_32S);
  std::vector<uchar> reachesRepair(count), reachesEdge(count);
  for (int y = 0; y < size.height(); ++y)
    for (int x = 0; x < size.width(); ++x) {
      const int id = labels.at<int>(y, x);
      if (!id)
        continue;
      const auto now = current.pixel(x, y);
      const int currentLo = std::min({qRed(now), qGreen(now), qBlue(now)}),
                currentHi = std::max({qRed(now), qGreen(now), qBlue(now)});
      if (selected.constScanLine(y)[x]
          && ((brownPaper && currentLo >= 238 && currentHi - currentLo <= 16)
              || (lightPaper && currentHi <= 28 && currentHi - currentLo <= 12)))
        reachesRepair[id] = 1;
      if (x == 0 || y == 0 || x == size.width() - 1 || y == size.height() - 1)
        reachesEdge[id] = 1;
      if (!missingSmall.isNull())
        for (int dy = -1; dy <= 1; ++dy)
          for (int dx = -1; dx <= 1; ++dx) {
            const int yy = y + dy, xx = x + dx;
            if (xx >= 0 && yy >= 0 && xx < size.width() && yy < size.height() && missingSmall.constScanLine(yy)[xx])
              reachesEdge[id] = 1;
          }
    }
  cv::Mat accepted = cv::Mat::zeros(candidates.size(), CV_8U);
  bool any = false;
  const int minArea = std::max(12, qRound(std::pow(1.5 * pixelsPerMM * scale, 2)));
  // A missing corner is local. Never expand across a white advertisement,
  // photograph or full-page white background merely because it meets an edge.
  std::vector<uchar> localCorner(count);
  for (int id = 1; id < count; ++id)
    localCorner[id] = stats.at<int>(id, cv::CC_STAT_WIDTH) <= size.width() * .35
                      && stats.at<int>(id, cv::CC_STAT_HEIGHT) <= size.height() * .35
                      && stats.at<int>(id, cv::CC_STAT_AREA) <= size.width() * size.height() * .08;

  for (int y = 0; y < size.height(); ++y)
    for (int x = 0; x < size.width(); ++x) {
      const int id = labels.at<int>(y, x);
      if (id && localCorner[id] && reachesRepair[id] && reachesEdge[id]
          && stats.at<int>(id, cv::CC_STAT_AREA) >= minArea) {
        accepted.at<uchar>(y, x) = 255;
        any = true;
      }
    }
  if (!any)
    return {};
  // A small expansion covers the resampling fringe; the outside remains feathered.
  cv::dilate(accepted, accepted, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3)));
  std::vector<std::vector<cv::Point>> contours;
  cv::findContours(accepted, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
  std::vector<QPolygonF> result;
  const auto inverse = map.inverted();
  for (const auto& contour : contours) {
    QPolygonF polygon;
    for (auto p : contour)
      polygon << inverse.map(QPointF(p.x + .5, p.y + .5));
    if (polygon.size() < 3)
      continue;
    QPainterPath local;
    local.addPolygon(polygon);
    local.closeSubpath();
    // Carry a torn corner through the adjacent synthetic margin to the final
    // page edge. Stop if genuine scanned paper lies between it and that edge.
    if (!missingSmall.isNull()) {
      const auto box = cv::boundingRect(contour);
      const int mx = std::clamp(box.x + box.width / 2, 0, size.width() - 1),
                my = std::clamp(box.y + box.height / 2, 0, size.height() - 1);
      auto vertical = [&](int begin, int end, int step) {
        for (int y = begin; y != end; y += step)
          if (!missingSmall.constScanLine(y)[mx])
            return false;
        return begin != end;
      };
      auto horizontal = [&](int begin, int end, int step) {
        for (int x = begin; x != end; x += step)
          if (!missingSmall.constScanLine(my)[x])
            return false;
        return begin != end;
      };
      const auto b = polygon.boundingRect();
      auto extend = [&](QRectF r) {
        if (r.width() > 0 && r.height() > 0) {
          QPainterPath extra;
          extra.addRect(r);
          local = local.united(extra);
        }
      };
      const bool down = box.y + box.height + 1 < size.height() && vertical(box.y + box.height + 1, size.height(), 1);
      const bool right = box.x + box.width + 1 < size.width() && horizontal(box.x + box.width + 1, size.width(), 1);
      if (down)
        extend(QRectF(b.left(), b.bottom() - 1, b.width(), evidence.height() - b.bottom() + 1));
      const bool up = box.y > 1 && vertical(box.y - 2, -1, -1);
      const bool left = box.x > 1 && horizontal(box.x - 2, -1, -1);
      if (up)
        extend(QRectF(b.left(), 0, b.width(), b.top() + 1));
      if (right)
        extend(QRectF(b.right() - 1, b.top(), evidence.width() - b.right() + 1, b.height()));
      if (left)
        extend(QRectF(0, b.top(), b.left() + 1, b.height()));
      auto extendEmptyCorner = [&](int x0, int y0, int x1, int y1, QRectF rect) {
        for (int y = y0; y < y1; ++y)
          for (int x = x0; x < x1; ++x)
            if (!missingSmall.constScanLine(y)[x])
              return;
        extend(rect);
      };
      if (down && right)
        extendEmptyCorner(box.x + box.width, box.y + box.height, size.width(), size.height(),
                          QRectF(b.right() - 1, b.bottom() - 1, evidence.width() - b.right() + 1,
                                 evidence.height() - b.bottom() + 1));
      if (down && left)
        extendEmptyCorner(0, box.y + box.height, box.x, size.height(),
                          QRectF(0, b.bottom() - 1, b.left() + 1, evidence.height() - b.bottom() + 1));
      if (up && right)
        extendEmptyCorner(box.x + box.width, 0, size.width(), box.y,
                          QRectF(b.right() - 1, 0, evidence.width() - b.right() + 1, b.top() + 1));
      if (up && left)
        extendEmptyCorner(0, 0, box.x, box.y, QRectF(0, 0, b.left() + 1, b.top() + 1));
    }
    local.setFillRule(Qt::WindingFill);
    result.push_back(local.simplified().toFillPolygon());
  }
  return result;
}

}  // namespace
void validateTextureSource(const QSize& imageSize, const QPolygonF& target, const QPolygonF& source) {
  if (source.size() != 4)
    failTexture("Texture fill: select a valid source rectangle again.");
  double sign = 0;
  for (int i = 0; i < 4; ++i) {
    auto p = source[i];
    if (!std::isfinite(p.x()) || !std::isfinite(p.y()) || p.x() < 0 || p.y() < 0 || p.x() > imageSize.width()
        || p.y() > imageSize.height())
      failTexture(
          "Texture fill: the sample must lie inside the output page. Select it again after changing page geometry.");
    auto a = source[(i + 1) % 4] - p, b = source[(i + 2) % 4] - source[(i + 1) % 4];
    double cross = a.x() * b.y() - a.y() * b.x();
    if (std::abs(cross) < 1 || sign * cross < 0)
      failTexture("Texture fill: the source area is invalid.");
    sign = cross;
    if (QLineF(p, source[(i + 1) % 4]).length() < 8)
      failTexture("Texture fill: select a sample at least 8 pixels wide and high at the output resolution.");
  }
  // Donors read immutable pixels, including clean paper underneath repair zones.
  Q_UNUSED(target);
}
// Cleans a texture sample (BGRA) before it is quilted, so the fill looks like plain paper:
//  1. Print and dark marks larger than a paper fleck (a stray letter, a quotation mark) are
//     replaced by the surrounding paper colour plus grain borrowed from clean paper nearby.
//     Small flecks stay: they belong to real paper.
//  2. Show-through (text from the back of the sheet) forms horizontal grey bands. Paper mottling
//     has no direction, so row averages of clean paper hardly vary; when they vary clearly more
//     than grain explains, that row-to-row variation is removed.
static void cleanTextureSample(cv::Mat& sample, double ppm, const std::function<void()>& cancel) {
  if (sample.rows < 16 || sample.cols < 16)
    return;
  if (ppm <= 0)
    ppm = 300.0 / constants::INCH2MM;
  cv::Mat bgr;
  cv::cvtColor(sample, bgr, cv::COLOR_BGRA2BGR);
  cv::Mat color;
  bgr.convertTo(color, CV_32FC3);
  cv::Mat gray;
  cv::cvtColor(bgr, gray, cv::COLOR_BGR2GRAY);
  cv::Mat L;
  gray.convertTo(L, CV_32F);
  if (cancel)
    cancel();
  {
    const int r = std::max(2, qRound(.6 * ppm));
    cv::Mat envelope;
    cv::morphologyEx(L, envelope, cv::MORPH_CLOSE,
                     cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(2 * r + 1, 2 * r + 1)));
    cv::GaussianBlur(envelope, envelope, cv::Size(), 2);
    cv::Mat deficit = envelope - L;
    std::vector<float> values;
    values.reserve(size_t(deficit.total() / 4 + 1));
    for (int y = 0; y < deficit.rows; y += 2)
      for (int x = 0; x < deficit.cols; x += 2)
        values.push_back(deficit.at<float>(y, x));
    auto median = [](std::vector<float> v) {
      auto mid = v.begin() + v.size() / 2;
      std::nth_element(v.begin(), mid, v.end());
      return *mid;
    };
    const float med = median(values);
    std::vector<float> spread;
    spread.reserve(values.size());
    for (float v : values)
      spread.push_back(std::abs(v - med));
    const float mad = std::max(1.f, median(spread) * 1.4826f);
    cv::Mat marks = deficit > (med + 2.5f * mad);
    cv::morphologyEx(marks, marks, cv::MORPH_OPEN, cv::Mat::ones(2, 2, CV_8U));
    // Keep only marks bigger than a fleck (about 0.6 mm across).
    cv::Mat labels, stats, centroids;
    const int count = cv::connectedComponentsWithStats(marks, labels, stats, centroids, 8, CV_32S);
    const int minArea = std::max(12, qRound(std::pow(.6 * ppm, 2) * .5));
    cv::Mat big = cv::Mat::zeros(marks.size(), CV_8U);
    bool any = false;
    for (int y = 0; y < labels.rows; ++y) {
      const int* row = labels.ptr<int>(y);
      uchar* out = big.ptr<uchar>(y);
      for (int x = 0; x < labels.cols; ++x) {
        const int id = row[x];
        if (id > 0 && id < count && stats.at<int>(id, cv::CC_STAT_AREA) >= minArea) {
          out[x] = 255;
          any = true;
        }
      }
    }
    if (any) {
      big = restoration::dilateBinaryEllipse(big, r);
      cv::Mat clean;
      cv::bitwise_not(big, clean);
      cv::Mat weight;
      clean.convertTo(weight, CV_32F, 1.0 / 255);
      cv::Mat weighted;
      std::vector<cv::Mat> ch;
      cv::split(color, ch);
      for (auto& c : ch)
        c = c.mul(weight);
      cv::merge(ch, weighted);
      const double sigma = std::max(3.0, 2.0 * r);
      cv::Mat sum, norm;
      cv::GaussianBlur(weighted, sum, cv::Size(), sigma);
      cv::GaussianBlur(weight, norm, cv::Size(), sigma);
      // Grain = how each clean pixel differs from the local paper colour (full strength, not just the finest detail).
      cv::Mat paperAll(color.size(), CV_32FC3);
      for (int y = 0; y < color.rows; ++y)
        for (int x = 0; x < color.cols; ++x)
          paperAll.at<cv::Vec3f>(y, x) = sum.at<cv::Vec3f>(y, x) / std::max(1e-4f, norm.at<float>(y, x));
      cv::Mat grain = color - paperAll;
      const int shift = 2 * r + 3;
      for (int y = 0; y < color.rows; ++y) {
        if (y % 128 == 0 && cancel)
          cancel();
        const uchar* m = big.ptr<uchar>(y);
        for (int x = 0; x < color.cols; ++x) {
          if (!m[x])
            continue;
          const float n = std::max(1e-4f, norm.at<float>(y, x));
          cv::Vec3f paper = sum.at<cv::Vec3f>(y, x) / n;
          // Borrow fine grain from clean paper a little way off, so the patch is not smooth.
          cv::Vec3f g(0, 0, 0);
          for (int attempt = 0; attempt < 4; ++attempt) {
            const int sx = attempt % 2 ? x + shift : x - shift,
                      sy = attempt < 2 ? y : y + (attempt == 2 ? shift : -shift);
            if (sx >= 0 && sy >= 0 && sx < color.cols && sy < color.rows && !big.at<uchar>(sy, sx)) {
              g = grain.at<cv::Vec3f>(sy, sx);
              break;
            }
          }
          color.at<cv::Vec3f>(y, x) = paper + g;
        }
      }
    }
  }
  if (cancel)
    cancel();
  // Show-through on tinted paper is greyer than the paper: grain and fibres darken without losing
  // the paper's warmth, ink seen through the sheet does not. Pixels that are both greyer and darker
  // than the paper around them get the paper's brightness and warmth back.
  {
    cv::Mat lum(color.size(), CV_32F), warmth(color.size(), CV_32F);
    for (int y = 0; y < color.rows; ++y) {
      const auto* in = color.ptr<cv::Vec3f>(y);
      float* l = lum.ptr<float>(y);
      float* c = warmth.ptr<float>(y);
      for (int x = 0; x < color.cols; ++x) {
        const auto& p = in[x];
        l[x] = (p[2] * 11 + p[1] * 16 + p[0] * 5) / 32.f;
        c[x] = (p[2] - p[0]) / std::max(1.f, l[x]);
      }
    }
    std::vector<float> values;
    for (int y = 0; y < warmth.rows; y += 2)
      for (int x = 0; x < warmth.cols; x += 2)
        values.push_back(warmth.at<float>(y, x));
    auto mid = values.begin() + values.size() / 2;
    std::nth_element(values.begin(), mid, values.end());
    const float paperWarmth = *mid;
    if (paperWarmth >= .08f) {
      cv::Mat warmthSmooth, lumSmooth, lumWide;
      cv::GaussianBlur(warmth, warmthSmooth, cv::Size(), 1.0);
      cv::GaussianBlur(lum, lumSmooth, cv::Size(), 1.0);
      cv::GaussianBlur(lum, lumWide, cv::Size(), std::max(4.0, ppm), 0, cv::BORDER_REFLECT_101);
      cv::Mat weight(color.size(), CV_32F);
      for (int y = 0; y < color.rows; ++y)
        for (int x = 0; x < color.cols; ++x) {
          const float grey = paperWarmth - warmthSmooth.at<float>(y, x),
                      dark = lumWide.at<float>(y, x) - lumSmooth.at<float>(y, x);
          weight.at<float>(y, x) = std::clamp(grey / (.22f * paperWarmth), 0.f, 1.f) * std::clamp(dark / 6.f, 0.f, 1.f);
        }
      cv::GaussianBlur(weight, weight, cv::Size(), .8);
      for (int y = 0; y < color.rows; ++y) {
        auto* row = color.ptr<cv::Vec3f>(y);
        for (int x = 0; x < color.cols; ++x) {
          const float w = weight.at<float>(y, x);
          if (w <= 1e-3f)
            continue;
          const float l = std::max(1.f, lum.at<float>(y, x)),
                      lifted = l + w * std::max(0.f, lumWide.at<float>(y, x) - lumSmooth.at<float>(y, x));
          auto p = row[x] * (lifted / l);
          const float missing = (paperWarmth - warmth.at<float>(y, x)) * lifted * w * .5f;
          p[2] += missing;
          p[0] -= missing;
          row[x] = p;
        }
      }
    }
  }
  if (cancel)
    cancel();
  // Rows of show-through: only for samples wide enough to tell banding from grain.
  if (color.cols >= qRound(6 * ppm) && color.rows >= qRound(4 * ppm)) {
    cv::Mat rows;
    cv::reduce(color, rows, 1, cv::REDUCE_AVG, CV_32F);  // rows x 1, 3 channels
    cv::Mat base;
    const double sigma = std::max(8.0, 2.0 * ppm);
    cv::GaussianBlur(rows, base, cv::Size(1, 0), 0, sigma, cv::BORDER_REFLECT_101);
    cv::Mat dev = rows - base;
    cv::Mat devGray;
    cv::cvtColor(dev.reshape(3, dev.rows), devGray, cv::COLOR_BGR2GRAY);
    cv::Scalar devMean, devSd;
    cv::meanStdDev(devGray, devMean, devSd);
    cv::Mat colorGray;
    cv::cvtColor(color, colorGray, cv::COLOR_BGR2GRAY);
    cv::Scalar m, pixelSd;
    cv::meanStdDev(colorGray, m, pixelSd);
    const double expected = pixelSd[0] / std::sqrt(double(color.cols));
    if (devSd[0] > 2.5 * expected)
      for (int y = 0; y < color.rows; ++y) {
        const cv::Vec3f d = dev.at<cv::Vec3f>(y, 0);
        auto* row = color.ptr<cv::Vec3f>(y);
        for (int x = 0; x < color.cols; ++x)
          row[x] -= d;
      }
  }
  for (int y = 0; y < sample.rows; ++y) {
    auto* out = sample.ptr<cv::Vec4b>(y);
    const auto* in = color.ptr<cv::Vec3f>(y);
    for (int x = 0; x < sample.cols; ++x) {
      for (int c = 0; c < 3; ++c)
        out[x][c] = cv::saturate_cast<uchar>(in[x][c]);
      out[x][3] = 255;
    }
  }
}
namespace {
// The donors of one fill: the source regions warped to rectangles and cleaned. A missing corner
// with the zone's own source gets the same donors, so it reuses them instead of cleaning again.
struct TextureDonors {
  std::vector<cv::Mat> samples;  // the first is the main source
  int width = 0;                 // of the main source
  int height = 0;
};

cv::Mat warpSourceRegion(const cv::Mat& pixels, const QPolygonF& region, int width, int height) {
  std::vector<cv::Point2f> from;
  const std::vector<cv::Point2f> to{
      {0, 0}, {float(width - 1), 0}, {float(width - 1), float(height - 1)}, {0, float(height - 1)}};
  for (auto point : region)
    from.emplace_back(float(point.x()), float(point.y()));
  cv::Mat donor;
  cv::warpPerspective(pixels, donor, cv::getPerspectiveTransform(from, to), cv::Size(width, height), cv::INTER_LINEAR,
                      cv::BORDER_REPLICATE);
  return donor;
}

QSize sourceRegionSize(const QPolygonF& region) {
  return QSize(qRound((QLineF(region[0], region[1]).length() + QLineF(region[3], region[2]).length()) / 2),
               qRound((QLineF(region[0], region[3]).length() + QLineF(region[1], region[2]).length()) / 2));
}

// Donors supply grain, not their stains or illumination gradients: keep one common average color,
// the destination's tone field supplies the page tone. With full texture from several donors, each
// keeps its own mottling but takes the first donor's average color: the tone match measures against
// the first donor, so a darker or lighter extra donor would otherwise shift the whole repair.
void evenOutDonors(std::vector<cv::Mat>& samples,
                   double pixelsPerMM,
                   bool grainOnly,
                   const std::function<void()>& cancel) {
  const auto common = cv::mean(samples.front());
  if (grainOnly) {
    for (auto& donor : samples) {
      if (cancel)
        cancel();
      cv::Mat low;
      cv::GaussianBlur(donor, low, cv::Size(), std::max(2., pixelsPerMM * .6), 0, cv::BORDER_REFLECT_101);
      for (int y = 0; y < donor.rows; ++y) {
        if (y % 128 == 0 && cancel)
          cancel();
        auto* row = donor.ptr<cv::Vec4b>(y);
        const auto* smooth = low.ptr<cv::Vec4b>(y);
        for (int x = 0; x < donor.cols; ++x)
          for (int c = 0; c < 3; ++c)
            row[x][c] = cv::saturate_cast<uchar>(double(row[x][c]) - smooth[x][c] + common[c]);
      }
    }
    return;
  }
  for (size_t i = 1; i < samples.size(); ++i) {
    if (cancel)
      cancel();
    auto& donor = samples[i];
    const auto own = cv::mean(donor);
    for (int y = 0; y < donor.rows; ++y) {
      auto* row = donor.ptr<cv::Vec4b>(y);
      for (int x = 0; x < donor.cols; ++x)
        for (int c = 0; c < 3; ++c)
          row[x][c] = cv::saturate_cast<uchar>(double(row[x][c]) - own[c] + common[c]);
    }
  }
}

TextureDonors prepareTextureDonors(const QImage& base,
                                   const QPolygonF& target,
                                   const QPolygonF& source,
                                   const std::vector<QPolygonF>& extraSources,
                                   double pixelsPerMM,
                                   bool grainOnly,
                                   const std::function<void()>& cancel) {
  TextureDonors donors;
  const QSize main = sourceRegionSize(source);
  donors.width = main.width();
  donors.height = main.height();
  if (qint64(main.width()) * main.height() > 16000000)
    failTexture("Texture fill: use a source sample smaller than 16 megapixels.");
  const cv::Mat pixels(base.height(), base.width(), CV_8UC4, const_cast<uchar*>(base.constBits()), base.bytesPerLine());
  donors.samples.push_back(warpSourceRegion(pixels, source, main.width(), main.height()));
  qint64 sourcePixels = qint64(main.width()) * main.height();
  if (extraSources.size() > 5)
    failTexture("Texture fill: too many source regions.");
  for (const auto& region : extraSources) {
    if (cancel)
      cancel();
    validateTextureSource(base.size(), target, region);
    const QSize size = sourceRegionSize(region);
    sourcePixels += qint64(size.width()) * size.height();
    if (sourcePixels > 16000000)
      failTexture("Texture fill: combined sources exceed 16 megapixels.");
    donors.samples.push_back(warpSourceRegion(pixels, region, size.width(), size.height()));
  }
  for (auto& donor : donors.samples)
    cleanTextureSample(donor, pixelsPerMM, cancel);
  evenOutDonors(donors.samples, pixelsPerMM, grainOnly, cancel);
  return donors;
}
}  // namespace

static void applyTextureFillImpl(QImage& image,
                                 const QImage& sampleImage,
                                 const QPolygonF& requestedTarget,
                                 const QPolygonF& source,
                                 quint32 seed,
                                 const std::function<void()>& cancel,
                                 double featherMM,
                                 double pixelsPerMM,
                                 const QImage& missingPaperMask,
                                 const QImage& evidenceImage,
                                 bool cornerPass = false,
                                 bool fillingOffcuts = false,
                                 bool previewInPlace = false,
                                 QRect* affected = nullptr,
                                 const std::vector<QPolygonF>& extraSources = {},
                                 bool grainOnly = false,
                                 const TextureDonors* donors = nullptr) {
  QPolygonF target = requestedTarget;
  validateTextureSource(sampleImage.size(), target, source);
  if (!std::isfinite(featherMM) || featherMM < 0 || featherMM > 20)
    failTexture("Texture fill: invalid feather width.");
  if (pixelsPerMM <= 0)
    pixelsPerMM = image.dotsPerMeterX() > 0 ? image.dotsPerMeterX() / 1000.0 : 300.0 / constants::INCH2MM;
  const int feather = qRound(featherMM * pixelsPerMM);
  QRect bounds = target.boundingRect()
                     .adjusted(-feather - 2, -feather - 2, feather + 2, feather + 2)
                     .toAlignedRect()
                     .intersected(image.rect());
  if (bounds.isEmpty())
    return;
  if (image.depth() == 1)
    failTexture("Texture fill requires Color output.");
  if (qint64(bounds.width()) * bounds.height() > 100000000)
    failTexture("Texture fill: this zone exceeds the experimental 100-megapixel limit.");
  if (cancel)
    cancel();
  const QImage base = sampleImage.convertToFormat(QImage::Format_RGB32);
  if ((!missingPaperMask.isNull() && missingPaperMask.size() != base.size())
      || (!evidenceImage.isNull() && evidenceImage.size() != base.size()))
    failTexture("Texture fill: paper evidence sizes differ.");
  // Donor pixels are immutable, but damage detection and blend colours refer
  // to the visible intermediate page, never to an obsolete scan/offcut.
  // Preview canvases are worker-owned RGB32. All tone measurements finish
  // before writing pixels, so a non-owning read view avoids a page-sized COW.
  if (previewInPlace)
    image.detach();
  const QImage blendReference = previewInPlace ? QImage(image.constBits(), image.width(), image.height(),
                                                        image.bytesPerLine(), QImage::Format_RGB32)
                                               : image.convertToFormat(QImage::Format_RGB32);
  const QImage evidence = evidenceImage.isNull() ? blendReference : evidenceImage.convertToFormat(QImage::Format_RGB32);
  const QImage knownMissing = missingPaperMask.convertToFormat(QImage::Format_Grayscale8);
  TextureDonors own;
  if (donors) {
    // The zone's donors, reused by one of its missing corners: only the check against this target remains.
    for (const auto& region : extraSources)
      validateTextureSource(base.size(), target, region);
  } else {
    own = prepareTextureDonors(base, target, source, extraSources, pixelsPerMM, grainOnly, cancel);
  }
  const TextureDonors& prepared = donors ? *donors : own;
  const std::vector<cv::Mat>& samples = prepared.samples;
  const cv::Mat& sample = samples.front();
  const int sw = prepared.width;
  const int sh = prepared.height;
  const auto corners = cornerPass ? std::vector<QPolygonF>()
                                  : findMissingCorners(target, evidence, knownMissing, cv::mean(sample), feather,
                                                       pixelsPerMM, cancel, blendReference);

  if (affected)
    *affected = corners.empty() ? bounds : image.rect();
  int minSide = std::min(sw, sh);
  for (const auto& donor : samples)
    minSide = std::min({minSide, donor.rows, donor.cols});
  const int patch = std::clamp(minSide / 3, 8, 64), overlap = std::max(2, patch / 4), step = patch - overlap;
  // Patches are mirrored at random (paper grain has no handedness), so a small sample repeats less visibly.
  auto patchAt = [patch](const cv::Mat& s, int sx, int sy, int u, int v, int flip) {
    return s.at<cv::Vec4b>(sy + ((flip & 2) ? patch - 1 - v : v), sx + ((flip & 1) ? patch - 1 - u : u));
  };
  cv::Mat quilt(bounds.height(), bounds.width(), CV_8UC4, cv::Scalar(255, 255, 255, 255));
  std::mt19937 random(seed);
  for (int y = 0; y < quilt.rows; y += step) {
    if (cancel)
      cancel();
    for (int x = 0; x < quilt.cols; x += step) {
      const int h = std::min(patch, quilt.rows - y), w = std::min(patch, quilt.cols - x);
      int bestX = 0, bestY = 0, bestSample = 0, bestFlip = 0;
      double best = 1e100;
      for (int candidate = 0; candidate < 20; ++candidate) {
        const int sampleIndex = samples.size() == 1 ? 0 : int(random() % samples.size());
        const auto& sample = samples[sampleIndex];
        int sx = int(random() % unsigned(sample.cols - patch + 1)),
            sy = int(random() % unsigned(sample.rows - patch + 1));
        double error = 0;
        const int flip = int(random() % 4);
        if (x)
          for (int v = 0; v < h; v += 3)
            for (int u = 0; u < std::min(overlap, w); u += 3)
              error += difference(quilt.at<cv::Vec4b>(y + v, x + u), patchAt(sample, sx, sy, u, v, flip));
        if (y)
          for (int v = 0; v < std::min(overlap, h); v += 3)
            for (int u = 0; u < w; u += 3)
              error += difference(quilt.at<cv::Vec4b>(y + v, x + u), patchAt(sample, sx, sy, u, v, flip));
        if (error < best) {
          best = error;
          bestX = sx;
          bestY = sy;
          bestSample = sampleIndex;
          bestFlip = flip;
        }
      }
      const auto& sample = samples[bestSample];
      std::vector<int> left(h, -1), top(w, -1);
      if (x) {
        cv::Mat cost(h, std::min(overlap, w), CV_32F);
        for (int v = 0; v < h; ++v)
          for (int u = 0; u < cost.cols; ++u)
            cost.at<float>(v, u)
                = difference(quilt.at<cv::Vec4b>(y + v, x + u), patchAt(sample, bestX, bestY, u, v, bestFlip));
        left = seam(cost);
      }
      if (y) {
        cv::Mat cost(w, std::min(overlap, h), CV_32F);
        for (int u = 0; u < w; ++u)
          for (int v = 0; v < cost.cols; ++v)
            cost.at<float>(u, v)
                = difference(quilt.at<cv::Vec4b>(y + v, x + u), patchAt(sample, bestX, bestY, u, v, bestFlip));
        top = seam(cost);
      }
      // Blend only a narrow strip across each minimum-error seam, retaining grain elsewhere.
      for (int v = 0; v < h; ++v)
        for (int u = 0; u < w; ++u) {
          float alpha = 1.f;
          if (x && u < overlap)
            alpha = std::min(alpha, std::clamp((u - left[v] + 2.f) / 4.f, 0.f, 1.f));
          if (y && v < overlap)
            alpha = std::min(alpha, std::clamp((v - top[u] + 2.f) / 4.f, 0.f, 1.f));
          auto& dst = quilt.at<cv::Vec4b>(y + v, x + u);
          const auto src = patchAt(sample, bestX, bestY, u, v, bestFlip);
          for (int c = 0; c < 3; ++c)
            dst[c] = cv::saturate_cast<uchar>(dst[c] * (1 - alpha) + src[c] * alpha);
          dst[3] = 255;
        }
    }
  }
  QImage mask(bounds.size(), QImage::Format_Grayscale8);
  mask.fill(0);
  {
    QPainter p(&mask);
    p.setBrush(Qt::white);
    p.setPen(Qt::NoPen);
    p.translate(-bounds.topLeft());
    p.drawPolygon(target, Qt::WindingFill);
  }
  cv::Mat binary(mask.height(), mask.width(), CV_8UC1, mask.bits(), mask.bytesPerLine()), inverse, distance;
  cv::bitwise_not(binary, inverse);
  cv::distanceTransform(inverse, distance, cv::DIST_L2, 5);
  // Match the low-frequency paper tone from a clean exterior ring. Normalized
  // convolution ignores ink / damage and keeps the synthesized high-frequency grain.
  cv::Mat correction;
  if (feather > 0) {
    const double scale = std::min(1.0, 256.0 / std::max(bounds.width(), bounds.height()));
    const cv::Size small(std::max(1, qRound(bounds.width() * scale)), std::max(1, qRound(bounds.height() * scale)));
    cv::Mat sum = cv::Mat::zeros(small, CV_32FC3), weight = cv::Mat::zeros(small, CV_32F);
    const auto mean = cv::mean(sample);
    cv::Vec3d total(0, 0, 0);
    double count = 0;
    cv::Vec3d localPaper(0, 0, 0);
    bool haveLocalPaper = false;
    if (cornerPass) {
      std::vector<int> channels[3];
      for (int y = 0; y < bounds.height(); y += 2)
        for (int x = 0; x < bounds.width(); x += 2) {
          if (binary.at<uchar>(y, x) || distance.at<float>(y, x) > feather + 1)
            continue;
          if ((cornerPass || fillingOffcuts) && !knownMissing.isNull()
              && knownMissing.constScanLine(y + bounds.y())[x + bounds.x()])
            continue;
          auto v = blendReference.pixel(x + bounds.x(), y + bounds.y());
          if (qRed(v) > qGreen(v) + 8 && qGreen(v) > qBlue(v) + 4 && qGray(v) > 65 && qBlue(v) < 225) {
            channels[0].push_back(qBlue(v));
            channels[1].push_back(qGreen(v));
            channels[2].push_back(qRed(v));
          }
        }
      if (channels[0].size() >= 8) {
        haveLocalPaper = true;
        for (int c = 0; c < 3; ++c) {
          auto mid = channels[c].begin() + channels[c].size() / 2;
          std::nth_element(channels[c].begin(), mid, channels[c].end());
          localPaper[c] = *mid;
        }
      }
    }

    const int stride = std::max(2, int(std::ceil(std::sqrt(double(bounds.width()) * bounds.height() / 1000000.0))));
    // Missing paper (a torn corner shows the white scanner lid) is not tone evidence, and neither is
    // the light, frayed rim around it: on tinted paper both would make the repair too light there.
    // Light neutral pixels mark it; on white paper they are the paper, so nothing is excluded.
    cv::Mat missingNear;
    {
      const double lo = std::min({mean[0], mean[1], mean[2]}), hi = std::max({mean[0], mean[1], mean[2]});
      if (!cornerPass && !fillingOffcuts && (hi - lo > 25 || lo < 200)) {
        missingNear = cv::Mat::zeros(bounds.height(), bounds.width(), CV_8U);
        bool any = false;
        for (int y = 0; y < bounds.height(); ++y) {
          const auto* row = reinterpret_cast<const QRgb*>(blendReference.constScanLine(y + bounds.y())) + bounds.x();
          auto* out = missingNear.ptr<uchar>(y);
          for (int x = 0; x < bounds.width(); ++x) {
            const QRgb v = row[x];
            const int l = std::min({qRed(v), qGreen(v), qBlue(v)}), h = std::max({qRed(v), qGreen(v), qBlue(v)});
            if (l >= 215 && h - l <= 20) {
              out[x] = 255;
              any = true;
            }
          }
        }
        if (any) {
          const int r = std::max(2, qRound(2.5 * pixelsPerMM));
          missingNear = restoration::dilateBinaryEllipse(missingNear, r);
        } else
          missingNear.release();
      }
    }
    // The paper around the zone, measured on its own. Which surrounding pixels count as paper is
    // decided against it, not against the texture sample: a sample from differently toned paper
    // (an inherited hand-picked one from a tanned margin) made the real paper around a small
    // repair fail the test, so the repair kept the sample's colour or took the defect's own grey.
    cv::Vec3d ringRef(0, 0, 0);
    bool haveRingRef = false;
    if (!cornerPass && !fillingOffcuts) {
      std::vector<std::pair<int, cv::Vec3i>> ring;
      for (int y = 0; y < bounds.height(); y += stride)
        for (int x = 0; x < bounds.width(); x += stride) {
          if (binary.at<uchar>(y, x) || distance.at<float>(y, x) > feather + 1)
            continue;
          if (!missingNear.empty() && missingNear.at<uchar>(y, x))
            continue;
          const QRgb v = blendReference.pixel(x + bounds.x(), y + bounds.y());
          ring.push_back({qGray(v), cv::Vec3i(qBlue(v), qGreen(v), qRed(v))});
        }
      if (ring.size() >= 8) {
        // Paper is the lighter part of the ring; ink and specks are the darker part.
        std::sort(ring.begin(), ring.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<int> channel[3];
        for (size_t i = ring.size() * 40 / 100; i < std::max(ring.size() * 90 / 100, ring.size() * 40 / 100 + 1); ++i)
          for (int c = 0; c < 3; ++c)
            channel[c].push_back(ring[i].second[c]);
        for (int c = 0; c < 3; ++c) {
          auto mid = channel[c].begin() + channel[c].size() / 2;
          std::nth_element(channel[c].begin(), mid, channel[c].end());
          ringRef[c] = *mid;
        }
        // A sample of clearly different paper (half or twice as bright) was chosen on purpose;
        // then the older rule applies and the sample keeps its own tone.
        const double lumRing = (ringRef[2] * 11 + ringRef[1] * 16 + ringRef[0] * 5) / 32,
                     lumSample = (mean[2] * 11 + mean[1] * 16 + mean[0] * 5) / 32;
        haveRingRef
            = lumRing > 1 && lumSample > 1 && std::max(lumRing, lumSample) / std::min(lumRing, lumSample) <= 1.45;
      }
    }
    std::vector<std::vector<cv::Vec3f>> localSamples(size_t(small.area())), ringSamples(size_t(small.area()));
    double ringCount = 0;
    for (int y = 0; y < bounds.height(); y += stride) {
      if (cancel)
        cancel();
      for (int x = 0; x < bounds.width(); x += stride) {
        if ((cornerPass && binary.at<uchar>(y, x))
            || (!binary.at<uchar>(y, x) && distance.at<float>(y, x) > feather + 1))
          continue;
        if (!missingNear.empty() && missingNear.at<uchar>(y, x))
          continue;
        if ((cornerPass || fillingOffcuts) && !knownMissing.isNull()
            && knownMissing.constScanLine(y + bounds.y())[x + bounds.x()])
          continue;
        const auto visible = blendReference.pixel(x + bounds.x(), y + bounds.y());
        auto original = cv::Vec4b(qBlue(visible), qGreen(visible), qRed(visible), 255);
        const auto raw = blendReference.pixel(x + bounds.x(), y + bounds.y());
        if (cornerPass) {
          const int lo = std::min({qRed(raw), qGreen(raw), qBlue(raw)}),
                    hi = std::max({qRed(raw), qGreen(raw), qBlue(raw)});
          if (lo > 235 || hi < 35)
            continue;
        }
        if (cornerPass) {
          const auto blended = blendReference.pixel(x + bounds.x(), y + bounds.y());
          original = cv::Vec4b(qBlue(blended), qGreen(blended), qRed(blended), 255);
        }
        const int gx = std::min(small.width - 1, int(x * scale)), gy = std::min(small.height - 1, int(y * scale));
        cv::Vec3f delta;
        for (int c = 0; c < 3; ++c)
          delta[c] = float(original[c] - mean[c]);
        if (haveRingRef && !binary.at<uchar>(y, x)) {
          // Surrounding paper: close to the local paper and sharing its colour cast (grey halftone,
          // show-through and anti-aliased type pass a brightness test but are not paper).
          bool ringPaper = true;
          for (int c = 0; c < 3; ++c)
            if (std::abs(original[c] - ringRef[c]) > 45)
              ringPaper = false;
          if (std::abs((original[2] - original[1]) - (ringRef[2] - ringRef[1])) > 18
              || std::abs((original[1] - original[0]) - (ringRef[1] - ringRef[0])) > 18)
            ringPaper = false;
          if (ringPaper) {
            ringSamples[size_t(gy) * small.width + gx].push_back(delta);
            ++ringCount;
          }
        }
        bool paper = true;
        if (cornerPass) {
          const double g = (original[2] * 11 + original[1] * 16 + original[0] * 5) / 32.;
          const double donorGray = (mean[2] * 11 + mean[1] * 16 + mean[0] * 5) / 32.;
          paper = original[2] > original[1] + 8 && original[1] > original[0] + 4 && g > donorGray * .45;
          if (haveLocalPaper)
            for (int c = 0; c < 3; ++c)
              if (std::abs(original[c] - localPaper[c]) > 28)
                paper = false;
        } else
          for (int c = 0; c < 3; ++c)
            if (original[c] < mean[c] - 45 || original[c] > mean[c] + 45)
              paper = false;
        if (!paper)
          continue;
        localSamples[size_t(gy) * small.width + gx].push_back(delta);
        ++count;
        // Without a measurable ring of paper, surrounding evidence keeps the older rule: near the
        // sample and sharing its colour cast.
        if (!haveRingRef && !binary.at<uchar>(y, x) && std::abs(delta[2] - delta[1]) <= 18
            && std::abs(delta[1] - delta[0]) <= 18) {
          ringSamples[size_t(gy) * small.width + gx].push_back(delta);
          ++ringCount;
        }
      }
    }
    // A zone covers what should disappear: tanned page edges, mild stains, show-through. Measuring
    // the tone under it brought those back as soft blotches, and the outermost (tanned) colour
    // spread over the canvas beyond the scan. The paper just outside the zone sets the tone
    // instead, interpolated smoothly across the zone; the zone's own paper counts only when no
    // usable paper surrounds it.
    const bool ringOnly = !cornerPass && !fillingOffcuts && ringCount >= 8;
    if (ringOnly) {
      localSamples.swap(ringSamples);
      count = ringCount;
    }
    if (count >= 8) {
      // Local medians suppress isolated brown debris and residual ink. Intact
      // paper inside a wide fill is useful tone evidence, but not a texture donor.
      for (int gy = 0; gy < small.height; ++gy)
        for (int gx = 0; gx < small.width; ++gx) {
          auto& values = localSamples[size_t(gy) * small.width + gx];
          if (values.empty())
            continue;
          auto& delta = sum.at<cv::Vec3f>(gy, gx);
          for (int c = 0; c < 3; ++c) {
            auto mid = values.begin() + values.size() / 2;
            std::nth_element(values.begin(), mid, values.end(),
                             [c](const auto& a, const auto& b) { return a[c] < b[c]; });
            delta[c] = (*mid)[c] * float(values.size());
          }
          weight.at<float>(gy, gx) = float(values.size());
        }
      const double sigma = std::max(2.0, feather * scale * .75);
      cv::GaussianBlur(sum, sum, cv::Size(), sigma);
      cv::GaussianBlur(weight, weight, cv::Size(), sigma);
      // Extend nearby measured paper colours into the repair. A whole-zone
      // average at unsupported cells creates bands on long frames and corners.
      if (cornerPass) {
        // A separately traced tear has a compact local boundary. Keep its
        // robust local mean as the extrapolation anchor rather than borrowing
        // the nearest possibly imperfect synthetic edge.
        cv::Vec3d localTotal(0, 0, 0);
        double localWeight = 0;
        for (int y = 0; y < sum.rows; ++y)
          for (int x = 0; x < sum.cols; ++x) {
            localTotal += cv::Vec3d(sum.at<cv::Vec3f>(y, x));
            localWeight += weight.at<float>(y, x);
          }
        for (int y = 0; y < sum.rows; ++y)
          for (int x = 0; x < sum.cols; ++x) {
            float w = weight.at<float>(y, x);
            auto& delta = sum.at<cv::Vec3f>(y, x);
            for (int c = 0; c < 3; ++c)
              delta[c] = std::clamp(w > 1e-5f ? delta[c] / w : float(localTotal[c] / localWeight), -96.f, 96.f);
          }
        correction = sum;
      } else {
        double maxWeight = 0;
        cv::minMaxLoc(weight, nullptr, &maxWeight);
        cv::Mat unsupported(small, CV_8U, cv::Scalar(255)), field = cv::Mat::zeros(small, CV_32FC3);
        for (int y = 0; y < sum.rows; ++y)
          for (int x = 0; x < sum.cols; ++x) {
            const float w = weight.at<float>(y, x);
            if (w <= std::max(1e-5, maxWeight * .01))
              continue;
            unsupported.at<uchar>(y, x) = 0;
            auto& delta = field.at<cv::Vec3f>(y, x);
            for (int c = 0; c < 3; ++c)
              delta[c] = std::clamp(sum.at<cv::Vec3f>(y, x)[c] / w, -96.f, 96.f);
          }
        if (ringOnly) {
          // Measured cells keep their value; weakly supported cells lean on the coarser levels.
          const float threshold = float(std::max(1e-5, maxWeight * .01));
          cv::Mat value = cv::Mat::zeros(small, CV_32FC3), alpha(small, CV_32F);
          for (int y = 0; y < sum.rows; ++y)
            for (int x = 0; x < sum.cols; ++x) {
              const float w = weight.at<float>(y, x);
              alpha.at<float>(y, x) = std::min(1.f, w / threshold);
              if (w > 1e-5f)
                for (int c = 0; c < 3; ++c)
                  value.at<cv::Vec3f>(y, x)[c] = std::clamp(sum.at<cv::Vec3f>(y, x)[c] / w, -96.f, 96.f);
            }
          field = pushPull(value, alpha);
        } else {
          cv::Mat nearestDistance, labels;
          cv::distanceTransform(unsupported, nearestDistance, labels, cv::DIST_L2, 5, cv::DIST_LABEL_PIXEL);
          std::vector<cv::Vec3f> measured(size_t(small.area()) + 1);
          for (int y = 0; y < field.rows; ++y)
            for (int x = 0; x < field.cols; ++x)
              if (!unsupported.at<uchar>(y, x))
                measured[labels.at<int>(y, x)] = field.at<cv::Vec3f>(y, x);
          for (int y = 0; y < field.rows; ++y)
            for (int x = 0; x < field.cols; ++x)
              if (unsupported.at<uchar>(y, x))
                field.at<cv::Vec3f>(y, x) = measured[labels.at<int>(y, x)];
        }
        cv::GaussianBlur(field, field, cv::Size(), std::max(.6, feather * scale * .15));
        correction = field;
      }
      for (int y = 0; y < quilt.rows; ++y) {
        if (y % 128 == 0 && cancel)
          cancel();
        for (int x = 0; x < quilt.cols; ++x) {
          float gx = float(x) * correction.cols / quilt.cols, gy = float(y) * correction.rows / quilt.rows;
          int ix = std::min(int(gx), correction.cols - 1), iy = std::min(int(gy), correction.rows - 1),
              jx = std::min(ix + 1, correction.cols - 1), jy = std::min(iy + 1, correction.rows - 1);
          float fx = gx - ix, fy = gy - iy;
          auto delta = (correction.at<cv::Vec3f>(iy, ix) * (1 - fx) + correction.at<cv::Vec3f>(iy, jx) * fx) * (1 - fy)
                       + (correction.at<cv::Vec3f>(jy, ix) * (1 - fx) + correction.at<cv::Vec3f>(jy, jx) * fx) * fy;
          auto& pixel = quilt.at<cv::Vec4b>(y, x);
          for (int c = 0; c < 3; ++c)
            pixel[c] = cv::saturate_cast<uchar>(pixel[c] + delta[c]);
        }
      }
    }
  }
  QImage canvas = previewInPlace
                      ? QImage(image.bits(), image.width(), image.height(), image.bytesPerLine(), QImage::Format_RGB32)
                      : image.convertToFormat(QImage::Format_RGB32);
  for (int y = 0; y < bounds.height(); ++y) {
    if (y % 128 == 0 && cancel)
      cancel();
    auto* row = reinterpret_cast<QRgb*>(canvas.scanLine(y + bounds.y()));
    const auto* covered = mask.constScanLine(y);
    for (int x = 0; x < bounds.width(); ++x) {
      const float d = distance.at<float>(y, x);
      if (!covered[x] && (!feather || d >= feather))
        continue;
      const auto v = quilt.at<cv::Vec4b>(y, x);
      const QRgb old = row[x + bounds.x()];
      float a = 1.f;
      if (!covered[x]) {
        float t = std::clamp(1.f - d / feather, 0.f, 1.f);
        a = t * t * (3.f - 2.f * t);
      }
      row[x + bounds.x()] = qRgb(qRound(qRed(old) * (1 - a) + v[2] * a), qRound(qGreen(old) * (1 - a) + v[1] * a),
                                 qRound(qBlue(old) * (1 - a) + v[0] * a));
    }
  }


  if (!previewInPlace) {
    if (image.isGrayscale()) {
      QImage gray = canvas.convertToFormat(QImage::Format_Grayscale8);
      image = image.format() == QImage::Format_Indexed8 ? gray.convertToFormat(image.format(), image.colorTable())
                                                        : gray.convertToFormat(image.format());
    } else
      image = canvas.convertToFormat(image.format());
  }
  // Finish each missing corner separately. Its local paper boundary supplies
  // the tone; the normal zone's whole-page tone field remains unchanged.
  for (const auto& corner : corners) {
    QPolygonF cornerSource = source;
    bool sameSource = true;
    try {
      validateTextureSource(base.size(), corner, cornerSource);
    } catch (const std::runtime_error&) {
      cornerSource = findMarginTextureSource(base, corner, {}, pixelsPerMM);
      sameSource = false;
    }
    // The same source gives the same donors: reuse them rather than warp and clean them again.
    applyTextureFillImpl(image, base, corner, cornerSource, seed, cancel, featherMM, pixelsPerMM, missingPaperMask,
                         evidence, true, fillingOffcuts, previewInPlace, nullptr, extraSources, grainOnly,
                         sameSource ? &prepared : nullptr);
  }
}
QRect applyTextureFillPreview(QImage& image,
                              const QImage& sampleImage,
                              const QPolygonF& target,
                              const QPolygonF& source,
                              quint32 seed,
                              const std::function<void()>& cancel,
                              double featherMM,
                              double pixelsPerMM,
                              const QImage& mask,
                              const QImage& evidence,
                              const std::vector<QPolygonF>& extraSources,
                              bool grainOnly) {
  if (image.format() != QImage::Format_RGB32)
    throw std::runtime_error("Preview canvas must be RGB32");
  QRect affected;
  try {
    applyTextureFillImpl(image, sampleImage, target, source, seed, cancel, featherMM, pixelsPerMM, mask, evidence,
                         false, false, true, &affected, extraSources, grainOnly);
    return affected;
  } catch (const cv::Exception& error) {
    if (error.code == cv::Error::StsNoMem)
      throw std::bad_alloc();
    throw std::runtime_error(error.what());
  }
}
void applyTextureFill(QImage& image,
                      const QImage& sampleImage,
                      const QPolygonF& target,
                      const QPolygonF& source,
                      quint32 seed,
                      const std::function<void()>& cancel,
                      double featherMM,
                      double pixelsPerMM,
                      const QImage& missingPaperMask,
                      const QImage& evidenceImage,
                      bool fillingOffcuts,
                      const std::vector<QPolygonF>& extraSources,
                      bool grainOnly) {
  try {
    applyTextureFillImpl(image, sampleImage, target, source, seed, cancel, featherMM, pixelsPerMM, missingPaperMask,
                         evidenceImage, false, fillingOffcuts, false, nullptr, extraSources, grainOnly);
  } catch (const cv::Exception& error) {
    if (error.code == cv::Error::StsNoMem)
      throw std::bad_alloc();
    throw TextureFillError(std::string("Texture fill: ") + error.what());
  }
}

bool fillOffcutsFromPaper(QImage& image,
                          const QImage& donorImage,
                          const QImage& offcutMask,
                          const std::vector<QPolygonF>& exclusions,
                          double pixelsPerMM,
                          const std::function<void()>& cancel,
                          const std::vector<QPolygonF>& preferredSources) {
  if (offcutMask.size() != image.size() || donorImage.size() != image.size())
    fail("Offcut texture: image and mask sizes differ.");
  QImage gray = offcutMask.convertToFormat(QImage::Format_Grayscale8);
  cv::Mat mask(gray.height(), gray.width(), CV_8UC1, gray.bits(), gray.bytesPerLine());
  std::vector<std::vector<cv::Point>> contours;
  std::vector<cv::Vec4i> hierarchy;
  cv::findContours(mask.clone(), contours, hierarchy, cv::RETR_CCOMP, cv::CHAIN_APPROX_SIMPLE);
  std::vector<QPolygonF> targets;
  for (size_t i = 0; i < contours.size(); ++i) {
    if (hierarchy[i][3] >= 0 || contours[i].size() < 3)
      continue;
    QPolygonF polygon;
    auto append = [&](int index) {
      for (auto p : contours[index])
        polygon << QPointF(p.x + .5, p.y + .5);
      polygon << polygon[polygon.size() - int(contours[index].size())];
    };
    append(int(i));
    auto start = polygon.first();
    for (int child = hierarchy[i][2]; child >= 0; child = hierarchy[child][0]) {
      if (contours[child].size() < 3)
        continue;
      append(child);
      polygon << start;
    }
    targets.push_back(polygon);
  }
  if (targets.empty())
    return true;
  auto blocked = exclusions;
  blocked.insert(blocked.end(), targets.begin(), targets.end());
  bool all = true;
  for (const auto& target : targets) {
    if (cancel)
      cancel();
    QPolygonF source;
    std::vector<QPolygonF> sources;
    try {
      source = findOffcutTextureSource(donorImage, target, blocked, pixelsPerMM, cancel);
    } catch (const std::runtime_error&) {
      if (cancel)
        cancel();
      // A full-margin named zone can exclude every automatic candidate. Its
      // selected donor is immutable scanned paper and remains usable here.
      for (const auto& preferred : preferredSources) {
        try {
          validateTextureSource(donorImage.size(), target, preferred);
          for (const auto& area : blocked) {
            validateTextureSource(donorImage.size(), area, preferred);
            QPainterPath a, b;
            a.setFillRule(Qt::WindingFill);
            a.addPolygon(area);
            b.addPolygon(preferred);
            if (a.intersects(b))
              throw TextureFillError("Offcut donor overlaps a fill zone.", TextureFillError::Kind::OverlappingSources);
          }
          source = preferred;
          break;
        } catch (const std::runtime_error&) {
        }
      }
      if (source.isEmpty()) {
        all = false;
        continue;
      }
    }
    try {
      applyTextureFill(image, donorImage, target, source, 1, cancel, 2, pixelsPerMM, offcutMask, QImage(), true,
                       sources);
    } catch (const std::runtime_error&) {
      all = false;
    }
  }
  return all;
}

QImage renderFillZonesToSource(const QImage& source, const ZoneSet& zones) {
  if (source.isNull())
    fail("Merge: cannot read the source image.");
  for (const auto& zone : zones) {
    auto prop = zone.properties().locateOrDefault<FillColorProperty>();
    if (prop->textureEnabled())
      for (const auto& target : zones)
        validateTextureSource(source.size(), target.spline().toPolygon(), prop->textureSource());
  }
  QImage result = source.convertToFormat(source.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);
  for (const auto& zone : zones) {
    auto prop = zone.properties().locateOrDefault<FillColorProperty>();
    if (prop->textureEnabled())
      applyTextureFill(result, source, zone.spline().toPolygon(), prop->textureSource(), prop->textureSeed(), {},
                       prop->textureFeatherMM(), 0, QImage(), QImage(), false, prop->extraTextureSources(),
                       prop->textureGrainOnly());
    else {
      QPainter p(&result);
      p.setPen(Qt::NoPen);
      QColor color = prop->color();
      if (result.isGrayscale())
        color = QColor(qGray(color.rgb()), qGray(color.rgb()), qGray(color.rgb()));
      p.setBrush(color);
      p.drawPolygon(zone.spline().toPolygon(), Qt::WindingFill);
    }
  }
  if (source.isGrayscale())
    result = result.convertToFormat(QImage::Format_Grayscale8);
  return result;
}
QString textureFillCacheSignature(const ZoneSet& zones) {
  for (const auto& zone : zones)
    if (zone.properties().locateOrDefault<FillColorProperty>()->textureEnabled())
      return "|texture-fill-grain-v13";
  return {};
}

}  // namespace output
