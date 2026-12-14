// SPDX-License-Identifier: GPL-3.0-or-later
// Clipping a polygon to the image: a page box that lies along the border of the scan must
// keep its area. With dewarping, a sliver here filled the whole page as margin.

#include <PolygonUtils.h>

#include <QPolygonF>
#include <QRectF>
#include <boost/test/unit_test.hpp>
#include <cmath>
#include <random>

namespace imageproc {
namespace tests {
namespace {
double areaOf(const QPolygonF& poly) {
  double twiceArea = 0.0;
  for (int i = 0; i < poly.size(); ++i) {
    const QPointF& from = poly[i];
    const QPointF& to = poly[(i + 1) % poly.size()];
    twiceArea += from.x() * to.y() - to.x() * from.y();
  }
  return std::fabs(twiceArea) / 2.0;
}

/** The right half of a two-page scan, as a polygon in the scan's own coordinates. */
QPolygonF rightHalfOf(const QRectF& image) {
  QPolygonF half;
  half << QPointF(image.center().x(), image.top()) << image.topRight() << image.bottomRight()
       << QPointF(image.center().x(), image.bottom());
  return half;
}

/** Moves every corner by a tiny amount, as mapping to another coordinate system and back does. */
QPolygonF nudged(const QPolygonF& poly, std::mt19937& generator, double largestShift) {
  std::uniform_real_distribution<double> shift(-largestShift, largestShift);
  QPolygonF result;
  for (const QPointF& corner : poly) {
    result << QPointF(corner.x() + shift(generator), corner.y() + shift(generator));
  }
  return result;
}
}  // namespace

BOOST_AUTO_TEST_SUITE(PolygonUtilsTestSuite)

BOOST_AUTO_TEST_CASE(clip_keeps_a_polygon_inside_the_rect) {
  const QRectF image(0, 0, 2358, 3685);
  const QPolygonF inside(QRectF(100.25, 200.5, 300.75, 400.125));
  BOOST_CHECK_CLOSE(areaOf(PolygonUtils::clipToRect(inside, image)), 300.75 * 400.125, 1e-6);
}

BOOST_AUTO_TEST_CASE(clip_cuts_off_what_lies_outside) {
  const QRectF image(0, 0, 2358, 3685);
  const QPolygonF overhanging(QRectF(2000, 3000, 1000, 1000));
  BOOST_CHECK_CLOSE(areaOf(PolygonUtils::clipToRect(overhanging, image)), 358.0 * 685.0, 1e-6);

  const QPolygonF outside(QRectF(3000, 4000, 100, 100));
  BOOST_CHECK_SMALL(areaOf(PolygonUtils::clipToRect(outside, image)), 1e-9);
}

BOOST_AUTO_TEST_CASE(clip_keeps_a_page_box_along_the_image_border) {
  const QRectF image(0, 0, 2358, 3685);
  const QPolygonF half(rightHalfOf(image));
  const double halfArea = areaOf(half);
  BOOST_CHECK_GE(areaOf(PolygonUtils::clipToRect(half, image)), 0.99 * halfArea);

  std::mt19937 generator(197);
  for (const double largestShift : {1e-6, 1e-5, 5e-5, 1e-4, 2e-4}) {
    for (int attempt = 0; attempt < 200; ++attempt) {
      const QPolygonF pageBox(nudged(half, generator, largestShift));
      const double clippedArea = areaOf(PolygonUtils::clipToRect(pageBox, image));
      if (clippedArea < 0.99 * halfArea) {
        BOOST_ERROR("corners moved by up to " << largestShift << " px, attempt " << attempt << ": only "
                                              << (100.0 * clippedArea / halfArea) << "% of the page is left");
        break;
      }
    }
  }
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace tests
}  // namespace imageproc
