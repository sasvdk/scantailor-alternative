// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include <BWColor.h>
#include <BinaryImage.h>
#include <Connectivity.h>
#include <Grayscale.h>
#include <SeedFill.h>
#include <SeedFillGeneric.h>

#include <QImage>
#include <QPoint>
#include <QSize>
#include <algorithm>
#include <boost/test/unit_test.hpp>
#include <cstdint>
#include <random>
#include <vector>

#include "Utils.h"

namespace imageproc {
namespace tests {
using namespace utils;

namespace {
uint8_t brighter(uint8_t lhs, uint8_t rhs) {
  return std::max(lhs, rhs);
}

uint8_t darker(uint8_t lhs, uint8_t rhs) {
  return std::min(lhs, rhs);
}

/** Random pixels in a buffer whose rows are \p stride wide; the padding is random as well. */
std::vector<uint8_t> randomBuffer(std::mt19937& generator, int stride, int height) {
  std::vector<uint8_t> buffer(stride * height);
  for (uint8_t& value : buffer) {
    value = static_cast<uint8_t>(generator() & 0xff);
  }
  return buffer;
}

/** The first \p width values of each row, without the padding. */
std::vector<uint8_t> packedRows(const std::vector<uint8_t>& buffer, int stride, int width, int height) {
  std::vector<uint8_t> packed;
  for (int y = 0; y < height; ++y) {
    packed.insert(packed.end(), buffer.begin() + y * stride, buffer.begin() + y * stride + width);
  }
  return packed;
}

/**
 * Fills once with seed and mask rows of different widths and once with the same pixels in
 * tightly packed rows. The row widths must not change the result.
 */
bool fillIgnoresRowWidths(std::mt19937& generator, Connectivity connectivity) {
  const int width = 9;
  const int height = 7;
  const int seedStride = width + 3;
  // The wider one, so that a pointer moved by the wrong row width stays inside the buffer.
  const int maskStride = width + 7;

  std::vector<uint8_t> seed(randomBuffer(generator, seedStride, height));
  const std::vector<uint8_t> mask(randomBuffer(generator, maskStride, height));
  std::vector<uint8_t> packedSeed(packedRows(seed, seedStride, width, height));
  const std::vector<uint8_t> packedMask(packedRows(mask, maskStride, width, height));

  const QSize size(width, height);
  seedFillGenericInPlace(&brighter, &darker, connectivity, seed.data(), seedStride, size, mask.data(), maskStride);
  seedFillGenericInPlace(&brighter, &darker, connectivity, packedSeed.data(), width, size, packedMask.data(), width);
  return packedRows(seed, seedStride, width, height) == packedSeed;
}

/** Random gray image with few levels, so that the fills have many ties and many second drops. */
GrayImage randomGrayImageFrom(std::mt19937& generator, int width, int height) {
  QImage image(width, height, QImage::Format_Indexed8);
  image.setColorTable(createGrayscalePalette());
  std::uniform_int_distribution<int> level(0, 9);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      image.setPixel(x, y, level(generator));
    }
  }
  return GrayImage(image);
}

/**
 * Runs the fast fill and the slow reference on many small random images (fixed seed, so a failure
 * repeats) and returns on how many of them the two differ. A pixel whose value drops twice is
 * rare in a 5 x 5 image, so the count needs tens of thousands of images to be reliable.
 */
int countGrayFillMismatches(Connectivity connectivity, unsigned seedValue) {
  std::mt19937 generator(seedValue);
  std::uniform_int_distribution<int> size(2, 8);
  int mismatches = 0;
  for (int i = 0; i < 40000; ++i) {
    const int width = size(generator);
    const int height = size(generator);
    const GrayImage seed(randomGrayImageFrom(generator, width, height));
    const GrayImage mask(randomGrayImageFrom(generator, width, height));
    if (seedFillGray(seed, mask, connectivity) != seedFillGraySlow(seed, mask, connectivity)) {
      ++mismatches;
    }
  }
  return mismatches;
}
}  // namespace

BOOST_AUTO_TEST_SUITE(SeedFillTestSuite)

BOOST_AUTO_TEST_CASE(test_regression_1) {
  int seed_data[70 * 2] = {0};
  int mask_data[70 * 2] = {0};

  seed_data[32] = 1;
  seed_data[64] = 1;

  mask_data[32] = 1;
  mask_data[64] = 1;
  mask_data[70 + 31] = 1;
  mask_data[70 + 63] = 1;

  const BinaryImage seed(makeBinaryImage(seed_data, 70, 2));
  const BinaryImage mask(makeBinaryImage(mask_data, 70, 2));
  BOOST_CHECK(seedFill(seed, mask, CONN8) == mask);
}

BOOST_AUTO_TEST_CASE(test_regression_2) {
  int seed_data[70 * 2] = {0};
  int mask_data[70 * 2] = {0};

  seed_data[32] = 1;
  seed_data[64] = 1;

  mask_data[31] = 1;
  mask_data[63] = 1;
  mask_data[70 + 31] = 1;
  mask_data[70 + 63] = 1;

  const BinaryImage seed(makeBinaryImage(seed_data, 70, 2));
  const BinaryImage mask(makeBinaryImage(mask_data, 70, 2));
  BOOST_CHECK(seedFill(seed, mask, CONN8) == BinaryImage(70, 2, WHITE));
}

BOOST_AUTO_TEST_CASE(test_regression_3) {
  static const int seed_data[] = {1, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 1, 1, 0, 0, 0, 0, 1, 1, 1, 0, 0};

  static const int mask_data[] = {0, 1, 0, 0, 1, 0, 1, 0, 0, 0, 1, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 1, 0, 0, 1};

  static const int fill_data[] = {0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0};

  const BinaryImage seed(makeBinaryImage(seed_data, 5, 5));
  const BinaryImage mask(makeBinaryImage(mask_data, 5, 5));
  const BinaryImage fill(makeBinaryImage(fill_data, 5, 5));

  BOOST_REQUIRE(seedFill(seed, mask, CONN8) == fill);
}

BOOST_AUTO_TEST_CASE(test_regression_4) {
  static const int seed_data[] = {0, 1, 1, 0, 0, 1, 0, 0, 1, 0, 1, 1, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 1, 1, 1};

  static const int mask_data[] = {1, 1, 1, 0, 1, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 1, 1, 1, 1, 0, 1, 0, 1, 0, 1};

  static const int fill_data[] = {1, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 1, 1, 1, 1, 0, 1, 0, 1, 0, 1};

  const BinaryImage seed(makeBinaryImage(seed_data, 5, 5));
  const BinaryImage mask(makeBinaryImage(mask_data, 5, 5));
  const BinaryImage fill(makeBinaryImage(fill_data, 5, 5));
  BOOST_REQUIRE(seedFill(seed, mask, CONN4) == fill);
}

BOOST_AUTO_TEST_CASE(test_gray4_random) {
  BOOST_CHECK_EQUAL(countGrayFillMismatches(CONN4, 20261219), 0);
}

BOOST_AUTO_TEST_CASE(test_gray8_random) {
  BOOST_CHECK_EQUAL(countGrayFillMismatches(CONN8, 20261220), 0);
}

BOOST_AUTO_TEST_CASE(test_gray_vs_binary) {
  for (int i = 0; i < 200; ++i) {
    const BinaryImage binSeed(randomBinaryImage(5, 5));
    const BinaryImage binMask(randomBinaryImage(5, 5));
    const GrayImage graySeed(toGrayscale(binSeed.toQImage()));
    const GrayImage grayMask(toGrayscale(binMask.toQImage()));
    const BinaryImage fillBin4(seedFill(binSeed, binMask, CONN4));
    const BinaryImage fillBin8(seedFill(binSeed, binMask, CONN8));
    const GrayImage fillGray4(seedFillGray(graySeed, grayMask, CONN4));
    const GrayImage fillGray8(seedFillGray(graySeed, grayMask, CONN8));

    if (fillGray4 != GrayImage(fillBin4.toQImage())) {
      BOOST_ERROR("grayscale 4-fill != binary 4-fill at index " << i);
      dumpBinaryImage(binSeed, "seed");
      dumpBinaryImage(binMask, "mask");
      dumpBinaryImage(fillBin4, "bin_fill");
      dumpBinaryImage(BinaryImage(fillGray4), "gray_fill");
      break;
    }

    if (fillGray8 != GrayImage(fillBin8.toQImage())) {
      BOOST_ERROR("grayscale 8-fill != binary 8-fill at index " << i);
      dumpBinaryImage(binSeed, "seed");
      dumpBinaryImage(binMask, "mask");
      dumpBinaryImage(fillBin8, "bin_fill");
      dumpBinaryImage(BinaryImage(fillGray8), "gray_fill");
      break;
    }
  }
}

BOOST_AUTO_TEST_CASE(test_generic_different_row_widths) {
  std::mt19937 generator(20261214);
  for (int i = 0; i < 200; ++i) {
    if (!fillIgnoresRowWidths(generator, CONN4)) {
      BOOST_ERROR("4-fill depends on the row widths at iteration " << i);
      break;
    }
    if (!fillIgnoresRowWidths(generator, CONN8)) {
      BOOST_ERROR("8-fill depends on the row widths at iteration " << i);
      break;
    }
  }
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace tests
}  // namespace imageproc