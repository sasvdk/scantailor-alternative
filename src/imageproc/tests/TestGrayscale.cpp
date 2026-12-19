// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include <BinaryImage.h>
#include <Grayscale.h>

#include <QElapsedTimer>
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

namespace {
enum class MaskKind { Empty, Full, Sparse, Random };

// Fills every word of the mask, padding bits after the last pixel included: the histogram must ignore them.
BinaryImage makeMask(const QSize& size, const MaskKind kind, std::mt19937& rng) {
  BinaryImage mask(size, WHITE);
  const int wordsPerLine = mask.wordsPerLine();
  for (int y = 0; y < size.height(); ++y) {
    uint32_t* line = mask.data() + y * wordsPerLine;
    for (int i = 0; i < wordsPerLine; ++i) {
      switch (kind) {
        case MaskKind::Empty:
          line[i] = 0;
          break;
        case MaskKind::Full:
          line[i] = ~uint32_t(0);
          break;
        case MaskKind::Sparse:
          line[i] = (rng() % 3 == 0) ? (rng() & rng() & rng()) : 0;
          break;
        case MaskKind::Random:
          line[i] = static_cast<uint32_t>(rng());
          break;
      }
    }
  }
  return mask;
}

// What the masked histogram did before the row-wise path: qGray() of QImage::pixel() per masked pixel.
GrayscaleHistogram referenceMaskedHistogram(const QImage& image, const BinaryImage& mask) {
  GrayscaleHistogram histogram((QImage()));
  const uint32_t msb = uint32_t(1) << 31;
  for (int y = 0; y < image.height(); ++y) {
    const uint32_t* maskLine = mask.data() + y * mask.wordsPerLine();
    for (int x = 0; x < image.width(); ++x) {
      if (maskLine[x >> 5] & (msb >> (x & 31))) {
        ++histogram[qGray(image.pixel(x, y))];
      }
    }
  }
  return histogram;
}
}  // namespace

BOOST_AUTO_TEST_CASE(test_masked_histogram_matches_pixel_reference) {
  std::mt19937 rng(2024);
  const QImage::Format formats[]
      = {QImage::Format_RGB32,   QImage::Format_ARGB32,     QImage::Format_ARGB32_Premultiplied,
         QImage::Format_RGB888,  QImage::Format_Grayscale8, QImage::Format_RGB16,
         QImage::Format_RGBA8888};
  const int widths[] = {1, 31, 32, 33, 64, 65, 130};
  const MaskKind kinds[] = {MaskKind::Empty, MaskKind::Full, MaskKind::Sparse, MaskKind::Random};
  for (const QImage::Format format : formats) {
    for (const int width : widths) {
      for (const int height : {1, 7}) {
        const QImage image = randomImage(QSize(width, height), format, rng);
        for (const MaskKind kind : kinds) {
          const BinaryImage mask = makeMask(image.size(), kind, rng);
          const GrayscaleHistogram expected = referenceMaskedHistogram(image, mask);
          const GrayscaleHistogram histogram(image, mask);
          bool same = true;
          for (int level = 0; level < 256; ++level) {
            same = same && (histogram[level] == expected[level]);
          }
          BOOST_CHECK_MESSAGE(same, "format " << int(format) << " width " << width << " height " << height
                                              << " mask kind " << int(kind));
        }
      }
    }
  }
}

// Time the masked histogram on a page-sized image; off unless STA_TIMING_CHECKS is set.
BOOST_AUTO_TEST_CASE(test_masked_histogram_timing) {
  if (qEnvironmentVariableIsEmpty("STA_TIMING_CHECKS")) {
    return;
  }
  std::mt19937 rng(7);
  const QImage image = randomImage(QSize(2480, 3508), QImage::Format_RGB32, rng);
  const BinaryImage mask = makeMask(image.size(), MaskKind::Full, rng);
  for (int run = 0; run < 3; ++run) {
    QElapsedTimer timer;
    timer.start();
    const GrayscaleHistogram histogram(image, mask);
    const qint64 fast = timer.nsecsElapsed();
    timer.restart();
    const GrayscaleHistogram expected = referenceMaskedHistogram(image, mask);
    const qint64 slow = timer.nsecsElapsed();
    BOOST_CHECK_EQUAL(histogram[128], expected[128]);
    BOOST_TEST_MESSAGE("masked gray histogram: new " << fast / 1e6 << " ms, pixel() reference " << slow / 1e6 << " ms");
  }
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace tests
}  // namespace imageproc