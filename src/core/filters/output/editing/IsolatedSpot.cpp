// SPDX-License-Identifier: GPL-3.0-or-later
#include "IsolatedSpot.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <stdexcept>
#include <cstdio>
namespace output {
// Ctrl-click on a speck (1.0.78): the user has decided the mark is a speck, so there is no guess
// any more whether it might be a letter. What is still checked is what the fill zone needs: a
// mark near the click, at most 5 mm, with clean paper around it (so the zone covers nothing else).
QPolygonF isolatedSpotZone(const QImage& input, QPointF point, double ppm, double clickRadiusPixels) {
  auto refuse = [](const char* why) { throw std::runtime_error(why); };
  const char* noMark = "No mark here to remove. Click on the speck or right next to it.";
  if (input.isNull() || !std::isfinite(point.x()) || !std::isfinite(point.y())
      || !input.rect().contains(point.toPoint()))
    refuse(noMark);
  ppm = std::clamp(ppm, 1., 100.);
  const int radius = qRound(10 * ppm), gap = std::max(4, qRound(.65 * ppm)), pad = std::max(2, qRound(.12 * ppm));
  QRect area = QRect(point.toPoint() - QPoint(radius, radius), QSize(2 * radius + 1, 2 * radius + 1))
                   .intersected(input.rect());
  auto image = input.copy(area).convertToFormat(QImage::Format_RGB32);
  std::vector<QRgb> colors;
  for (int y = 0; y < image.height(); y += 2)
    for (int x = 0; x < image.width(); x += 2)
      colors.push_back(image.pixel(x, y));
  std::sort(colors.begin(), colors.end(), [](QRgb a, QRgb b) { return qGray(a) < qGray(b); });
  double red = 0, green = 0, blue = 0;
  int n = 0;
  for (size_t i = colors.size() * 65 / 100; i < colors.size() * 85 / 100; ++i) {
    red += qRed(colors[i]);
    green += qGreen(colors[i]);
    blue += qBlue(colors[i]);
    ++n;
  }
  if (!n)
    refuse(noMark);
  red /= n;
  green /= n;
  blue /= n;
  const double paper = (11 * red + 16 * green + 5 * blue) / 32.;
  if (paper < 90)
    refuse("The paper around this mark is too dark to tell the mark apart. Draw a fill zone around it by hand.");
  const int width = image.width(), height = image.height();
  std::vector<unsigned char> mask(size_t(width) * height), selected(mask.size());
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x) {
      auto p = image.pixel(x, y);
      double difference = (std::abs(qRed(p) - red) + std::abs(qGreen(p) - green) + std::abs(qBlue(p) - blue)) / 3.;
      mask[size_t(y) * width + x] = difference >= 18 && (qGray(p) < paper - 14 || qGray(p) > paper + 30);
    }
  const int reach = qRound(std::clamp(clickRadiusPixels > 0 ? clickRadiusPixels : ppm * .9, 4., std::max(4., 2 * ppm)));
  QPoint click = point.toPoint() - area.topLeft(), seed(-1, -1);
  int distance = reach * reach + 1;
  for (int y = std::max(0, click.y() - reach); y <= std::min(height - 1, click.y() + reach); ++y)
    for (int x = std::max(0, click.x() - reach); x <= std::min(width - 1, click.x() + reach); ++x) {
      int d = (x - click.x()) * (x - click.x()) + (y - click.y()) * (y - click.y());
      if (d <= reach * reach && mask[size_t(y) * width + x] && d < distance) {
        seed = QPoint(x, y);
        distance = d;
      }
    }
  if (seed.x() < 0)
    refuse(noMark);
  std::vector<QPoint> component{seed};
  selected[size_t(seed.y()) * width + seed.x()] = 1;
  QRect box(seed, QSize(1, 1));
  for (size_t i = 0; i < component.size(); ++i) {
    auto p = component[i];
    box = box.united(QRect(p, QSize(1, 1)));
    if (box.width() > 5 * ppm || box.height() > 5 * ppm || component.size() > size_t(25 * ppm * ppm))
      refuse("This mark is larger than 5 mm. Draw a fill zone around it by hand.");
    for (int dy = -1; dy <= 1; ++dy)
      for (int dx = -1; dx <= 1; ++dx) {
        int x = p.x() + dx, y = p.y() + dy;
        if (x < 0 || y < 0 || x >= width || y >= height)
          continue;
        size_t j = size_t(y) * width + x;
        if (mask[j] && !selected[j]) {
          selected[j] = 1;
          component.emplace_back(x, y);
        }
      }
  }
  if (qEnvironmentVariableIsSet("STA_SPOT_TRACE"))
    std::fprintf(stderr, "spot click %.1f %.1f box %d %d %d %d pixels %zu\n", point.x(), point.y(), box.x(), box.y(),
                 box.width(), box.height(), component.size());
  auto guard = box.adjusted(-gap - pad, -gap - pad, gap + pad, gap + pad);
  if (!image.rect().contains(guard))
    refuse("This mark is too close to the edge of the page. Draw a fill zone around it by hand.");
  for (int y = guard.top(); y <= guard.bottom(); ++y)
    for (int x = guard.left(); x <= guard.right(); ++x) {
      size_t i = size_t(y) * width + x;
      if (mask[i] && !selected[i])
        refuse("This mark is too close to other ink. Draw a fill zone around it by hand.");
    }
  box.adjust(-pad, -pad, pad, pad);
  QRectF result(box.translated(area.topLeft()));
  return {result.topLeft(), result.topRight(), result.bottomRight(), result.bottomLeft()};
}
}  // namespace output
