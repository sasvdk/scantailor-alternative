// SPDX-License-Identifier: GPL-3.0-or-later
#include <BinaryImage.h>
#include <SEDM.h>
#include <StripDistance.h>

#include <QRect>
#include <boost/test/unit_test.hpp>
#include <random>
#include <vector>

namespace imageproc {
namespace tests {
BOOST_AUTO_TEST_SUITE(StripDistanceTestSuite)

namespace {
// Black pixels at the given density, only inside bounds.
BinaryImage makeContent(const int width, const int height, const QRect& bounds, const int percent, std::mt19937& rng) {
  BinaryImage image(width, height, WHITE);
  uint32_t* line = image.data();
  for (int y = 0; y < height; ++y, line += image.wordsPerLine()) {
    for (int x = 0; x < width; ++x) {
      if (bounds.contains(x, y) && int(rng() % 100) < percent) {
        line[x >> 5] |= uint32_t(1) << 31 >> (x & 31);
      }
    }
  }
  return image;
}

// Number of cells that differ from the full map; the first one is reported.
int countDifferences(const BinaryImage& image, const QRect& bounds, const QRect& strip) {
  const SEDM full(image, SEDM::DIST_TO_BLACK, SEDM::DIST_TO_NO_BORDERS);
  const StripDistance partial(image, bounds, strip);
  const QRect expectedRect = strip.intersected(image.rect());
  BOOST_REQUIRE(partial.rect() == expectedRect);
  int differences = 0;
  for (int y = expectedRect.top(); y <= expectedRect.bottom(); ++y) {
    for (int x = expectedRect.left(); x <= expectedRect.right(); ++x) {
      const uint32_t want = full.data()[size_t(y) * full.stride() + x];
      if (partial.at(x, y) != want) {
        if (differences == 0) {
          BOOST_TEST_MESSAGE("first difference at " << x << "," << y << ": " << partial.at(x, y) << " instead of "
                                                    << want << ", image " << image.width() << "x" << image.height()
                                                    << ", strip " << strip.x() << "," << strip.y() << " "
                                                    << strip.width() << "x" << strip.height());
        }
        ++differences;
      }
    }
  }
  return differences;
}

// A strip next to the bounds on the given side (0 top, 1 bottom, 2 left, 3 right), with a gap of
// 0 or more pixels, spanning either the bounds' other dimension or the whole image.
QRect stripBeside(const QRect& image,
                  const QRect& bounds,
                  const int side,
                  const int gap,
                  const int thickness,
                  const bool wholeImage) {
  QRect strip;
  switch (side) {
    case 0:
      strip = QRect(wholeImage ? 0 : bounds.left(), bounds.top() - gap - thickness,
                    wholeImage ? image.width() : bounds.width(), thickness);
      break;
    case 1:
      strip = QRect(wholeImage ? 0 : bounds.left(), bounds.bottom() + 1 + gap,
                    wholeImage ? image.width() : bounds.width(), thickness);
      break;
    case 2:
      strip = QRect(bounds.left() - gap - thickness, wholeImage ? 0 : bounds.top(), thickness,
                    wholeImage ? image.height() : bounds.height());
      break;
    default:
      strip = QRect(bounds.right() + 1 + gap, wholeImage ? 0 : bounds.top(), thickness,
                    wholeImage ? image.height() : bounds.height());
      break;
  }
  return strip;
}
}  // namespace

BOOST_AUTO_TEST_CASE(strips_beside_the_content_match_the_full_map) {
  std::mt19937 rng(20261218);
  const int sizes[] = {31, 32, 33, 65, 97};
  const int densities[] = {1, 5, 30, 90};
  int checked = 0;
  for (const int width : sizes) {
    for (const int height : sizes) {
      for (const int percent : densities) {
        for (int trial = 0; trial < 12; ++trial) {
          const QRect imageRect(0, 0, width, height);
          // Leave room on every side for a strip.
          const int left = 1 + int(rng() % (width / 2));
          const int top = 1 + int(rng() % (height / 2));
          const int right = left + int(rng() % (width - left - 1));
          const int bottom = top + int(rng() % (height - top - 1));
          const QRect bounds(QPoint(left, top), QPoint(right, bottom));
          const BinaryImage image = makeContent(width, height, bounds, percent, rng);
          for (int side = 0; side < 4; ++side) {
            const int room = side == 0 ? top : side == 1 ? height - 1 - bottom : side == 2 ? left : width - 1 - right;
            if (room <= 0) {
              continue;
            }
            const int gap = int(rng() % std::min(room, 3));
            const int thickness = 1 + int(rng() % std::max(1, room - gap));
            for (const bool wholeImage : {false, true}) {
              const QRect strip
                  = stripBeside(imageRect, bounds, side, gap, std::min(thickness, room - gap), wholeImage);
              BOOST_REQUIRE(strip.isValid());
              BOOST_CHECK_EQUAL(countDifferences(image, bounds, strip), 0);
              ++checked;
            }
          }
        }
      }
    }
  }
  BOOST_TEST_MESSAGE(checked << " strips compared");
}

BOOST_AUTO_TEST_CASE(strip_touching_the_content_and_one_pixel_strips) {
  std::mt19937 rng(7);
  for (const int width : {31, 32, 33, 65}) {
    const int height = 40;
    const QRect bounds(5, 6, width - 10, height - 12);
    const BinaryImage image = makeContent(width, height, bounds, 40, rng);
    for (int side = 0; side < 4; ++side) {
      BOOST_CHECK_EQUAL(
          countDifferences(image, bounds, stripBeside(QRect(0, 0, width, height), bounds, side, 0, 1, false)), 0);
      BOOST_CHECK_EQUAL(
          countDifferences(image, bounds, stripBeside(QRect(0, 0, width, height), bounds, side, 0, 1, true)), 0);
      BOOST_CHECK_EQUAL(
          countDifferences(image, bounds, stripBeside(QRect(0, 0, width, height), bounds, side, 0, 5, true)), 0);
    }
  }
}

BOOST_AUTO_TEST_CASE(strip_reaching_the_image_edge) {
  std::mt19937 rng(11);
  const int width = 65;
  const int height = 50;
  const QRect bounds(20, 20, 30, 20);
  const BinaryImage image = makeContent(width, height, bounds, 25, rng);
  BOOST_CHECK_EQUAL(countDifferences(image, bounds, QRect(0, 0, width, 20)), 0);
  BOOST_CHECK_EQUAL(countDifferences(image, bounds, QRect(0, 40, width, 10)), 0);
  BOOST_CHECK_EQUAL(countDifferences(image, bounds, QRect(0, 0, 20, height)), 0);
  BOOST_CHECK_EQUAL(countDifferences(image, bounds, QRect(50, 0, 15, height)), 0);
}

BOOST_AUTO_TEST_CASE(empty_content_is_all_infinite) {
  const BinaryImage image(40, 30, WHITE);
  const QRect bounds(5, 5, 20, 10);
  BOOST_CHECK_EQUAL(countDifferences(image, bounds, QRect(0, 0, 40, 5)), 0);
  BOOST_CHECK_EQUAL(countDifferences(image, bounds, QRect(30, 0, 10, 30)), 0);
  BOOST_CHECK_EQUAL(countDifferences(image, QRect(), QRect(0, 0, 40, 5)), 0);
  const StripDistance strip(image, bounds, QRect(0, 0, 40, 5));
  BOOST_CHECK_EQUAL(strip.at(3, 3), SEDM::INF_DIST);
}

BOOST_AUTO_TEST_CASE(strip_overlapping_the_bounds_uses_the_full_map) {
  std::mt19937 rng(3);
  const QRect bounds(8, 8, 30, 30);
  const BinaryImage image = makeContent(64, 64, bounds, 20, rng);
  BOOST_CHECK_EQUAL(countDifferences(image, bounds, QRect(0, 0, 64, 20)), 0);
  BOOST_CHECK_EQUAL(countDifferences(image, bounds, QRect(20, 20, 40, 40)), 0);
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace tests
}  // namespace imageproc
