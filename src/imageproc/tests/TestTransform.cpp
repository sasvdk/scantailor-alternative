// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include <Grayscale.h>
#include <Transform.h>

#include <QImage>
#include <QSize>
#include <boost/test/unit_test.hpp>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <random>

#include "Utils.h"

namespace imageproc {
namespace tests {
using namespace utils;

BOOST_AUTO_TEST_SUITE(TransformTestSuite)

BOOST_AUTO_TEST_CASE(test_null_image) {
  const QImage nullImg;
  const QTransform nullXform;
  const QRect unitRect(0, 0, 1, 1);
  const QColor bgcolor(0xff, 0xff, 0xff);
  const OutsidePixels outsidePixels(OutsidePixels::assumeColor(bgcolor));
  BOOST_CHECK(transformToGray(nullImg, nullXform, unitRect, outsidePixels).isNull());
}

BOOST_AUTO_TEST_CASE(test_random_image) {
  GrayImage img(QSize(100, 100));
  uint8_t* line = img.data();
  for (int y = 0; y < img.height(); ++y) {
    for (int x = 0; x < img.width(); ++x) {
      line[x] = static_cast<uint8_t>(rand() % 256);
    }
    line += img.stride();
  }

  const QColor bgcolor(0xff, 0xff, 0xff);
  const OutsidePixels outsidePixels(OutsidePixels::assumeColor(bgcolor));

  const QTransform nullXform;
  BOOST_CHECK(transformToGray(img, nullXform, img.rect(), outsidePixels) == img);
}

// Large destinations are computed in row bands on several threads. The transforms below use
// powers of two only, so a one-row destination rectangle computes the same arithmetic exactly
// and gives the reference for every row.
BOOST_AUTO_TEST_CASE(test_row_bands_match_single_rows) {
  std::mt19937 rng(77);
  QImage src(700, 460, QImage::Format_RGB32);
  for (int y = 0; y < src.height(); ++y) {
    for (int x = 0; x < src.width(); ++x) {
      src.setPixel(x, y, qRgb(int(rng() & 255), int(rng() & 255), int(rng() & 255)));
    }
  }
  const OutsidePixels outsidePixels(OutsidePixels::assumeColor(QColor(200, 100, 50)));

  QTransform magnify;
  magnify.translate(3.25, 1.5);
  magnify.scale(2.0, 2.0);
  QTransform shrink;
  shrink.translate(-8.0, -4.0);
  shrink.scale(0.5, 0.5);
  const QTransform transforms[] = {magnify, shrink};
  // Both rectangles hold over a million pixels and reach past the source image.
  const QRect rects[] = {QRect(-16, -8, 1460, 960), QRect(-20, -10, 1100, 1010)};

  for (int i = 0; i < 2; ++i) {
    const QTransform& xform = transforms[i];
    const QRect& rect = rects[i];
    const QImage whole = transform(src, xform, rect, outsidePixels);
    const GrayImage wholeGray = transformToGray(src, xform, rect, outsidePixels);
    BOOST_REQUIRE(whole.size() == rect.size());
    for (int y = 0; y < rect.height(); y += 7) {
      const QRect rowRect(rect.x(), rect.y() + y, rect.width(), 1);
      const QImage row = transform(src, xform, rowRect, outsidePixels);
      const GrayImage rowGray = transformToGray(src, xform, rowRect, outsidePixels);
      BOOST_CHECK(std::memcmp(whole.constScanLine(y), row.constScanLine(0), size_t(rect.width()) * 4) == 0);
      BOOST_CHECK(std::memcmp(wholeGray.data() + y * wholeGray.stride(), rowGray.data(), size_t(rect.width())) == 0);
    }
  }
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace tests
}  // namespace imageproc