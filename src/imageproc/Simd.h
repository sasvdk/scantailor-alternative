// Copyright (C) 2026  ScanTailor Alternative contributors
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_IMAGEPROC_SIMD_H_
#define SCANTAILOR_IMAGEPROC_SIMD_H_

// Baseline SIMD for the kernels that need it: four floats per vector, chosen at compile time with no run-time
// check. SSE2 is part of every x86-64 CPU and NEON of every ARM64 CPU, so no CPU needs a fallback. Everything else
// gets the plain C++ body at the bottom, which does the same arithmetic one lane at a time.
//
// Only operations that are exactly rounded (add, subtract, multiply, divide) or exact (compare, shift, convert)
// are wrapped, and none of them fuses a multiply with an add. A kernel written with these gives the same bits on
// every body, as long as its translation unit does not let the compiler contract a * b + c into an FMA.

#include <cstdint>
#include <cstring>

#if defined(_M_X64) || defined(__SSE2__)
#define STA_SIMD_SSE2 1
#include <emmintrin.h>
#elif defined(__aarch64__) || defined(_M_ARM64)
#define STA_SIMD_NEON 1
#if defined(_MSC_VER) && !defined(__clang__)
#include <arm64_neon.h>
#else
#include <arm_neon.h>
#endif
#endif

namespace imageproc {
namespace simd {

constexpr int kLanes = 4;

#if defined(STA_SIMD_SSE2)

using Float4 = __m128;
using Int4 = __m128i;
using Mask4 = __m128;

inline Float4 load(const float* p) {
  return _mm_loadu_ps(p);
}

inline void store(float* p, Float4 v) {
  _mm_storeu_ps(p, v);
}

inline Float4 set1(float v) {
  return _mm_set1_ps(v);
}

inline Int4 set1Int(int v) {
  return _mm_set1_epi32(v);
}

inline Float4 add(Float4 a, Float4 b) {
  return _mm_add_ps(a, b);
}

inline Float4 sub(Float4 a, Float4 b) {
  return _mm_sub_ps(a, b);
}

inline Float4 mul(Float4 a, Float4 b) {
  return _mm_mul_ps(a, b);
}

inline Float4 div(Float4 a, Float4 b) {
  return _mm_div_ps(a, b);
}

// For non-NaN inputs only.
inline Float4 max(Float4 a, Float4 b) {
  return _mm_max_ps(a, b);
}

inline Float4 min(Float4 a, Float4 b) {
  return _mm_min_ps(a, b);
}

inline Mask4 greater(Float4 a, Float4 b) {
  return _mm_cmpgt_ps(a, b);
}

inline Mask4 equal(Float4 a, Float4 b) {
  return _mm_cmpeq_ps(a, b);
}

inline Mask4 maskOr(Mask4 a, Mask4 b) {
  return _mm_or_ps(a, b);
}

// Lanes where the mask is set take a, the others take b.
inline Float4 select(Mask4 mask, Float4 a, Float4 b) {
  return _mm_or_ps(_mm_and_ps(mask, a), _mm_andnot_ps(mask, b));
}

// -1 where the mask is set, else 0.
inline Int4 maskToInt(Mask4 mask) {
  return _mm_castps_si128(mask);
}

inline Int4 truncToInt(Float4 v) {
  return _mm_cvttps_epi32(v);
}

inline Float4 toFloat(Int4 v) {
  return _mm_cvtepi32_ps(v);
}

inline Int4 bitsOf(Float4 v) {
  return _mm_castps_si128(v);
}

inline Float4 fromBits(Int4 v) {
  return _mm_castsi128_ps(v);
}

inline Int4 addInt(Int4 a, Int4 b) {
  return _mm_add_epi32(a, b);
}

inline Int4 subInt(Int4 a, Int4 b) {
  return _mm_sub_epi32(a, b);
}

inline Int4 andInt(Int4 a, Int4 b) {
  return _mm_and_si128(a, b);
}

inline Int4 orInt(Int4 a, Int4 b) {
  return _mm_or_si128(a, b);
}

template <int Bits>
inline Int4 shiftRight(Int4 v) {
  return _mm_srli_epi32(v, Bits);
}

template <int Bits>
inline Int4 shiftLeft(Int4 v) {
  return _mm_slli_epi32(v, Bits);
}

// The four bytes of a packed pixel, the lowest byte in lane 0, one byte per lane.
inline Int4 bytesToInt4(uint32_t packed) {
  const __m128i zero = _mm_setzero_si128();
  const __m128i bytes = _mm_cvtsi32_si128(static_cast<int>(packed));
  return _mm_unpacklo_epi16(_mm_unpacklo_epi8(bytes, zero), zero);
}

// Each lane (which must be below 32768) times the weight, modulo 2^32 like uint32_t arithmetic. SSE2 has no 32-bit
// multiply, so a 16-bit multiply-add does the common small weights and 16-bit multiplies do the others.
inline Int4 mulWeight(Int4 values, uint32_t weight) {
  if (weight <= 0x7FFF) {
    return _mm_madd_epi16(values, _mm_set1_epi32(static_cast<int>(weight)));
  }
  const __m128i low = _mm_set1_epi16(static_cast<short>(weight & 0xFFFF));
  const __m128i high = _mm_set1_epi16(static_cast<short>(weight >> 16));
  const __m128i lowProduct = _mm_mullo_epi16(values, low);
  const __m128i carry = _mm_mulhi_epu16(values, low);
  const __m128i highProduct = _mm_mullo_epi16(values, high);
  const __m128i upper = _mm_slli_epi32(_mm_add_epi16(carry, highProduct), 16);
  return _mm_or_si128(lowProduct, upper);
}

inline void storeInt(uint32_t* p, Int4 v) {
  _mm_storeu_si128(reinterpret_cast<__m128i*>(p), v);
}

#elif defined(STA_SIMD_NEON)

using Float4 = float32x4_t;
using Int4 = int32x4_t;
using Mask4 = uint32x4_t;

inline Float4 load(const float* p) {
  return vld1q_f32(p);
}

inline void store(float* p, Float4 v) {
  vst1q_f32(p, v);
}

inline Float4 set1(float v) {
  return vdupq_n_f32(v);
}

inline Int4 set1Int(int v) {
  return vdupq_n_s32(v);
}

inline Float4 add(Float4 a, Float4 b) {
  return vaddq_f32(a, b);
}

inline Float4 sub(Float4 a, Float4 b) {
  return vsubq_f32(a, b);
}

inline Float4 mul(Float4 a, Float4 b) {
  return vmulq_f32(a, b);
}

inline Float4 div(Float4 a, Float4 b) {
  return vdivq_f32(a, b);
}

// For non-NaN inputs only.
inline Float4 max(Float4 a, Float4 b) {
  return vmaxq_f32(a, b);
}

inline Float4 min(Float4 a, Float4 b) {
  return vminq_f32(a, b);
}

inline Mask4 greater(Float4 a, Float4 b) {
  return vcgtq_f32(a, b);
}

inline Mask4 equal(Float4 a, Float4 b) {
  return vceqq_f32(a, b);
}

inline Mask4 maskOr(Mask4 a, Mask4 b) {
  return vorrq_u32(a, b);
}

inline Float4 select(Mask4 mask, Float4 a, Float4 b) {
  return vbslq_f32(mask, a, b);
}

inline Int4 maskToInt(Mask4 mask) {
  return vreinterpretq_s32_u32(mask);
}

inline Int4 truncToInt(Float4 v) {
  return vcvtq_s32_f32(v);
}

inline Float4 toFloat(Int4 v) {
  return vcvtq_f32_s32(v);
}

inline Int4 bitsOf(Float4 v) {
  return vreinterpretq_s32_f32(v);
}

inline Float4 fromBits(Int4 v) {
  return vreinterpretq_f32_s32(v);
}

inline Int4 addInt(Int4 a, Int4 b) {
  return vaddq_s32(a, b);
}

inline Int4 subInt(Int4 a, Int4 b) {
  return vsubq_s32(a, b);
}

inline Int4 andInt(Int4 a, Int4 b) {
  return vandq_s32(a, b);
}

inline Int4 orInt(Int4 a, Int4 b) {
  return vorrq_s32(a, b);
}

template <int Bits>
inline Int4 shiftRight(Int4 v) {
  return vreinterpretq_s32_u32(vshrq_n_u32(vreinterpretq_u32_s32(v), Bits));
}

template <int Bits>
inline Int4 shiftLeft(Int4 v) {
  return vshlq_n_s32(v, Bits);
}

inline Int4 bytesToInt4(uint32_t packed) {
  const uint8x8_t bytes = vreinterpret_u8_u32(vdup_n_u32(packed));
  const uint16x4_t wide16 = vget_low_u16(vmovl_u8(bytes));
  return vreinterpretq_s32_u32(vmovl_u16(wide16));
}

inline Int4 mulWeight(Int4 values, uint32_t weight) {
  return vreinterpretq_s32_u32(vmulq_n_u32(vreinterpretq_u32_s32(values), weight));
}

inline void storeInt(uint32_t* p, Int4 v) {
  vst1q_u32(p, vreinterpretq_u32_s32(v));
}

#else  // plain C++, one lane at a time

struct Float4 {
  float lane[kLanes];
};

struct Int4 {
  int32_t lane[kLanes];
};

using Mask4 = Int4;  // -1 or 0 per lane

#define STA_SIMD_LANES(expr)         \
  for (int i = 0; i < kLanes; ++i) { \
    result.lane[i] = (expr);         \
  }

inline Float4 load(const float* p) {
  Float4 result;
  std::memcpy(result.lane, p, sizeof(result.lane));
  return result;
}

inline void store(float* p, Float4 v) {
  std::memcpy(p, v.lane, sizeof(v.lane));
}

inline Float4 set1(float v) {
  Float4 result;
  STA_SIMD_LANES(v)
  return result;
}

inline Int4 set1Int(int v) {
  Int4 result;
  STA_SIMD_LANES(v)
  return result;
}

inline Float4 add(Float4 a, Float4 b) {
  Float4 result;
  STA_SIMD_LANES(a.lane[i] + b.lane[i])
  return result;
}

inline Float4 sub(Float4 a, Float4 b) {
  Float4 result;
  STA_SIMD_LANES(a.lane[i] - b.lane[i])
  return result;
}

inline Float4 mul(Float4 a, Float4 b) {
  Float4 result;
  STA_SIMD_LANES(a.lane[i] * b.lane[i])
  return result;
}

inline Float4 div(Float4 a, Float4 b) {
  Float4 result;
  STA_SIMD_LANES(a.lane[i] / b.lane[i])
  return result;
}

inline Float4 max(Float4 a, Float4 b) {
  Float4 result;
  STA_SIMD_LANES(a.lane[i] > b.lane[i] ? a.lane[i] : b.lane[i])
  return result;
}

inline Float4 min(Float4 a, Float4 b) {
  Float4 result;
  STA_SIMD_LANES(a.lane[i] < b.lane[i] ? a.lane[i] : b.lane[i])
  return result;
}

inline Mask4 greater(Float4 a, Float4 b) {
  Mask4 result;
  STA_SIMD_LANES(a.lane[i] > b.lane[i] ? -1 : 0)
  return result;
}

inline Mask4 equal(Float4 a, Float4 b) {
  Mask4 result;
  STA_SIMD_LANES(a.lane[i] == b.lane[i] ? -1 : 0)
  return result;
}

inline Mask4 maskOr(Mask4 a, Mask4 b) {
  Mask4 result;
  STA_SIMD_LANES(a.lane[i] | b.lane[i])
  return result;
}

inline Float4 select(Mask4 mask, Float4 a, Float4 b) {
  Float4 result;
  STA_SIMD_LANES(mask.lane[i] ? a.lane[i] : b.lane[i])
  return result;
}

inline Int4 maskToInt(Mask4 mask) {
  return mask;
}

inline Int4 truncToInt(Float4 v) {
  Int4 result;
  STA_SIMD_LANES(static_cast<int32_t>(v.lane[i]))
  return result;
}

inline Float4 toFloat(Int4 v) {
  Float4 result;
  STA_SIMD_LANES(static_cast<float>(v.lane[i]))
  return result;
}

inline Int4 bitsOf(Float4 v) {
  Int4 result;
  std::memcpy(result.lane, v.lane, sizeof(result.lane));
  return result;
}

inline Float4 fromBits(Int4 v) {
  Float4 result;
  std::memcpy(result.lane, v.lane, sizeof(result.lane));
  return result;
}

inline Int4 addInt(Int4 a, Int4 b) {
  Int4 result;
  STA_SIMD_LANES(static_cast<int32_t>(static_cast<uint32_t>(a.lane[i]) + static_cast<uint32_t>(b.lane[i])))
  return result;
}

inline Int4 subInt(Int4 a, Int4 b) {
  Int4 result;
  STA_SIMD_LANES(static_cast<int32_t>(static_cast<uint32_t>(a.lane[i]) - static_cast<uint32_t>(b.lane[i])))
  return result;
}

inline Int4 andInt(Int4 a, Int4 b) {
  Int4 result;
  STA_SIMD_LANES(a.lane[i] & b.lane[i])
  return result;
}

inline Int4 orInt(Int4 a, Int4 b) {
  Int4 result;
  STA_SIMD_LANES(a.lane[i] | b.lane[i])
  return result;
}

template <int Bits>
inline Int4 shiftRight(Int4 v) {
  Int4 result;
  STA_SIMD_LANES(static_cast<int32_t>(static_cast<uint32_t>(v.lane[i]) >> Bits))
  return result;
}

template <int Bits>
inline Int4 shiftLeft(Int4 v) {
  Int4 result;
  STA_SIMD_LANES(static_cast<int32_t>(static_cast<uint32_t>(v.lane[i]) << Bits))
  return result;
}

inline Int4 bytesToInt4(uint32_t packed) {
  Int4 result;
  STA_SIMD_LANES(static_cast<int32_t>((packed >> (8 * i)) & 0xFF))
  return result;
}

inline Int4 mulWeight(Int4 values, uint32_t weight) {
  Int4 result;
  STA_SIMD_LANES(static_cast<int32_t>(static_cast<uint32_t>(values.lane[i]) * weight))
  return result;
}

inline void storeInt(uint32_t* p, Int4 v) {
  for (int i = 0; i < kLanes; ++i) {
    p[i] = static_cast<uint32_t>(v.lane[i]);
  }
}

#undef STA_SIMD_LANES

#endif

}  // namespace simd
}  // namespace imageproc

#endif
