// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include <Binarize.h>
#include <BinaryImage.h>
#include <Grayscale.h>
#include <IntegralImage.h>

#include <QImage>
#include <QSize>
#include <QtGlobal>
#include <algorithm>
#include <boost/test/unit_test.hpp>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <random>
#include <stdexcept>
#include <vector>

#include "Utils.h"

namespace imageproc {
namespace tests {
using namespace utils;

namespace {
// The Sauvola and Wolf binarizers as they were before the window loop was split into border and
// interior pixels. They stay here as the reference the faster code must match bit for bit.

BinaryImage referenceSauvola(const QImage& src, const QSize windowSize, const double k, const double delta) {
  if (windowSize.isEmpty()) {
    throw std::invalid_argument("referenceSauvola: invalid windowSize");
  }

  if (src.isNull()) {
    return BinaryImage();
  }

  const QImage gray(toGrayscale(src));
  if (gray.isNull()) {
    return BinaryImage();
  }
  const int w = gray.width();
  const int h = gray.height();

  IntegralImage<uint32_t> integralImage(w, h);
  IntegralImage<uint64_t> integralSqimage(w, h);

  const uint8_t* grayLine = gray.bits();
  const int grayBpl = gray.bytesPerLine();

  for (int y = 0; y < h; ++y) {
    integralImage.beginRow();
    integralSqimage.beginRow();
    for (int x = 0; x < w; ++x) {
      const uint32_t pixel = grayLine[x];
      integralImage.push(pixel);
      integralSqimage.push(pixel * pixel);
    }
    grayLine += grayBpl;
  }

  const int windowLowerHalf = windowSize.height() >> 1;
  const int windowUpperHalf = windowSize.height() - windowLowerHalf;
  const int windowLeftHalf = windowSize.width() >> 1;
  const int windowRightHalf = windowSize.width() - windowLeftHalf;

  BinaryImage bwImg(w, h);
  uint32_t* bwLine = bwImg.data();
  const int bwWpl = bwImg.wordsPerLine();

  const double frac_d = (double) delta / 128.0;
  grayLine = gray.bits();
  for (int y = 0; y < h; ++y) {
    const int top = std::max(0, y - windowLowerHalf);
    const int bottom = std::min(h, y + windowUpperHalf);  // exclusive
    for (int x = 0; x < w; ++x) {
      const int left = std::max(0, x - windowLeftHalf);
      const int right = std::min(w, x + windowRightHalf);  // exclusive
      const int area = (bottom - top) * (right - left);
      assert(area > 0);  // because windowSize > 0 and w > 0 and h > 0
      const QRect rect(left, top, right - left, bottom - top);
      const double windowSum = integralImage.sum(rect);
      const double windowSqsum = integralSqimage.sum(rect);

      const double rArea = 1.0 / area;
      const double mean = windowSum * rArea;
      const double sqmean = windowSqsum * rArea;

      const double variance = sqmean - mean * mean;
      const double deviation = std::sqrt(std::fabs(variance));
      const double frac_s = deviation / 128.0;

      const double threshold = mean * (1.0 - k * (1.0 - (frac_s + frac_d)));

      const uint32_t msb = uint32_t(1) << 31;
      const uint32_t mask = msb >> (x & 31);
      if (int(grayLine[x]) < threshold) {
        // black
        bwLine[x >> 5] |= mask;
      } else {
        // white
        bwLine[x >> 5] &= ~mask;
      }
    }
    grayLine += grayBpl;
    bwLine += bwWpl;
  }
  return bwImg;
}  // referenceSauvola

BinaryImage referenceWolf(const QImage& src,
                          const QSize windowSize,
                          const unsigned char lowerBound,
                          const unsigned char upperBound,
                          const double k,
                          const double delta) {
  if (windowSize.isEmpty()) {
    throw std::invalid_argument("referenceWolf: invalid windowSize");
  }

  if (src.isNull()) {
    return BinaryImage();
  }

  const QImage gray(toGrayscale(src));
  if (gray.isNull()) {
    return BinaryImage();
  }
  const int w = gray.width();
  const int h = gray.height();

  IntegralImage<uint32_t> integralImage(w, h);
  IntegralImage<uint64_t> integralSqimage(w, h);

  const uint8_t* grayLine = gray.bits();
  const int grayBpl = gray.bytesPerLine();

  uint32_t minGrayLevel = 255;

  for (int y = 0; y < h; ++y) {
    integralImage.beginRow();
    integralSqimage.beginRow();
    for (int x = 0; x < w; ++x) {
      const uint32_t pixel = grayLine[x];
      integralImage.push(pixel);
      integralSqimage.push(pixel * pixel);
      minGrayLevel = std::min(minGrayLevel, pixel);
    }
    grayLine += grayBpl;
  }

  const int windowLowerHalf = windowSize.height() >> 1;
  const int windowUpperHalf = windowSize.height() - windowLowerHalf;
  const int windowLeftHalf = windowSize.width() >> 1;
  const int windowRightHalf = windowSize.width() - windowLeftHalf;

  std::vector<float> means(w * h, 0);
  std::vector<float> deviations(w * h, 0);

  double maxDeviation = 0;

  for (int y = 0; y < h; ++y) {
    const int top = std::max(0, y - windowLowerHalf);
    const int bottom = std::min(h, y + windowUpperHalf);  // exclusive
    for (int x = 0; x < w; ++x) {
      const int left = std::max(0, x - windowLeftHalf);
      const int right = std::min(w, x + windowRightHalf);  // exclusive
      const int area = (bottom - top) * (right - left);
      assert(area > 0);  // because windowSize > 0 and w > 0 and h > 0
      const QRect rect(left, top, right - left, bottom - top);
      const double windowSum = integralImage.sum(rect);
      const double windowSqsum = integralSqimage.sum(rect);

      const double rArea = 1.0 / area;
      const double mean = windowSum * rArea;
      const double sqmean = windowSqsum * rArea;

      const double variance = sqmean - mean * mean;
      const double deviation = std::sqrt(std::fabs(variance));
      maxDeviation = std::max(maxDeviation, deviation);
      means[w * y + x] = (float) mean;
      deviations[w * y + x] = (float) deviation;
    }
  }

  // TODO: integral images can be disposed at this point.

  BinaryImage bwImg(w, h);
  uint32_t* bwLine = bwImg.data();
  const int bwWpl = bwImg.wordsPerLine();

  const double frac_d = (double) delta / 128.0;
  grayLine = gray.bits();
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const float mean = means[y * w + x];
      const float deviation = deviations[y * w + x];
      const double base = mean - minGrayLevel;
      const double frac_sn = deviation / maxDeviation;
      const double threshold = base * (1.0 - k * (1.0 - (frac_sn + frac_d))) + minGrayLevel;

      const uint32_t msb = uint32_t(1) << 31;
      const uint32_t mask = msb >> (x & 31);
      if ((grayLine[x] < lowerBound) || ((grayLine[x] <= upperBound) && (int(grayLine[x]) < threshold))) {
        // black
        bwLine[x >> 5] |= mask;
      } else {
        // white
        bwLine[x >> 5] &= ~mask;
      }
    }
    grayLine += grayBpl;
    bwLine += bwWpl;
  }
  return bwImg;
}  // referenceWolf

enum class ImageKind { Noise, TextLike, AllWhite, AllBlack };

QImage makeGrayImage(std::mt19937& generator, const int width, const int height, const ImageKind kind) {
  QImage image(width, height, QImage::Format_Indexed8);
  image.setColorTable(createGrayscalePalette());
  std::uniform_int_distribution<int> anyLevel(0, 255);
  std::uniform_int_distribution<int> percent(0, 99);
  for (int y = 0; y < height; ++y) {
    uint8_t* line = image.scanLine(y);
    for (int x = 0; x < width; ++x) {
      switch (kind) {
        case ImageKind::Noise:
          line[x] = uint8_t(anyLevel(generator));
          break;
        case ImageKind::TextLike:
          line[x]
              = (percent(generator) < 15) ? uint8_t(anyLevel(generator) / 4) : uint8_t(200 + anyLevel(generator) / 5);
          break;
        case ImageKind::AllWhite:
          line[x] = 255;
          break;
        case ImageKind::AllBlack:
          line[x] = 0;
          break;
      }
    }
  }
  return image;
}

struct BinarizeCase {
  int width;
  int height;
  QSize window;
  unsigned char lowerBound;
  unsigned char upperBound;
  double k;
  double delta;
};

bool sameAsReference(const QImage& image, const BinarizeCase& testCase) {
  const bool sauvolaSame = binarizeSauvola(image, testCase.window, testCase.k, testCase.delta)
                           == referenceSauvola(image, testCase.window, testCase.k, testCase.delta);
  const bool wolfSame
      = binarizeWolf(image, testCase.window, testCase.lowerBound, testCase.upperBound, testCase.k, testCase.delta)
        == referenceWolf(image, testCase.window, testCase.lowerBound, testCase.upperBound, testCase.k, testCase.delta);
  return sauvolaSame && wolfSame;
}

/** Image sizes around the word (32) and the window sizes, including a window larger than the image. */
std::vector<BinarizeCase> makeCases() {
  const int sizes[][2] = {{1, 1},  {1, 9},  {9, 1},   {2, 2},   {7, 5},   {31, 8},  {32, 8},
                          {33, 8}, {65, 3}, {64, 40}, {97, 61}, {200, 3}, {3, 200}, {130, 70}};
  const QSize windows[] = {QSize(1, 1),   QSize(2, 3),  QSize(3, 2),     QSize(7, 7),  QSize(31, 9),
                           QSize(32, 32), QSize(33, 5), QSize(500, 500), QSize(1, 80), QSize(80, 1)};
  const unsigned char bounds[][2] = {{0, 255}, {0, 0}, {255, 255}, {40, 210}, {0, 128}};
  const double params[][2] = {{0.3, 0.0}, {0.34, 10.0}, {-0.2, -5.0}};

  std::vector<BinarizeCase> cases;
  for (const auto& size : sizes) {
    for (const QSize& window : windows) {
      for (const auto& bound : bounds) {
        for (const auto& param : params) {
          cases.push_back({size[0], size[1], window, bound[0], bound[1], param[0], param[1]});
        }
      }
    }
  }
  return cases;
}

/** Median of the timing samples. */
double medianMilliseconds(std::vector<double> samples) {
  std::sort(samples.begin(), samples.end());
  return samples[samples.size() / 2];
}

template <typename Function>
double timeMilliseconds(Function function) {
  const auto start = std::chrono::steady_clock::now();
  function();
  const auto stop = std::chrono::steady_clock::now();
  return std::chrono::duration<double, std::milli>(stop - start).count();
}
}  // namespace

BOOST_AUTO_TEST_SUITE(BinarizeTestSuite)

BOOST_AUTO_TEST_CASE(wolf_and_sauvola_match_the_reference_on_random_images) {
  std::mt19937 generator(20261219);
  const ImageKind kinds[] = {ImageKind::Noise, ImageKind::TextLike};
  int failures = 0;
  int checked = 0;
  for (const BinarizeCase& testCase : makeCases()) {
    for (const ImageKind kind : kinds) {
      const QImage image(makeGrayImage(generator, testCase.width, testCase.height, kind));
      ++checked;
      if (!sameAsReference(image, testCase)) {
        ++failures;
        BOOST_ERROR("differs: " << testCase.width << "x" << testCase.height << " window " << testCase.window.width()
                                << "x" << testCase.window.height() << " bounds " << int(testCase.lowerBound) << ".."
                                << int(testCase.upperBound) << " k " << testCase.k);
        if (failures > 10) {
          return;
        }
      }
    }
  }
  BOOST_CHECK_GT(checked, 1000);
}

BOOST_AUTO_TEST_CASE(wolf_and_sauvola_match_the_reference_on_flat_images) {
  std::mt19937 generator(7);
  const ImageKind kinds[] = {ImageKind::AllWhite, ImageKind::AllBlack};
  const BinarizeCase cases[] = {{1, 1, QSize(1, 1), 0, 255, 0.3, 0.0},
                                {40, 30, QSize(5, 5), 0, 255, 0.3, 0.0},
                                {33, 3, QSize(500, 9), 0, 255, 0.3, 0.0},
                                {64, 64, QSize(32, 32), 10, 250, 0.34, 3.0}};
  for (const BinarizeCase& testCase : cases) {
    for (const ImageKind kind : kinds) {
      const QImage image(makeGrayImage(generator, testCase.width, testCase.height, kind));
      BOOST_CHECK(sameAsReference(image, testCase));
    }
  }
}

BOOST_AUTO_TEST_CASE(wolf_and_sauvola_match_the_reference_on_color_input) {
  std::mt19937 generator(11);
  const QImage gray(makeGrayImage(generator, 77, 41, ImageKind::Noise));
  const QImage color(gray.convertToFormat(QImage::Format_RGB32));
  const BinarizeCase testCase = {77, 41, QSize(15, 11), 0, 255, 0.3, 0.0};
  BOOST_CHECK(sameAsReference(color, testCase));
}

BOOST_AUTO_TEST_CASE(wolf_and_sauvola_reject_an_empty_window) {
  const QImage image(4, 4, QImage::Format_Indexed8);
  BOOST_CHECK_THROW(binarizeWolf(image, QSize(0, 3), 0, 255), std::invalid_argument);
  BOOST_CHECK_THROW(binarizeSauvola(image, QSize(3, 0)), std::invalid_argument);
}

/**
 * Timing against the reference at three page sizes (A4 at 150, 300 and 600 dpi); runs only when the
 * environment variable STA_BINARIZE_TIMING is set, because it takes a while.
 */
BOOST_AUTO_TEST_CASE(timing_against_reference) {
  if (!qEnvironmentVariableIsSet("STA_BINARIZE_TIMING")) {
    return;
  }
  std::mt19937 generator(5);
  const int pageSizes[][3] = {{150, 1240, 1754}, {300, 2480, 3508}, {600, 4961, 7016}};
  for (const auto& page : pageSizes) {
    const QImage image(makeGrayImage(generator, page[1], page[2], ImageKind::TextLike));
    const QSize window(page[0] / 4 | 1, page[0] / 4 | 1);
    std::vector<double> oldWolf, newWolf, oldSauvola, newSauvola;
    for (int run = 0; run < 5; ++run) {
      oldWolf.push_back(timeMilliseconds([&] { referenceWolf(image, window, 0, 255, 0.3, 0.0); }));
      newWolf.push_back(timeMilliseconds([&] { binarizeWolf(image, window, 0, 255, 0.3, 0.0); }));
      oldSauvola.push_back(timeMilliseconds([&] { referenceSauvola(image, window, 0.34, 0.0); }));
      newSauvola.push_back(timeMilliseconds([&] { binarizeSauvola(image, window, 0.34, 0.0); }));
    }
    std::cout << page[0] << " dpi (" << page[1] << "x" << page[2] << ", window " << window.width() << "): wolf old "
              << medianMilliseconds(oldWolf) << " ms, new " << medianMilliseconds(newWolf) << " ms; sauvola old "
              << medianMilliseconds(oldSauvola) << " ms, new " << medianMilliseconds(newSauvola) << " ms" << std::endl;
  }
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace tests
}  // namespace imageproc
