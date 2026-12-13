// SPDX-License-Identifier: GPL-3.0-or-later
// Checks the fill coverage test (render/FillCoverage.h) against the straightforward version it
// replaced: whole-page erosion per zone, column-wise vertical pass.

#include <QImage>
#include <QPainter>
#include <QPolygonF>
#include <boost/test/unit_test.hpp>
#include <random>

#include "../../core/filters/output/render/FillCoverage.h"

namespace imageproc {
namespace tests {
namespace {
// The original erosion: whole image, scanLine() per pixel, vertical pass along columns.
void referenceErode(QImage& mask, int r) {
  if (r <= 0) {
    return;
  }
  const int w = mask.width();
  const int h = mask.height();
  std::vector<int> run(std::max(w, h));
  auto pass = [&](int count, int length, auto at) {
    for (int i = 0; i < count; ++i) {
      int d = 1 << 20;
      for (int j = 0; j < length; ++j) {
        d = *at(i, j) ? d + 1 : 0;
        run[j] = d;
      }
      d = 1 << 20;
      for (int j = length - 1; j >= 0; --j) {
        d = *at(i, j) ? d + 1 : 0;
        run[j] = std::min(run[j], d);
      }
      for (int j = 0; j < length; ++j) {
        if (run[j] <= r) {
          *at(i, j) = 0;
        }
      }
    }
  };
  pass(h, w, [&](int y, int x) { return mask.scanLine(y) + x; });
  pass(w, h, [&](int x, int y) { return mask.scanLine(y) + x; });
}

// The original hidden-zone test: a whole-page scratch image cleared, eroded and merged per zone.
std::vector<bool> referenceHidden(const std::vector<QPolygonF>& polys,
                                  const std::vector<double>& feathers,
                                  const QSize& size) {
  using namespace output::fill_coverage;
  std::vector<bool> hidden(polys.size(), false);
  if (polys.size() < 2 || size.isEmpty()) {
    return hidden;
  }
  QImage covered(size, QImage::Format_Grayscale8);
  covered.fill(0);
  QImage scratch(size, QImage::Format_Grayscale8);
  for (size_t k = polys.size(); k-- > 0;) {
    const QPainterPath path = zonePath(polys[k]);
    const double feather = std::max(0.0, feathers[k]);
    if (k + 1 < polys.size()) {
      const QRect box = polys[k]
                            .boundingRect()
                            .adjusted(-feather - 3, -feather - 3, feather + 3, feather + 3)
                            .toAlignedRect()
                            .intersected(covered.rect());
      if (box.isEmpty()) {
        hidden[k] = true;
        continue;
      }
      scratch.fill(0);
      {
        QPainter p(&scratch);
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
        const uchar* a = scratch.constScanLine(y);
        const uchar* c = covered.constScanLine(y);
        for (int x = box.left(); x <= box.right(); ++x) {
          if (a[x] && !c[x]) {
            visible = true;
            break;
          }
        }
      }
      if (!visible) {
        hidden[k] = true;
        continue;
      }
    }
    scratch.fill(0);
    {
      QPainter p(&scratch);
      p.setRenderHint(QPainter::Antialiasing, false);
      p.setPen(Qt::NoPen);
      p.setBrush(Qt::white);
      p.drawPath(path);
    }
    referenceErode(scratch, int(std::ceil(feather)) + 2);
    for (int y = 0; y < size.height(); ++y) {
      uchar* c = covered.scanLine(y);
      const uchar* s = scratch.constScanLine(y);
      for (int x = 0; x < size.width(); ++x) {
        c[x] |= s[x];
      }
    }
  }
  return hidden;
}

QImage randomMask(const QSize& size, const QRect& inside, double density, std::mt19937& rng) {
  QImage mask(size, QImage::Format_Grayscale8);
  mask.fill(0);
  std::uniform_real_distribution<double> unit(0.0, 1.0);
  for (int y = inside.top(); y <= inside.bottom(); ++y) {
    for (int x = inside.left(); x <= inside.right(); ++x) {
      mask.scanLine(y)[x] = unit(rng) < density ? 255 : 0;
    }
  }
  return mask;
}

QPolygonF randomZone(const QSize& page, std::mt19937& rng) {
  std::uniform_int_distribution<int> kind(0, 3);
  std::uniform_real_distribution<double> unit(0.0, 1.0);
  const double w = page.width();
  const double h = page.height();
  switch (kind(rng)) {
    case 0: {  // frame-like rectangle, may touch or pass the page edge
      const double left = (unit(rng) - 0.15) * w * 0.6;
      const double top = (unit(rng) - 0.15) * h * 0.6;
      const double right = w * (0.4 + 0.75 * unit(rng));
      const double bottom = h * (0.4 + 0.75 * unit(rng));
      return QPolygonF(QRectF(QPointF(left, top), QPointF(right, bottom)));
    }
    case 1: {  // small rectangle inside the page
      const double left = unit(rng) * w * 0.8;
      const double top = unit(rng) * h * 0.8;
      return QPolygonF(QRectF(left, top, 4 + unit(rng) * w * 0.3, 4 + unit(rng) * h * 0.3));
    }
    case 2: {  // random triangle or quadrilateral
      QPolygonF poly;
      const int corners = 3 + int(unit(rng) * 2);
      const QPointF center(unit(rng) * w, unit(rng) * h);
      const double radius = 5 + unit(rng) * w * 0.4;
      for (int i = 0; i < corners; ++i) {
        const double angle = (i + unit(rng) * 0.7) * 6.2831853 / corners;
        poly << center + QPointF(std::cos(angle), std::sin(angle)) * radius;
      }
      return poly;
    }
    default:  // thin strip
      return QPolygonF(QRectF(unit(rng) * w * 0.9, -5, 2 + unit(rng) * 6, h + 10));
  }
}
}  // namespace

BOOST_AUTO_TEST_SUITE(FillCoverageTestSuite)

BOOST_AUTO_TEST_CASE(erode_whole_image_matches_reference) {
  std::mt19937 rng(20261212);
  const QSize sizes[] = {QSize(1, 1), QSize(5, 3), QSize(37, 29), QSize(64, 64), QSize(101, 17)};
  for (const QSize& size : sizes) {
    for (const int radius : {0, 1, 2, 5, 11}) {
      for (const double density : {0.5, 0.9, 0.99, 1.0}) {
        const QImage mask = randomMask(size, QRect(QPoint(0, 0), size), density, rng);
        QImage expected = mask;
        referenceErode(expected, radius);
        QImage actual = mask;
        output::fill_coverage::erode(actual, radius);
        BOOST_CHECK(actual == expected);
      }
    }
  }
}

BOOST_AUTO_TEST_CASE(erode_area_with_margin_matches_whole_image) {
  std::mt19937 rng(7);
  const QSize size(90, 70);
  for (int trial = 0; trial < 40; ++trial) {
    const int radius = 1 + trial % 6;
    // Set pixels lie more than radius away from the area edge, as the caller guarantees.
    const QRect area(10, 8, 60, 45);
    const QRect inside = area.adjusted(radius + 1, radius + 1, -radius - 1, -radius - 1);
    const QImage mask = randomMask(size, inside, 0.97, rng);
    QImage expected = mask;
    referenceErode(expected, radius);
    QImage actual = mask;
    output::fill_coverage::erodeArea(actual, area, radius);
    BOOST_CHECK(actual == expected);
  }
}

BOOST_AUTO_TEST_CASE(hidden_zones_match_reference_on_random_zones) {
  std::mt19937 rng(424242);
  std::uniform_int_distribution<int> zoneCount(2, 7);
  std::uniform_real_distribution<double> unit(0.0, 1.0);
  const QSize pages[] = {QSize(160, 200), QSize(231, 149)};
  int hiddenTotal = 0;
  int shownTotal = 0;
  for (int trial = 0; trial < 120; ++trial) {
    const QSize page = pages[trial % 2];
    std::vector<QPolygonF> polys;
    std::vector<double> feathers;
    const int count = zoneCount(rng);
    for (int i = 0; i < count; ++i) {
      polys.push_back(randomZone(page, rng));
      feathers.push_back(unit(rng) < 0.5 ? 0.0 : unit(rng) * 14.0);
    }
    const std::vector<bool> expected = referenceHidden(polys, feathers, page);
    const std::vector<bool> actual = output::fillZonesHiddenByLater(polys, feathers, page);
    BOOST_CHECK(actual == expected);
    for (const bool isHidden : expected) {
      (isHidden ? hiddenTotal : shownTotal) += 1;
    }
  }
  // The random zones must exercise both outcomes, or the comparison proves little.
  BOOST_CHECK_GT(hiddenTotal, 20);
  BOOST_CHECK_GT(shownTotal, 20);
}

BOOST_AUTO_TEST_CASE(hidden_zones_stacked_frames_and_edges) {
  const QSize page(300, 400);
  const auto frame = [](double inset) { return QPolygonF(QRectF(inset, inset, 300 - 2 * inset, 400 - 2 * inset)); };
  // Full-page frames reach the page edge, where outside pixels count as set.
  for (const double feather : {0.0, 6.0, 24.0}) {
    const std::vector<QPolygonF> stack = {frame(0), frame(20), frame(40)};
    const std::vector<double> feathers(stack.size(), feather);
    BOOST_CHECK(output::fillZonesHiddenByLater(stack, feathers, page) == referenceHidden(stack, feathers, page));
    const std::vector<QPolygonF> reversed = {frame(40), frame(-10), frame(0)};
    BOOST_CHECK(output::fillZonesHiddenByLater(reversed, feathers, page) == referenceHidden(reversed, feathers, page));
  }
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace tests
}  // namespace imageproc
