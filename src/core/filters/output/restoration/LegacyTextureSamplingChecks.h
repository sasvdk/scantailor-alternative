#pragma once
#include <QPainter>
#include <QPainterPath>
// SPDX-License-Identifier: GPL-3.0-or-later
// Frozen test16 donor search, only for before/after measurement. Never used for application rendering.
#include <opencv2/imgproc.hpp>
namespace output {
QPolygonF legacyMarginTextureSource(const QImage& image,
                                    const QPolygonF& target,
                                    const std::vector<QPolygonF>& exclusions,
                                    double pixelsPerMM) {
  if (image.isNull())
    throw std::runtime_error("Automatic texture: no page image available.");
  if (pixelsPerMM <= 0)
    pixelsPerMM = image.dotsPerMeterX() > 0 ? image.dotsPerMeterX() / 1000.0 : 300.0 / 25.4;
  double scale = std::min(1.0, 1200.0 / std::max(image.width(), image.height()));
  QImage reduced = image
                       .scaled(std::max(1, qRound(image.width() * scale)), std::max(1, qRound(image.height() * scale)),
                               Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                       .convertToFormat(QImage::Format_RGB32);
  const double sx = double(reduced.width()) / image.width(), sy = double(reduced.height()) / image.height();
  QTransform map;
  map.scale(sx, sy);
  const int w = reduced.width(), h = reduced.height(), pad = std::max(2, qRound(2 * pixelsPerMM * scale));
  QImage blocked(reduced.size(), QImage::Format_Grayscale8);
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
                    .intersected(reduced.rect());
  std::vector<int> levels;
  auto collect = [&](QRect area) {
    for (int y = area.top(); y <= area.bottom(); y += 2)
      for (int x = area.left(); x <= area.right(); x += 2)
        if (!blocked.constScanLine(y)[x])
          levels.push_back(qGray(reduced.pixel(x, y)));
  };
  collect(local);
  if (levels.size() < 20)
    collect(reduced.rect());
  if (levels.empty())
    throw std::runtime_error(
        "Automatic texture: no unfilled paper is available. Use Shift-drag and select a source manually.");
  std::sort(levels.begin(), levels.end());
  int lo = levels[levels.size() / 2], hi = levels[levels.size() * 85 / 100];
  if (hi < 45) {
    levels.clear();
    collect(reduced.rect());
    if (levels.empty())
      throw std::runtime_error("Automatic texture: no unfilled margin is available.");
    std::sort(levels.begin(), levels.end());
    lo = levels[levels.size() * 90 / 100];
    hi = levels[levels.size() * 97 / 100];
    local = reduced.rect();
  }
  cv::Vec3d reference(0, 0, 0);
  int n = 0;
  auto estimate = [&](QRect area) {
    for (int y = area.top(); y <= area.bottom(); y += 2)
      for (int x = area.left(); x <= area.right(); x += 2) {
        auto pixel = reduced.pixel(x, y);
        int g = qGray(pixel);
        if (!blocked.constScanLine(y)[x] && g >= lo && g <= hi) {
          reference += cv::Vec3d(qBlue(pixel), qGreen(pixel), qRed(pixel));
          ++n;
        }
      }
  };
  estimate(local);
  if (!n)
    estimate(reduced.rect());
  if (!n)
    throw std::runtime_error("Automatic texture: cannot estimate paper colour. Select a source manually.");
  reference /= n;
  double luminance = (reference[2] * 11 + reference[1] * 16 + reference[0] * 5) / 32;
  if (luminance < 45)
    throw std::runtime_error(
        "Automatic texture: the available area is too dark to identify clean paper. Select a source manually.");
  cv::Mat color(h, w, CV_8UC4, reduced.bits(), reduced.bytesPerLine()), bgr;
  cv::cvtColor(color, bgr, cv::COLOR_BGRA2BGR);
  cv::Mat sums, squares;
  cv::integral(bgr, sums, squares, CV_64F, CV_64F);
  cv::Mat bad(h, w, CV_8UC1), badSum;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      int g = qGray(reduced.pixel(x, y));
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
    for (int y = 2; y + side < h - 2; y += step)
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
  if (chosen.isEmpty())
    throw std::runtime_error(
        "Automatic texture: no clean margin sample was found. Use Shift-drag and select a texture source manually.");
  QRectF box(chosen.x() / sx, chosen.y() / sy, chosen.width() / sx, chosen.height() / sy);
  QPolygonF result{box.topLeft(), box.topRight(), box.bottomRight(), box.bottomLeft()};
  validateTextureSource(image.size(), target, result);
  for (const auto& zone : exclusions)
    validateTextureSource(image.size(), zone, result);
  return result;
}
}  // namespace output
