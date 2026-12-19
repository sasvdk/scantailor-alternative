// Copyright (C) 2026  ScanTailor Alternative contributors
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_IMAGEPROC_TRANSFORMMIXERS_H_
#define SCANTAILOR_IMAGEPROC_TRANSFORMMIXERS_H_

// The color mixers of transform(). They give the same integers as GrayColorMixer and RgbColorMixer in
// ColorMixer.h (which the dewarper still uses), but RgbSimdMixer keeps the three channel sums in one SIMD
// register. RgbColorMixer stays as the reference that a check compares them with.

#include <cassert>
#include <cstdint>

#include "ColorMixer.h"
#include "Simd.h"

namespace imageproc {
namespace transform_detail {

// (value + total / 2) / total in uint32_t arithmetic, the rounding division of RgbColorMixer::integerMix().
inline uint32_t roundedQuotient(const uint32_t value, const uint32_t totalWeight) {
  return (value + (totalWeight >> 1)) / totalWeight;
}

// The mix of RgbColorMixer::integerMix() from three accumulated channels.
inline uint32_t finishRgb(const uint32_t red, const uint32_t green, const uint32_t blue, const uint32_t totalWeight) {
  const uint32_t r = roundedQuotient(red, totalWeight);
  const uint32_t g = roundedQuotient(green, totalWeight);
  const uint32_t b = roundedQuotient(blue, totalWeight);
  return uint32_t(0xff000000) | (r << 16) | (g << 8) | b;
}

// The channels one at a time, the arithmetic of RgbColorMixer::add().
class RgbScalarMixer {
 public:
  void add(const uint32_t rgb, const uint32_t weight) {
    m_red += ((rgb >> 16) & 0xFF) * weight;
    m_green += ((rgb >> 8) & 0xFF) * weight;
    m_blue += (rgb & 0xFF) * weight;
  }

  uint32_t mix(const uint32_t totalWeight) const {
    assert(totalWeight > 0);
    return finishRgb(m_red, m_green, m_blue, totalWeight);
  }

 private:
  uint32_t m_red = 0;
  uint32_t m_green = 0;
  uint32_t m_blue = 0;
};

// The three channels (and a fourth lane that is ignored) in one SIMD register: lane 0 is blue, 1 green, 2 red.
// The sums are the same uint32_t integers as the scalar mixer's.
class RgbSimdMixer {
 public:
  void add(const uint32_t rgb, const uint32_t weight) {
    m_sums = simd::addInt(m_sums, simd::mulWeight(simd::bytesToInt4(rgb), weight));
  }

  uint32_t mix(const uint32_t totalWeight) const {
    assert(totalWeight > 0);
    uint32_t lanes[simd::kLanes];
    simd::storeInt(lanes, m_sums);
    return finishRgb(lanes[2], lanes[1], lanes[0], totalWeight);
  }

 private:
  simd::Int4 m_sums = simd::set1Int(0);
};

#if defined(STA_SIMD_SSE2) || defined(STA_SIMD_NEON)
using RgbMixer = RgbSimdMixer;
#else
using RgbMixer = RgbScalarMixer;
#endif

}  // namespace transform_detail
}  // namespace imageproc

#endif  // ifndef SCANTAILOR_IMAGEPROC_TRANSFORMMIXERS_H_
