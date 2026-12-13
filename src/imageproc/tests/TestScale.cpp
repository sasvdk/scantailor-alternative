// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include <GrayImage.h>
#include <Scale.h>

#include <QImage>
#include <QSize>
#include <algorithm>
#include <boost/test/unit_test.hpp>
#include <cmath>
#include <cstdint>
#include <cstdlib>

#include "Utils.h"

namespace imageproc {
namespace tests {
using namespace utils;

BOOST_AUTO_TEST_SUITE(ScaleTestSuite)

BOOST_AUTO_TEST_CASE(test_null_image) {
  const GrayImage nullImg;
  BOOST_CHECK(scaleToGray(nullImg, QSize(1, 1)).isNull());
}

// The largest difference between scaleToGray() and the exact area average: every destination
// pixel is the mean of the source area it covers, with partly covered pixels weighted by the
// covered part. QImage::scaled() was the reference here until Qt 6 changed its smooth scaling
// (it differs from an area average by up to 81 levels on noise), so the reference is computed.
static int maxDifferenceFromAreaAverage(const GrayImage& img, const QSize& newSize) {
  const GrayImage scaled(scaleToGray(img, newSize));
  BOOST_REQUIRE(scaled.size() == newSize);
  const double xStep = double(img.width()) / newSize.width();
  const double yStep = double(img.height()) / newSize.height();
  int maxDifference = 0;
  for (int y = 0; y < newSize.height(); ++y) {
    for (int x = 0; x < newSize.width(); ++x) {
      const double left = x * xStep, right = (x + 1) * xStep, top = y * yStep, bottom = (y + 1) * yStep;
      double sum = 0;
      double area = 0;
      for (int v = int(top); v < img.height() && v < bottom; ++v) {
        for (int u = int(left); u < img.width() && u < right; ++u) {
          const double weight = (std::min<double>(u + 1, right) - std::max<double>(u, left))
                                * (std::min<double>(v + 1, bottom) - std::max<double>(v, top));
          sum += weight * img.data()[v * img.stride() + u];
          area += weight;
        }
      }
      const int exact = int(sum / area + 0.5);
      const int actual = scaled.data()[y * scaled.stride() + x];
      maxDifference = std::max(maxDifference, std::abs(actual - exact));
    }
  }
  return maxDifference;
}

BOOST_AUTO_TEST_CASE(test_noise_image_downscaled) {
  // Noise is the hardest input: neighboring pixels are unrelated, so any error in the
  // weights shows. The values come from a fixed sequence, the same on every platform.
  GrayImage img(QSize(100, 100));
  uint8_t* line = img.data();
  uint32_t state = 12345;
  for (int y = 0; y < img.height(); ++y) {
    for (int x = 0; x < img.width(); ++x) {
      state = state * 1664525u + 1013904223u;
      line[x] = static_cast<uint8_t>(state >> 24);
    }
    line += img.stride();
  }

  // Whole-number ratios are exact.
  BOOST_CHECK_EQUAL(maxDifferenceFromAreaAverage(img, QSize(50, 50)), 0);
  BOOST_CHECK_EQUAL(maxDifferenceFromAreaAverage(img, QSize(25, 20)), 0);
  // Simple fractions stay within rounding.
  BOOST_CHECK_LE(maxDifferenceFromAreaAverage(img, QSize(80, 80)), 1);
  BOOST_CHECK_LE(maxDifferenceFromAreaAverage(img, QSize(64, 100)), 1);
  // Other ratios use weights in steps of 1/32 of a pixel, which costs a few levels on noise.
  BOOST_CHECK_LE(maxDifferenceFromAreaAverage(img, QSize(33, 77)), 5);
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace tests
}  // namespace imageproc