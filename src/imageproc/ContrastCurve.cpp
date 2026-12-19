// Copyright (C) 2026  ScanTailor Alternative contributors
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "ContrastCurve.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include "Simd.h"

// The kernels must not be fused into multiply-adds: fused and separate rounding give different bits, and the
// variants must agree. GCC and Clang also get -ffp-contract=off for this file from CMake; MSVC gets the pragma
// here (it does not contract on x64 without /arch:AVX2, but ARM64 does).
#if defined(_MSC_VER) && !defined(__clang__)
#pragma fp_contract(off)
#elif defined(__clang__)
#pragma clang fp contract(off)
#endif

namespace imageproc {

namespace {

const float kSmallestNormal = 1.17549435e-38f;  // 2^-126
const float kSqrt2 = 1.41421356237309505f;
const float kTwoLog2E = 2.8853900817779268f;  // 2 / ln 2
// 1/3 .. 1/11: the series of atanh(s) / s in s^2.
const float kLogCoef[5] = {1.0f / 3, 1.0f / 5, 1.0f / 7, 1.0f / 9, 1.0f / 11};
// (ln 2)^k / k! for k = 1..7: Taylor series of 2^f on [-0.5, 0.5], error 5e-9.
const float kExpCoef[7]
    = {0.6931471805599453f,    0.2402265069591007f,     0.055504108664821576f,  0.009618129107628477f,
       0.0013333558146428441f, 0.00015403530393381606f, 1.5252733804059838e-05f};
const float kExponentLimit = 126.0f;  // keeps the scale factor a normal float
const float kMinDenominator = 1e-8f;
const int kMantissaMask = 0x007FFFFF;
const int kOneBits = 0x3F800000;

float bitsToFloat(int32_t bits) {
  float value;
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

int32_t floatToBits(float value) {
  int32_t bits;
  std::memcpy(&bits, &value, sizeof(bits));
  return bits;
}

// ---- plain C++ form: the reference for the vector bodies ----

float log2Plain(float x) {
  x = x > kSmallestNormal ? x : kSmallestNormal;
  const int32_t bits = floatToBits(x);
  int exponent = static_cast<int>(static_cast<uint32_t>(bits) >> 23) - 127;
  float mantissa = bitsToFloat((bits & kMantissaMask) | kOneBits);  // [1, 2)
  if (mantissa > kSqrt2) {
    mantissa = mantissa * 0.5f;
    exponent += 1;
  }
  const float s = (mantissa - 1.0f) / (mantissa + 1.0f);
  const float s2 = s * s;
  float poly = kLogCoef[4];
  for (int i = 3; i >= 0; --i) {
    poly = poly * s2 + kLogCoef[i];
  }
  poly = poly * s2 + 1.0f;
  return static_cast<float>(exponent) + (s * poly) * kTwoLog2E;
}

float exp2Plain(float y) {
  y = y > -kExponentLimit ? y : -kExponentLimit;
  y = y < kExponentLimit ? y : kExponentLimit;
  const float shifted = y + 0.5f;
  const int32_t truncated = static_cast<int32_t>(shifted);
  const int32_t floored = static_cast<float>(truncated) > shifted ? truncated - 1 : truncated;
  const float f = y - static_cast<float>(floored);
  float poly = kExpCoef[6];
  for (int i = 5; i >= 0; --i) {
    poly = poly * f + kExpCoef[i];
  }
  poly = poly * f + 1.0f;
  const float scale = bitsToFloat(static_cast<int32_t>(static_cast<uint32_t>(floored + 127) << 23));
  return poly * scale;
}

float powPlain(float x, float power) {
  return exp2Plain(power * log2Plain(x));
}

float curvePlain(float x, float power) {
  const float high = powPlain(x, power);
  const float low = powPlain(1.0f - x, power);
  const float sum = high + low;
  const float ratio = high / (sum > kMinDenominator ? sum : kMinDenominator);
  return (x == 0.0f || x == 1.0f) ? x : ratio;
}

// ---- vector form: the same operations on four lanes ----

using simd::Float4;
using simd::Int4;

Float4 log2Vector(Float4 x) {
  using namespace simd;
  x = max(x, set1(kSmallestNormal));
  const Int4 bits = bitsOf(x);
  Int4 exponent = subInt(shiftRight<23>(bits), set1Int(127));
  Float4 mantissa = fromBits(orInt(andInt(bits, set1Int(kMantissaMask)), set1Int(kOneBits)));
  const Mask4 big = greater(mantissa, set1(kSqrt2));
  mantissa = select(big, mul(mantissa, set1(0.5f)), mantissa);
  exponent = subInt(exponent, maskToInt(big));  // the mask is -1 where set
  const Float4 s = div(sub(mantissa, set1(1.0f)), add(mantissa, set1(1.0f)));
  const Float4 s2 = mul(s, s);
  Float4 poly = set1(kLogCoef[4]);
  for (int i = 3; i >= 0; --i) {
    poly = add(mul(poly, s2), set1(kLogCoef[i]));
  }
  poly = add(mul(poly, s2), set1(1.0f));
  return add(toFloat(exponent), mul(mul(s, poly), set1(kTwoLog2E)));
}

Float4 exp2Vector(Float4 y) {
  using namespace simd;
  y = max(y, set1(-kExponentLimit));
  y = min(y, set1(kExponentLimit));
  const Float4 shifted = add(y, set1(0.5f));
  const Int4 truncated = truncToInt(shifted);
  const Mask4 tooHigh = greater(toFloat(truncated), shifted);
  const Int4 floored = addInt(truncated, maskToInt(tooHigh));  // minus one where the mask is set
  const Float4 f = sub(y, toFloat(floored));
  Float4 poly = set1(kExpCoef[6]);
  for (int i = 5; i >= 0; --i) {
    poly = add(mul(poly, f), set1(kExpCoef[i]));
  }
  poly = add(mul(poly, f), set1(1.0f));
  const Float4 scale = fromBits(shiftLeft<23>(addInt(floored, set1Int(127))));
  return mul(poly, scale);
}

Float4 powVector(Float4 x, Float4 power) {
  return exp2Vector(simd::mul(power, log2Vector(x)));
}

Float4 curveVector(Float4 x, Float4 power) {
  using namespace simd;
  const Float4 high = powVector(x, power);
  const Float4 low = powVector(sub(set1(1.0f), x), power);
  const Float4 sum = add(high, low);
  const Float4 ratio = div(high, max(sum, set1(kMinDenominator)));
  const Mask4 isEnd = maskOr(equal(x, set1(0.0f)), equal(x, set1(1.0f)));
  return select(isEnd, x, ratio);
}

// Runs a four-lane function over a row. The last 1-3 values go through a padded copy so that no lane reads or
// writes outside the row; the padding value is harmless to both kernels.
template <typename VectorFunction>
void runRow(const float* in, float* out, int count, float power, VectorFunction function) {
  const Float4 powerVector = simd::set1(power);
  int i = 0;
  for (; i + simd::kLanes <= count; i += simd::kLanes) {
    simd::store(out + i, function(simd::load(in + i), powerVector));
  }
  if (i < count) {
    float padded[simd::kLanes] = {0.5f, 0.5f, 0.5f, 0.5f};
    std::copy(in + i, in + count, padded);
    simd::store(padded, function(simd::load(padded), powerVector));
    std::copy(padded, padded + (count - i), out + i);
  }
}

}  // namespace

void powRow(const float* in, float* out, int count, float power) {
  runRow(in, out, count, power, powVector);
}

void powRowPlain(const float* in, float* out, int count, float power) {
  for (int i = 0; i < count; ++i) {
    out[i] = powPlain(in[i], power);
  }
}

void contrastCurveRow(const float* in, float* out, int count, float power) {
  runRow(in, out, count, power, curveVector);
}

void contrastCurveRowPlain(const float* in, float* out, int count, float power) {
  for (int i = 0; i < count; ++i) {
    out[i] = curvePlain(in[i], power);
  }
}

}  // namespace imageproc
