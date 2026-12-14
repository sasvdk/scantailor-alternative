// SPDX-License-Identifier: GPL-3.0-or-later
// The content box and the page box: print outside the page box (a strip of the facing
// page) must not enter the content box, whatever the place of the page box in the image,
// the resolution per axis or the rotation of the image.

#include <Dpi.h>
#include <FilterData.h>
#include <ImageTransformation.h>
#include <NullTaskStatus.h>
#include <OrthogonalRotation.h>
#include <filters/select_content/ContentBoxFinder.h>

#include <QImage>
#include <QPainter>
#include <QRectF>
#include <QTransform>
#include <boost/test/unit_test.hpp>
#include <cmath>

namespace Tests {
using namespace select_content;

namespace {
const double kInchesPerMeter = 1.0 / 0.0254;
// Half a line of the drawn text, in pixels of the page at 300 dpi.
const double kEdgeTolerance = 40.0;

QImage whiteScan(const QSize& size, int horizontalDpi, int verticalDpi) {
  QImage image(size, QImage::Format_RGB32);
  image.fill(Qt::white);
  image.setDotsPerMeterX(qRound(horizontalDpi * kInchesPerMeter));
  image.setDotsPerMeterY(qRound(verticalDpi * kInchesPerMeter));
  return image;
}

/**
 * Rows of black bars, which the finder takes for lines of words. \p area is in the
 * coordinates of the page as the stages see it; \p toImage maps those to the scan.
 */
void drawLinesOfWords(QImage& image, const QRect& area, const QTransform& toImage = QTransform()) {
  const int wordWidth = 60;
  const int wordHeight = 24;
  QPainter painter(&image);
  for (int y = area.top(); y + wordHeight <= area.bottom(); y += 2 * wordHeight) {
    for (int x = area.left(); x + wordWidth <= area.right(); x += wordWidth + 20) {
      painter.fillRect(toImage.mapRect(QRectF(x, y, wordWidth, wordHeight)), Qt::black);
    }
  }
}

void requireBoxAroundText(const QRectF& contentBox, const QRect& text) {
  BOOST_TEST_MESSAGE("content box " << contentBox.left() << "," << contentBox.top() << " - " << contentBox.right()
                                    << "," << contentBox.bottom());
  BOOST_REQUIRE(!contentBox.isEmpty());
  BOOST_CHECK_LE(std::abs(contentBox.left() - text.left()), kEdgeTolerance);
  BOOST_CHECK_LE(std::abs(contentBox.top() - text.top()), kEdgeTolerance);
  BOOST_CHECK_LE(std::abs(contentBox.right() - text.right()), kEdgeTolerance);
  BOOST_CHECK_LE(std::abs(contentBox.bottom() - text.bottom()), kEdgeTolerance);
}
}  // namespace

BOOST_AUTO_TEST_SUITE(ContentBoxFinderTestSuite)

BOOST_AUTO_TEST_CASE(print_right_of_an_offset_page_box_stays_out) {
  QImage image = whiteScan(QSize(2400, 2400), 300, 300);
  const QRect pageBox(600, 400, 1000, 1400);
  const QRect text(700, 600, 800, 900);
  // A strip of the facing page, right of the page box and level with the text.
  const QRect facingPage(1700, 700, 400, 600);
  drawLinesOfWords(image, text);
  drawLinesOfWords(image, facingPage);

  const FilterData data(image);
  requireBoxAroundText(ContentBoxFinder::findContentBox(NullTaskStatus(), data, QRectF(pageBox)), text);
}

BOOST_AUTO_TEST_CASE(print_below_the_page_box_stays_out_at_300_by_600_dpi) {
  // The stages see this scan at 300 x 300 dpi, half its height: the page box is in those units.
  QImage image = whiteScan(QSize(2400, 4800), 300, 600);
  const QRect pageBox(600, 400, 1000, 1400);
  const QRect text(700, 600, 800, 900);
  const QRect below(700, 1900, 800, 250);
  QTransform toImage;
  toImage.scale(1.0, 2.0);
  drawLinesOfWords(image, text, toImage);
  drawLinesOfWords(image, below, toImage);

  const FilterData data(image);
  BOOST_REQUIRE(data.xform().resultingRect().toRect().size() == QSize(2400, 2400));
  requireBoxAroundText(ContentBoxFinder::findContentBox(NullTaskStatus(), data, QRectF(pageBox)), text);
}

BOOST_AUTO_TEST_CASE(print_beside_the_page_box_stays_out_on_a_rotated_scan) {
  QImage image = whiteScan(QSize(3000, 2400), 300, 300);
  OrthogonalRotation quarterTurn;
  quarterTurn.nextClockwiseDirection();
  ImageTransformation xform(QRectF(image.rect()), Dpi(300, 300));
  xform.setPreRotation(quarterTurn);
  // Page box and text are in the coordinates of the turned page, which is 2400 x 3000.
  const QRect pageBox(600, 700, 1000, 1400);
  const QRect text(700, 900, 800, 900);
  const QRect leftOfBox(50, 1000, 400, 600);
  const QRect rightOfBox(1700, 1000, 400, 600);
  const QTransform toImage(xform.transform().inverted());
  drawLinesOfWords(image, text, toImage);
  drawLinesOfWords(image, leftOfBox, toImage);
  drawLinesOfWords(image, rightOfBox, toImage);

  const FilterData data(FilterData(image), xform);
  requireBoxAroundText(ContentBoxFinder::findContentBox(NullTaskStatus(), data, QRectF(pageBox)), text);
}

BOOST_AUTO_TEST_CASE(text_up_to_the_edge_of_the_page_box_is_kept) {
  QImage image = whiteScan(QSize(2400, 2400), 300, 300);
  const QRect pageBox(600, 400, 1000, 1400);
  // The last word of each line ends one pixel before the right edge of the page box.
  const QRect text(738, 600, 861, 900);
  drawLinesOfWords(image, text);

  const FilterData data(image);
  requireBoxAroundText(ContentBoxFinder::findContentBox(NullTaskStatus(), data, QRectF(pageBox)), text);
}

BOOST_AUTO_TEST_CASE(a_page_box_that_is_the_whole_page_changes_nothing) {
  // Page detection off: the page box is the whole page, and every pixel of it is looked at.
  QImage image = whiteScan(QSize(2400, 2400), 300, 300);
  const QRect text(300, 300, 1741, 1657);
  drawLinesOfWords(image, text);

  const FilterData data(image);
  const QRectF contentBox(ContentBoxFinder::findContentBox(NullTaskStatus(), data, data.xform().resultingRect()));
  requireBoxAroundText(contentBox, text);
  // The box found before the page box was mapped differently, to the pixel.
  BOOST_CHECK_EQUAL(contentBox.left(), 298.0);
  BOOST_CHECK_EQUAL(contentBox.top(), 298.0);
  BOOST_CHECK_EQUAL(contentBox.right(), 2042.0);
  BOOST_CHECK_EQUAL(contentBox.bottom(), 1958.0);
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace Tests
