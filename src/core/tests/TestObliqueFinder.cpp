// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPL v3 license that can be found in the LICENSE file.

#include <BinaryImage.h>
#include <Constants.h>
#include <SkewFinder.h>
#include <filters/deskew/ObliqueFinder.h>

#include <QRect>
#include <boost/test/unit_test.hpp>
#include <cmath>
#include <utility>

namespace Tests {
using namespace deskew;
using namespace imageproc;

BOOST_AUTO_TEST_SUITE(ObliqueFinderTestSuite)

BOOST_AUTO_TEST_CASE(build_sausage_mask_null_returns_null) {
  const BinaryImage empty;
  const BinaryImage result = buildSausageMask(empty);
  BOOST_CHECK(result.isNull());
}

BOOST_AUTO_TEST_CASE(build_sausage_mask_preserves_size) {
  BinaryImage img(50, 30, WHITE);
  img.fill(QRect(10, 5, 20, 10), BLACK);
  const BinaryImage result = buildSausageMask(img);
  BOOST_REQUIRE(!result.isNull());
  BOOST_CHECK_EQUAL(result.width(), 50);
  BOOST_CHECK_EQUAL(result.height(), 30);
}

BOOST_AUTO_TEST_CASE(find_oblique_null_mask_returns_nullopt) {
  const BinaryImage empty;
  SkewFinder finder;
  const auto result = findObliqueDegrees(empty, finder, 5.0);
  BOOST_CHECK(!result.has_value());
}

namespace {
// Two justified text columns of word-like blocks on 12 px lines, leaned so that a
// point dy below the middle moves k * dy to the left.
BinaryImage leanedColumns(double k) {
  const int w = 1200, h = 1600;
  BinaryImage img(w, h, WHITE);
  unsigned seed = 12345;
  auto next = [&seed] {
    seed = seed * 1103515245u + 12345u;
    return (seed >> 16) & 0x7fff;
  };
  for (int y = 100; y + 12 < h - 100; y += 20) {
    for (const auto& column : {std::pair<int, int>{100, 560}, std::pair<int, int>{640, 1100}}) {
      int x = column.first;
      while (x < column.second) {
        const int word = std::min(20 + static_cast<int>(next() % 60), column.second - x);
        for (int row = y; row < y + 12; ++row) {
          const int shift = static_cast<int>(std::lround(-k * (row - h / 2)));
          img.fill(QRect(x + shift, row, word, 1), BLACK);
        }
        x += word + 8;
      }
    }
  }
  return img;
}
}  // namespace

BOOST_AUTO_TEST_CASE(column_edges_upright_page_needs_no_oblique) {
  const auto found = findObliqueFromColumnEdges(leanedColumns(0.0), 5.0);
  BOOST_REQUIRE(found.has_value());
  BOOST_CHECK_SMALL(*found, 0.05);
}

BOOST_AUTO_TEST_CASE(column_edges_follow_the_lean) {
  for (double leanDeg : {-2.0, -0.5, 0.3, 1.0, 2.0}) {
    const double k = std::tan(leanDeg * constants::DEG2RAD);
    const auto found = findObliqueFromColumnEdges(leanedColumns(k), 5.0);
    BOOST_REQUIRE(found.has_value());
    // The oblique setting (minus the result) must shear by tan(oblique / 2) = -k.
    const double expected = -2.0 * std::atan(-k) * constants::RAD2DEG;
    // 0.1 degrees of oblique is about one pixel of lean over the height of this page.
    BOOST_CHECK_SMALL(*found - expected, 0.1);
  }
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace Tests
