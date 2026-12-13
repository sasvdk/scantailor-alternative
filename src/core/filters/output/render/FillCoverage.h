// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QSize>
#include <algorithm>
#include <cmath>
#include <vector>

namespace output {
namespace fill_coverage {
inline QPainterPath zonePath(const QPolygonF& poly) {
  QPainterPath path;
  path.setFillRule(Qt::WindingFill);
  path.addPolygon(poly);
  path.closeSubpath();
  return path;
}
// Square erosion of a 0/255 mask by r pixels; outside the page counts as set, so a fill that
// runs to the page edge keeps its full strength there.
// Erodes only the pixels inside area; pixels outside area count as set, like pixels outside the
// page. Callers that pass a smaller area than the page must leave a margin of unset pixels of
// more than r around the set pixels, so that the result equals the whole-page erosion.
inline void erodeArea(QImage& mask, const QRect& area, int r) {
  if (r <= 0 || area.isEmpty())
    return;
  const int width = area.width();
  const int height = area.height();
  const qsizetype stride = mask.bytesPerLine();
  uchar* const origin = mask.bits() + area.top() * stride + area.left();
  const int farAway = 1 << 20;

  // Horizontal pass: distance to the nearest unset pixel, forwards and backwards.
  std::vector<int> run(width);
  for (int y = 0; y < height; ++y) {
    uchar* row = origin + y * stride;
    int distance = farAway;
    for (int x = 0; x < width; ++x) {
      distance = row[x] ? distance + 1 : 0;
      run[x] = distance;
    }
    distance = farAway;
    for (int x = width - 1; x >= 0; --x) {
      distance = row[x] ? distance + 1 : 0;
      if (std::min(run[x], distance) <= r)
        row[x] = 0;
    }
  }

  // Vertical pass, row by row. The top-down sweep only records which pixels are too close to an
  // unset pixel above; the bottom-up sweep then reads the unchanged pixels again, as the
  // column-wise version did, and clears every pixel that is close to an unset pixel either way.
  std::vector<int> columnRun(width, farAway);
  std::vector<uchar> nearAbove(size_t(width) * height);
  for (int y = 0; y < height; ++y) {
    const uchar* row = origin + y * stride;
    uchar* flags = nearAbove.data() + size_t(y) * width;
    for (int x = 0; x < width; ++x) {
      columnRun[x] = row[x] ? columnRun[x] + 1 : 0;
      flags[x] = columnRun[x] <= r;
    }
  }
  std::fill(columnRun.begin(), columnRun.end(), farAway);
  for (int y = height - 1; y >= 0; --y) {
    uchar* row = origin + y * stride;
    const uchar* flags = nearAbove.data() + size_t(y) * width;
    for (int x = 0; x < width; ++x) {
      columnRun[x] = row[x] ? columnRun[x] + 1 : 0;
      if (flags[x] || columnRun[x] <= r)
        row[x] = 0;
    }
  }
}

inline void erode(QImage& mask, int r) {
  erodeArea(mask, mask.rect(), r);
}

// Clears the pixels of area in a Grayscale8 image.
inline void clearArea(QImage& image, const QRect& area) {
  for (int y = area.top(); y <= area.bottom(); ++y)
    std::fill_n(image.scanLine(y) + area.left(), area.width(), uchar(0));
}

// The part of the page a zone can touch: its bounding box widened by margin pixels.
inline QRect reachBox(const QPolygonF& poly, double margin, const QRect& page) {
  return poly.boundingRect().adjusted(-margin, -margin, margin, margin).toAlignedRect().intersected(page);
}

// Paints the zone with its feathered edge into scratch, clipped to box, and tells whether any
// of those pixels lies outside what the later zones already cover.
inline bool reachShowsOutsideCovered(QImage& scratch,
                                     const QImage& covered,
                                     const QPainterPath& path,
                                     double feather,
                                     const QRect& box) {
  {
    QPainter p(&scratch);
    p.setClipRect(box);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setBrush(Qt::white);
    QPen pen(Qt::white, 2 * feather + 4);
    pen.setJoinStyle(Qt::RoundJoin);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    p.drawPath(path);
  }
  bool visible = false;
  for (int y = box.top(); y <= box.bottom() && !visible; ++y) {
    const uchar* reach = scratch.constScanLine(y);
    const uchar* coveredRow = covered.constScanLine(y);
    for (int x = box.left(); x <= box.right(); ++x) {
      if (reach[x] && !coveredRow[x]) {
        visible = true;
        break;
      }
    }
  }
  clearArea(scratch, box);
  return visible;
}

// Adds the part the zone paints at full strength (its area less the feathered band) to covered.
// scratch must be all zero on entry and is all zero again on return.
inline void addFullStrength(QImage& covered,
                            QImage& scratch,
                            const QPolygonF& poly,
                            const QPainterPath& path,
                            double feather) {
  const int erosion = int(std::ceil(feather)) + 2;
  // More than the erosion radius of unset pixels around the zone, so that eroding only this box
  // gives what eroding the whole page gives.
  const QRect box = reachBox(poly, erosion + 3, covered.rect());
  if (box.isEmpty())
    return;
  {
    QPainter p(&scratch);
    p.setClipRect(box);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawPath(path);
  }
  erodeArea(scratch, box, erosion);
  for (int y = box.top(); y <= box.bottom(); ++y) {
    uchar* coveredRow = covered.scanLine(y);
    const uchar* fullStrength = scratch.constScanLine(y);
    for (int x = box.left(); x <= box.right(); ++x)
      coveredRow[x] |= fullStrength[x];
  }
  clearArea(scratch, box);
}
}  // namespace fill_coverage

// Fill zones that later zones cover completely (1.0.79). Zones are painted in order, so a zone
// whose area, with its feathered edge, lies inside the fully painted part of the zones after it
// does not show in the result and need not be rendered. Stacked presets (a wider frame thrown
// over one that missed a bit) then cost one render, not one per preset.
// polys: the zones in page pixels; feathers: each zone's feather width in pixels (0 for solid).
inline std::vector<bool> fillZonesHiddenByLater(const std::vector<QPolygonF>& polys,
                                                const std::vector<double>& feathers,
                                                const QSize& size) {
  using namespace fill_coverage;
  std::vector<bool> hidden(polys.size(), false);
  if (polys.size() < 2 || size.isEmpty())
    return hidden;
  QImage covered(size, QImage::Format_Grayscale8);
  covered.fill(0);
  // Zeroed once; each zone clears again the box it used, so no zone pays for the whole page.
  QImage scratch(size, QImage::Format_Grayscale8);
  scratch.fill(0);
  for (size_t k = polys.size(); k-- > 0;) {
    const QPainterPath path = zonePath(polys[k]);
    const double feather = std::max(0.0, feathers[k]);
    if (k + 1 < polys.size()) {
      // This zone's reach: its area plus its feathered edge and two pixels of margin.
      const QRect box = reachBox(polys[k], feather + 3, covered.rect());
      if (box.isEmpty() || !reachShowsOutsideCovered(scratch, covered, path, feather, box)) {
        hidden[k] = true;
        continue;
      }
    }
    // The first zone is painted at the bottom, so nothing is tested against its coverage.
    if (k > 0)
      addFullStrength(covered, scratch, polys[k], path, feather);
  }
  return hidden;
}
}  // namespace output
