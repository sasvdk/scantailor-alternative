// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include <Grayscale.h>

#include <QImage>
#include <algorithm>
#include <boost/test/unit_test.hpp>
#include <cstdlib>
#include <random>

#include "Utils.h"

namespace imageproc {
namespace tests {
using namespace utils;

BOOST_AUTO_TEST_SUITE(GrayscaleTestSuite)

BOOST_AUTO_TEST_CASE(test_null_image) {
  BOOST_CHECK(toGrayscale(QImage()).isNull());
}

BOOST_AUTO_TEST_CASE(test_mono_to_grayscale) {
  const int w = 50;
  const int h = 64;

  QImage mono(w, h, QImage::Format_Mono);
  QImage gray(w, h, QImage::Format_Indexed8);
  gray.setColorTable(createGrayscalePalette());

  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const int rnd = rand() & 1;
      mono.setPixel(x, y, rnd ? 0 : 1);
      gray.setPixel(x, y, rnd ? 0 : 255);
    }
  }

  const QImage monoLsb(mono.convertToFormat(QImage::Format_MonoLSB));

  BOOST_REQUIRE(toGrayscale(mono) == gray);
  BOOST_CHECK(toGrayscale(monoLsb) == gray);
}

BOOST_AUTO_TEST_CASE(test_argb32_to_grayscale) {
  const int w = 50;
  const int h = 64;
  QImage argb32(w, h, QImage::Format_ARGB32);
  QImage gray(w, h, QImage::Format_Indexed8);
  gray.setColorTable(createGrayscalePalette());

  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const int rnd = rand() & 1;
      argb32.setPixel(x, y, rnd ? 0x80303030 : 0x80606060);
      gray.setPixel(x, y, rnd ? 0x30 : 0x60);
    }
  }

  BOOST_CHECK(toGrayscale(argb32) == gray);
}

namespace {
// Random bytes in every pixel of the image, including padding-free rows of any format.
QImage randomImage(const QSize& size, const QImage::Format format, std::mt19937& rng) {
  QImage image(size, format);
  std::uniform_int_distribution<int> byte(0, 255);
  for (int y = 0; y < image.height(); ++y) {
    uchar* line = image.scanLine(y);
    for (int i = 0; i < image.bytesPerLine(); ++i) {
      line[i] = static_cast<uchar>(byte(rng));
    }
  }
  return image;
}

// What toGrayscale() did before the row-wise fast path: qGray() of QImage::pixel().
QImage referenceGrayscale(const QImage& src) {
  QImage dst(src.size(), QImage::Format_Indexed8);
  dst.setColorTable(createGrayscalePalette());
  for (int y = 0; y < src.height(); ++y) {
    for (int x = 0; x < src.width(); ++x) {
      dst.scanLine(y)[x] = static_cast<uchar>(qGray(src.pixel(x, y)));
    }
  }
  return dst;
}
}  // namespace

BOOST_AUTO_TEST_CASE(test_row_wise_conversion_matches_pixel_reference) {
  std::mt19937 rng(1212);
  const QImage::Format formats[]
      = {QImage::Format_RGB32,   QImage::Format_ARGB32,     QImage::Format_ARGB32_Premultiplied,
         QImage::Format_RGB888,  QImage::Format_Grayscale8, QImage::Format_RGB16,
         QImage::Format_RGBA8888};
  const QSize sizes[] = {QSize(1, 1), QSize(3, 5), QSize(61, 17), QSize(128, 33)};
  for (const QImage::Format format : formats) {
    for (const QSize& size : sizes) {
      const QImage image = randomImage(size, format, rng);
      const QImage expected = referenceGrayscale(image);
      BOOST_CHECK_MESSAGE(toGrayscale(image) == expected, "format " << int(format));

      // The histogram takes the same path for color images.
      GrayscaleHistogram expectedHistogram(expected);
      const GrayscaleHistogram histogram(image);
      for (int level = 0; level < 256; ++level) {
        BOOST_CHECK_EQUAL(histogram[level], expectedHistogram[level]);
      }
    }
  }
}

// Translucent pixels: the conversion must treat the stored premultiplied values like pixel() does.
BOOST_AUTO_TEST_CASE(test_premultiplied_conversion_with_valid_alpha) {
  std::mt19937 rng(99);
  const QImage argb = randomImage(QSize(70, 40), QImage::Format_ARGB32, rng);
  const QImage premultiplied = argb.convertToFormat(QImage::Format_ARGB32_Premultiplied);
  BOOST_CHECK(toGrayscale(premultiplied) == referenceGrayscale(premultiplied));
}

BOOST_AUTO_TEST_CASE(test_darkest_gray_level_reads_the_gray_copy) {
  std::mt19937 rng(5);
  QImage color = randomImage(QSize(40, 30), QImage::Format_RGB32, rng);
  // One known dark pixel: gray level of (10, 20, 30) is (110 + 320 + 150) / 32 = 18.
  color.setPixel(7, 3, qRgb(10, 20, 30));
  const QImage gray = referenceGrayscale(color);
  uchar darkest = 255;
  for (int y = 0; y < gray.height(); ++y) {
    for (int x = 0; x < gray.width(); ++x) {
      darkest = std::min(darkest, gray.constScanLine(y)[x]);
    }
  }
  BOOST_CHECK_EQUAL(int(darkestGrayLevel(color)), int(darkest));
  BOOST_CHECK_EQUAL(int(darkestGrayLevel(gray)), int(darkest));
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace tests
}  // namespace imageproc