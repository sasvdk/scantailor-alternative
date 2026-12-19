// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include <ColorMixer.h>
#include <Grayscale.h>
#include <Simd.h>
#include <Transform.h>
#include <TransformMixers.h>
#include <TransformRows.h>

#include <QImage>
#include <QSize>
#include <QtGlobal>
#include <algorithm>
#include <boost/test/unit_test.hpp>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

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

// ---- The fast mixers against the mixers of ColorMixer.h (the arithmetic transform() used before) ----

using transform_detail::RgbScalarMixer;
using transform_detail::RgbSimdMixer;
using ReferenceRgb = RgbColorMixer<uint32_t>;

// Random sets of weighted pixels, with weights that add up to the total and with weights that do not (sums that
// wrap around, which must wrap exactly like the uint32_t arithmetic of ColorMixer.h).
template <typename FastMixer, typename ReferenceMixerT, typename Pixel>
static void checkMixerAgainstReference(const std::vector<Pixel>& pixels,
                                       const std::vector<uint32_t>& weights,
                                       const uint32_t totalWeight) {
  FastMixer fast;
  ReferenceMixerT reference;
  for (size_t i = 0; i < pixels.size(); ++i) {
    fast.add(pixels[i], weights[i]);
    reference.add(pixels[i], weights[i]);
  }
  BOOST_REQUIRE_EQUAL(fast.mix(totalWeight), reference.mix(totalWeight));
}

BOOST_AUTO_TEST_CASE(test_mixers_match_reference) {
  std::mt19937 rng(11);
  for (int round = 0; round < 60000; ++round) {
    const uint32_t commonWeight = (round % 4 == 0) ? 1024 : 1 + (rng() % 70000);
    const size_t count = 1 + (rng() % 9);
    std::vector<uint32_t> pixels(count);
    std::vector<uint32_t> weights(count);
    uint32_t remaining = commonWeight;
    for (size_t i = 0; i < count; ++i) {
      pixels[i] = uint32_t(rng());
      weights[i] = (i + 1 == count) ? remaining : (rng() % (remaining + 1));
      remaining -= weights[i];
    }
    // Totals equal to the weights' sum.
    checkMixerAgainstReference<RgbSimdMixer, ReferenceRgb>(pixels, weights, commonWeight);
    checkMixerAgainstReference<RgbScalarMixer, ReferenceRgb>(pixels, weights, commonWeight);

    // Any other total, and weights beyond 16 bits.
    std::vector<uint32_t> wideWeights(count);
    for (size_t i = 0; i < count; ++i) {
      wideWeights[i] = (round % 2 == 0) ? uint32_t(rng()) : (rng() % 40000);
    }
    const uint32_t otherTotal = 1 + (rng() % 5000000);
    checkMixerAgainstReference<RgbSimdMixer, ReferenceRgb>(pixels, wideWeights, otherTotal);
    checkMixerAgainstReference<RgbScalarMixer, ReferenceRgb>(pixels, wideWeights, otherTotal);
  }
}

// The SIMD wrapper operations the RGB mixer uses, against plain integer arithmetic, for the weight ranges where
// the SSE2 code takes different routes (up to 0x7FFF, up to 0xFFFF, beyond).
BOOST_AUTO_TEST_CASE(test_simd_pixel_multiply) {
  std::mt19937 rng(3);
  const uint32_t edgeWeights[] = {0, 1, 0x7FFE, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 0x10001, 0xFFFFFFFFu};
  for (int round = 0; round < 20000; ++round) {
    const uint32_t pixel = uint32_t(rng());
    const uint32_t weight = (round < 9 * 100) ? edgeWeights[round % 9] : uint32_t(rng() >> (rng() % 32));
    uint32_t lanes[simd::kLanes];
    simd::storeInt(lanes, simd::mulWeight(simd::bytesToInt4(pixel), weight));
    for (int lane = 0; lane < simd::kLanes; ++lane) {
      BOOST_REQUIRE_EQUAL(lanes[lane], ((pixel >> (8 * lane)) & 0xFF) * weight);
    }
  }
}

// ---- The whole transform: fast mixers against the old mixers ----

template <typename StorageUnit, typename Mixer>
static std::vector<StorageUnit> runRows(const std::vector<StorageUnit>& src,
                                        const QSize& srcSize,
                                        const QTransform& xform,
                                        const QRect& dstRect,
                                        const StorageUnit outsideColor,
                                        const int outsideFlags,
                                        const QSizeF& minMappingArea) {
  std::vector<StorageUnit> dst(size_t(dstRect.width()) * size_t(dstRect.height()));
  transform_detail::transformRows<StorageUnit, Mixer>(src.data(), srcSize.width(), srcSize, dst.data(), dstRect.width(),
                                                      xform, dstRect, outsideColor, outsideFlags, minMappingArea, 0,
                                                      dstRect.height());
  return dst;
}

static std::vector<uint32_t> randomRgbPixels(std::mt19937& rng, const QSize& size, const bool smooth) {
  std::vector<uint32_t> pixels(size_t(size.width()) * size_t(size.height()));
  uint32_t color = uint32_t(rng());
  for (uint32_t& pixel : pixels) {
    // Noise, or slowly changing colors that make the mixed results land on rounding edges more often.
    color = smooth ? (color & 0xFFFEFEFEu) + ((rng() & 1) ? 0x010101u : 0u) : uint32_t(rng());
    pixel = 0xFF000000u | color;
  }
  return pixels;
}

BOOST_AUTO_TEST_CASE(test_fast_mixers_match_old_transform) {
  std::mt19937 rng(2024);
  const QSize sizes[] = {QSize(1, 1), QSize(1, 9),   QSize(9, 1),  QSize(3, 3),   QSize(5, 3),
                         QSize(7, 2), QSize(33, 17), QSize(64, 5), QSize(100, 80)};
  const double scales[] = {0.125, 0.2, 0.33, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 4.0};
  const OutsidePixels outsideModes[]
      = {OutsidePixels::assumeColor(QColor(200, 100, 50)), OutsidePixels::assumeWeakColor(QColor(200, 100, 50)),
         OutsidePixels::assumeWeakNearest()};
  int comparisons = 0;
  for (const QSize& size : sizes) {
    for (const bool smooth : {false, true}) {
      const std::vector<uint32_t> rgb = randomRgbPixels(rng, size, smooth);
      for (const double scale : scales) {
        for (const double angle : {0.0, 2.3, -7.0, 45.0}) {
          for (const OutsidePixels& outside : outsideModes) {
            QTransform xform;
            xform.translate(rng() % 7 - 3, rng() % 5 - 2);
            xform.rotate(angle);
            xform.scale(scale, scale);
            const QRect dstRect(-2, -1, std::max(1, int(size.width() * scale) + 5),
                                std::max(1, int(size.height() * scale) + 3));
            const QSizeF minArea(1.0, 1.0);

            const uint32_t outsideRgb = outside.rgb();
            const auto expectedRgb
                = runRows<uint32_t, ReferenceRgb>(rgb, size, xform, dstRect, outsideRgb, outside.flags(), minArea);
            BOOST_REQUIRE(
                expectedRgb
                == (runRows<uint32_t, RgbSimdMixer>(rgb, size, xform, dstRect, outsideRgb, outside.flags(), minArea)));
            BOOST_REQUIRE(expectedRgb
                          == (runRows<uint32_t, RgbScalarMixer>(rgb, size, xform, dstRect, outsideRgb, outside.flags(),
                                                                minArea)));

            ++comparisons;
          }
        }
      }
    }
  }
  BOOST_CHECK_EQUAL(comparisons, 9 * 2 * 10 * 4 * 3);
}

// The public functions on a page-sized image, with the tilt of a typical deskew, against the old mixers. Also
// shows that the pixels do not depend on which mixer transform() was built with.
BOOST_AUTO_TEST_CASE(test_public_transform_matches_old_mixers) {
  std::mt19937 rng(8);
  const QSize size(321, 257);
  QImage src(size, QImage::Format_RGB32);
  const std::vector<uint32_t> pixels = randomRgbPixels(rng, size, false);
  for (int y = 0; y < size.height(); ++y) {
    std::memcpy(src.scanLine(y), pixels.data() + size_t(y) * size_t(size.width()), size_t(size.width()) * 4);
  }
  QTransform xform;
  xform.translate(12, -7);
  xform.rotate(1.7);
  xform.scale(0.83, 0.83);
  const QRect dstRect(-10, -10, 300, 250);
  const OutsidePixels outside = OutsidePixels::assumeColor(QColor(255, 255, 255));
  const QImage fast = transform(src, xform, dstRect, outside);
  const auto expected
      = runRows<uint32_t, ReferenceRgb>(pixels, size, xform, dstRect, outside.rgb(), outside.flags(), QSizeF(1.0, 1.0));
  BOOST_REQUIRE(fast.size() == dstRect.size());
  for (int y = 0; y < fast.height(); ++y) {
    BOOST_REQUIRE(std::memcmp(fast.constScanLine(y), expected.data() + size_t(y) * size_t(dstRect.width()),
                              size_t(dstRect.width()) * 4)
                  == 0);
  }
}

// Timing of the mixers on a 300-dpi page. Off unless STA_TRANSFORM_BENCH is set. Prints the median of several
// alternating runs, in milliseconds, for one thread.
BOOST_AUTO_TEST_CASE(test_transform_timing) {
  if (!qEnvironmentVariableIsSet("STA_TRANSFORM_BENCH")) {
    return;
  }
  std::mt19937 rng(1);
  const QSize size(2480, 3508);
  std::vector<uint32_t> rgb(size_t(size.width()) * size_t(size.height()));
  for (size_t i = 0; i < rgb.size(); ++i) {
    // Page-like content: mostly white paper with noisy dark text spots.
    rgb[i] = (rng() % 8 == 0) ? (0xFF000000u | uint32_t(rng())) : 0xFFF0F0E8u;
  }
  QTransform xform;
  xform.rotate(1.5);
  const QRect dstRect(0, 0, size.width(), size.height());
  const int flags = OutsidePixels::COLOR;
  const auto time = [&](const auto& run) {
    const auto start = std::chrono::steady_clock::now();
    run();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  };
  std::vector<double> reference, scalar, simdTimes;
  for (int round = 0; round < 21; ++round) {
    reference.push_back(
        time([&] { runRows<uint32_t, ReferenceRgb>(rgb, size, xform, dstRect, 0xFFFFFFFFu, flags, {1, 1}); }));
    scalar.push_back(
        time([&] { runRows<uint32_t, RgbScalarMixer>(rgb, size, xform, dstRect, 0xFFFFFFFFu, flags, {1, 1}); }));
    simdTimes.push_back(
        time([&] { runRows<uint32_t, RgbSimdMixer>(rgb, size, xform, dstRect, 0xFFFFFFFFu, flags, {1, 1}); }));
  }
  const auto median = [](std::vector<double> values) {
    std::sort(values.begin(), values.end());
    return values[values.size() / 2];
  };
  BOOST_TEST_MESSAGE("transform timing, ms (median of 21, one thread): rgb old "
                     << median(reference) << ", rgb scalar mixer " << median(scalar) << ", rgb SIMD mixer "
                     << median(simdTimes));
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace tests
}  // namespace imageproc
