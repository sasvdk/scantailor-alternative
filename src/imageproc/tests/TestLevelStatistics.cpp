// SPDX-License-Identifier: GPL-3.0-or-later
// Checks the order statistics of the restoration levels (restoration/LevelStatistics.h) against
// sorting each channel, for serial and threaded stripe counting.

#include <algorithm>
#include <boost/test/unit_test.hpp>
#include <functional>
#include <random>
#include <thread>
#include <vector>

#include "../../core/filters/output/restoration/LevelStatistics.h"

namespace imageproc {
namespace tests {
namespace {
using restoration::stats::FloatRgbView;
using restoration::stats::OrderStatistics;

struct TestImage {
  int rows = 0;
  int cols = 0;
  std::vector<float> pixels;  // interleaved RGB, rows * cols * 3

  FloatRgbView view() const { return {pixels.data(), rows, cols, std::ptrdiff_t(cols) * 3}; }
};

enum class Kind {
  Noise,
  FewLevels,
  Gray,
  GrayWithZeroSigns,
  ZeroSignsAndOneColoredPixel,
  GrayWithOneColoredPixel,
  Negative
};

TestImage makeImage(Kind kind, int rows, int cols, std::mt19937& rng) {
  TestImage image;
  image.rows = rows;
  image.cols = cols;
  image.pixels.resize(size_t(rows) * cols * 3);
  std::uniform_real_distribution<float> unit(0.f, 1.f);
  std::uniform_int_distribution<int> level(0, 5);
  for (size_t i = 0; i < size_t(rows) * cols; ++i) {
    float* pixel = &image.pixels[3 * i];
    switch (kind) {
      case Kind::Noise:
        pixel[0] = unit(rng);
        pixel[1] = unit(rng);
        pixel[2] = unit(rng);
        break;
      case Kind::FewLevels:  // many ties, as on a scan with flat paper
        for (int c = 0; c < 3; ++c)
          pixel[c] = level(rng) / 5.f;
        break;
      case Kind::Gray:
        pixel[0] = pixel[1] = pixel[2] = unit(rng);
        break;
      case Kind::ZeroSignsAndOneColoredPixel:
      case Kind::GrayWithZeroSigns: {
        // Equal as floats, different in bits: green and blue are -0 where red is +0.
        const float value = (level(rng) == 0) ? 0.f : unit(rng);
        pixel[0] = value;
        pixel[1] = pixel[2] = (value == 0.f && (rng() & 1)) ? -0.f : value;
        break;
      }
      case Kind::GrayWithOneColoredPixel:
        pixel[0] = pixel[1] = pixel[2] = unit(rng);
        break;
      case Kind::Negative:
        pixel[0] = unit(rng) * 4.f - 2.f;
        pixel[1] = unit(rng) * 4.f - 3.f;
        pixel[2] = unit(rng) * 2.f;
        break;
    }
  }
  if (kind == Kind::GrayWithOneColoredPixel || kind == Kind::ZeroSignsAndOneColoredPixel) {
    // The last pixel of the last row differs, so stripes that end early must still agree.
    image.pixels[image.pixels.size() - 1] += 0.25f;
  }
  return image;
}

void serialRunner(int count, const std::function<void(int)>& body) {
  for (int s = 0; s < count; ++s) {
    body(s);
  }
}

void threadedRunner(int count, const std::function<void(int)>& body) {
  std::vector<std::thread> threads;
  for (int s = 0; s < count; ++s) {
    threads.emplace_back([&body, s] { body(s); });
  }
  for (std::thread& thread : threads) {
    thread.join();
  }
}

std::vector<float> sortedChannel(const TestImage& image, int channel) {
  std::vector<float> values;
  for (size_t i = 0; i < size_t(image.rows) * image.cols; ++i) {
    values.push_back(image.pixels[3 * i + channel]);
  }
  std::sort(values.begin(), values.end());
  return values;
}

bool referenceNeutral(const TestImage& image) {
  for (size_t i = 0; i < size_t(image.rows) * image.cols; ++i) {
    const float* pixel = &image.pixels[3 * i];
    if (pixel[0] != pixel[1] || pixel[1] != pixel[2]) {
      return false;
    }
  }
  return true;
}

void checkAgainstSorting(const TestImage& image, int stripes, bool threaded) {
  const size_t total = size_t(image.rows) * image.cols;
  const size_t last = total - 1;
  const std::vector<size_t> ranks = {0,
                                     total / 1000,
                                     std::min(last, total / 1000 + 1),
                                     total / 2,
                                     last - std::min(last, total / 1000),
                                     last - std::min(last, total / 1000 / 2),
                                     last};
  const OrderStatistics result = restoration::stats::channelOrderStatistics(
      image.view(), ranks, stripes, threaded ? threadedRunner : serialRunner, [] {});
  BOOST_CHECK_EQUAL(result.neutral, referenceNeutral(image));
  BOOST_REQUIRE_EQUAL(result.channels, result.neutral ? 1 : 3);
  for (int channel = 0; channel < result.channels; ++channel) {
    const std::vector<float> sorted = sortedChannel(image, channel);
    BOOST_REQUIRE_EQUAL(result.values[channel].size(), ranks.size());
    for (size_t i = 0; i < ranks.size(); ++i) {
      BOOST_CHECK_EQUAL(result.values[channel][i], sorted[ranks[i]]);
    }
  }
}
}  // namespace

BOOST_AUTO_TEST_SUITE(LevelStatisticsTestSuite)

BOOST_AUTO_TEST_CASE(matches_sorting_on_random_images) {
  std::mt19937 rng(20261212);
  const Kind kinds[] = {Kind::Noise,
                        Kind::FewLevels,
                        Kind::Gray,
                        Kind::GrayWithZeroSigns,
                        Kind::ZeroSignsAndOneColoredPixel,
                        Kind::GrayWithOneColoredPixel,
                        Kind::Negative};
  const std::pair<int, int> sizes[] = {{1, 1}, {3, 7}, {301, 53}, {600, 120}};
  for (const Kind kind : kinds) {
    for (const auto& size : sizes) {
      const TestImage image = makeImage(kind, size.first, size.second, rng);
      for (const int stripes : {1, 2, 5, 8}) {
        checkAgainstSorting(image, stripes, false);
      }
      checkAgainstSorting(image, 4, true);
    }
  }
}

BOOST_AUTO_TEST_CASE(stripe_count_does_not_change_the_result) {
  std::mt19937 rng(3);
  const TestImage image = makeImage(Kind::Noise, 700, 90, rng);
  const std::vector<size_t> ranks = {630, 631, 62369, 62370};
  const OrderStatistics single
      = restoration::stats::channelOrderStatistics(image.view(), ranks, 1, serialRunner, [] {});
  for (const int stripes : {2, 3, 7, 16}) {
    const OrderStatistics split
        = restoration::stats::channelOrderStatistics(image.view(), ranks, stripes, serialRunner, [] {});
    for (int channel = 0; channel < 3; ++channel) {
      BOOST_CHECK(split.values[channel] == single.values[channel]);
    }
  }
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace tests
}  // namespace imageproc
