// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include <BWColor.h>
#include <BinaryImage.h>
#include <SEDM.h>

#include <QImage>
#include <boost/test/unit_test.hpp>
#include <cmath>
#include <iostream>
#include <utility>
#include <vector>

#include "Utils.h"

namespace imageproc {
namespace tests {
using namespace utils;

BOOST_AUTO_TEST_SUITE(SEDMTestSuite)

bool verifySEDM(const SEDM& sedm, const uint32_t* control) {
  const uint32_t* line = sedm.data();
  for (int y = 0; y < sedm.size().height(); ++y) {
    for (int x = 0; x < sedm.size().width(); ++x) {
      if (line[x] != *control) {
        return false;
      }
      ++control;
    }
    line += sedm.stride();
  }
  return true;
}

void dumpMatrix(const uint32_t* data, QSize size) {
  const int width = size.width();
  const int height = size.height();
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x, ++data) {
      std::cout << *data << ' ';
    }
    std::cout << std::endl;
  }
}

BOOST_AUTO_TEST_CASE(test1) {
  static const int inp[] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0,
                            0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0,
                            0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

  static const uint32_t out[] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0,
                                 0, 0, 1, 4, 4, 4, 1, 0, 0, 0, 0, 1, 4, 9, 4, 1, 0, 0, 0, 0, 1, 4, 4, 4, 1, 0, 0,
                                 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

  const BinaryImage img(makeBinaryImage(inp, 9, 9));
  const SEDM sedm(img, SEDM::DIST_TO_WHITE, SEDM::DIST_TO_NO_BORDERS);
  BOOST_CHECK(verifySEDM(sedm, out));
}

bool sameMap(const SEDM& lhs, const SEDM& rhs) {
  if (lhs.size() != rhs.size() || lhs.stride() != rhs.stride()) {
    return false;
  }
  for (int y = 0; y < lhs.size().height(); ++y) {
    for (int x = 0; x < lhs.size().width(); ++x) {
      if (lhs.data()[y * lhs.stride() + x] != rhs.data()[y * rhs.stride() + x]) {
        return false;
      }
    }
  }
  return true;
}

SEDM buildSampleMap() {
  static const int inp[] = {0, 1, 1, 0, 0, 0, 1, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 1, 0, 1, 0, 1, 1, 0, 0};
  return SEDM(makeBinaryImage(inp, 5, 5), SEDM::DIST_TO_WHITE, SEDM::DIST_TO_ALL_BORDERS);
}

// A moved map must own the same buffer (no copy) and keep its plain-data pointer valid; the source
// must be a usable null map, because Select Content assigns a fresh map over a cached one.
BOOST_AUTO_TEST_CASE(moveConstructionTakesTheBuffer) {
  SEDM source = buildSampleMap();
  const SEDM reference(source);
  const uint32_t* buffer = source.data();

  SEDM moved(std::move(source));
  BOOST_CHECK(moved.data() == buffer);
  BOOST_CHECK(sameMap(moved, reference));
  BOOST_CHECK(source.data() == nullptr);
  BOOST_CHECK(source.size().isEmpty());
  BOOST_CHECK_EQUAL(source.stride(), 0);

  source = buildSampleMap();
  BOOST_CHECK(sameMap(source, reference));
}

BOOST_AUTO_TEST_CASE(moveAssignmentTakesTheBuffer) {
  SEDM source = buildSampleMap();
  const SEDM reference(source);
  const uint32_t* buffer = source.data();

  SEDM target(makeBinaryImage(std::vector<int>(9, 1).data(), 3, 3), SEDM::DIST_TO_WHITE, SEDM::DIST_TO_NO_BORDERS);
  target = std::move(source);
  BOOST_CHECK(target.data() == buffer);
  BOOST_CHECK(sameMap(target, reference));
  BOOST_CHECK(source.data() == nullptr);
  BOOST_CHECK(source.size().isEmpty());

  SEDM& alias = target;
  target = std::move(alias);
  BOOST_CHECK(sameMap(target, reference));
  BOOST_CHECK(target.data() == buffer);
}

BOOST_AUTO_TEST_CASE(movingANullMapGivesANullMap) {
  SEDM null;
  SEDM moved(std::move(null));
  BOOST_CHECK(moved.data() == nullptr);
  BOOST_CHECK(moved.size().isEmpty());
  SEDM assigned = buildSampleMap();
  assigned = std::move(moved);
  BOOST_CHECK(assigned.data() == nullptr);
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace tests
}  // namespace imageproc