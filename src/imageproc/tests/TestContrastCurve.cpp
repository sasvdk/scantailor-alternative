// Copyright (C) 2026  ScanTailor Alternative contributors
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include <ContrastCurve.h>

#include <algorithm>
#include <boost/test/unit_test.hpp>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <random>
#include <vector>

namespace {

const double kPowerBound = 1e-5;      // documented relative error of powRow for 0 < x < 1, 0 <= p <= 8
const double kUsedPowerBound = 3e-6;  // the same for 1 <= p <= 2 and results >= 1e-3, which is what restoration uses
const float kPowers[] = {0.0f, 0.5f, 1.0f, 1.1f, 1.35f, 1.5f, 2.0f, 2.7f, 3.0f, 4.0f, 5.5f, 8.0f};

std::vector<float> sampleInputs(int randomCount) {
  std::vector<float> inputs;
  // Every 8th float below 1 would be 500 M values; instead: all 2^-k scales with a sweep of mantissas, a dense grid
  // over [0, 1] and random bit patterns.
  for (int exponent = -100; exponent < 0; ++exponent) {
    for (int step = 0; step < 64; ++step) {
      inputs.push_back(std::ldexp(1.0f + step / 64.0f, exponent));
    }
  }
  for (int i = 1; i < 65536; ++i) {
    inputs.push_back(i / 65536.0f);
  }
  std::mt19937 generator(12345);
  std::uniform_int_distribution<uint32_t> bitsDistribution(0x00800000u, 0x3F7FFFFFu);  // normal floats below 1
  for (int i = 0; i < randomCount; ++i) {
    const uint32_t bits = bitsDistribution(generator);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    inputs.push_back(value);
  }
  // The values just below 1, down to the last 64 floats.
  float value = 1.0f;
  for (int i = 0; i < 64; ++i) {
    value = std::nextafter(value, 0.0f);
    inputs.push_back(value);
  }
  return inputs;
}

bool sameBits(const std::vector<float>& a, const std::vector<float>& b) {
  return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}

}  // namespace

BOOST_AUTO_TEST_SUITE(ContrastCurveTestSuite)

BOOST_AUTO_TEST_CASE(test_pow_error_against_std_pow) {
  const std::vector<float> inputs = sampleInputs(200000);
  std::vector<float> output(inputs.size());
  double worst = 0;
  double worstUsed = 0;
  for (const float power : kPowers) {
    imageproc::powRow(inputs.data(), output.data(), static_cast<int>(inputs.size()), power);
    for (size_t i = 0; i < inputs.size(); ++i) {
      const double expected = std::pow(static_cast<double>(inputs[i]), static_cast<double>(power));
      if (expected < 1e-30) {
        continue;  // below the range where the bound applies
      }
      const double error = std::fabs(output[i] - expected) / expected;
      worst = std::max(worst, error);
      if (power >= 1.0f && power <= 2.0f && expected >= 1e-3) {
        worstUsed = std::max(worstUsed, error);
      }
    }
  }
  BOOST_TEST_MESSAGE("worst relative error of powRow: " << worst);
  BOOST_TEST_MESSAGE("worst relative error for 1 <= p <= 2, result >= 1e-3: " << worstUsed);
  BOOST_CHECK_LT(worst, kPowerBound);
  BOOST_CHECK_LT(worstUsed, kUsedPowerBound);
}

BOOST_AUTO_TEST_CASE(test_pow_tiny_results_stay_finite_and_small) {
  const float inputs[] = {1e-30f, 1e-38f, 1.4e-45f, 0.0f};
  float output[4];
  imageproc::powRow(inputs, output, 4, 8.0f);
  for (const float value : output) {
    BOOST_CHECK(std::isfinite(value));
    BOOST_CHECK_GE(value, 0.0f);
    BOOST_CHECK_LT(value, 1e-30f);
  }
}

BOOST_AUTO_TEST_CASE(test_curve_error_against_double_reference) {
  const std::vector<float> inputs = sampleInputs(200000);
  std::vector<float> output(inputs.size());
  double worst = 0;
  for (const float power : kPowers) {
    imageproc::contrastCurveRow(inputs.data(), output.data(), static_cast<int>(inputs.size()), power);
    for (size_t i = 0; i < inputs.size(); ++i) {
      const double x = inputs[i];
      const double high = std::pow(x, static_cast<double>(power));
      const double low = std::pow(1.0 - x, static_cast<double>(power));
      const double expected = high / std::max(high + low, 1e-8);
      worst = std::max(worst, std::fabs(output[i] - expected));
    }
  }
  BOOST_TEST_MESSAGE("worst absolute error of contrastCurveRow: " << worst);
  BOOST_CHECK_LT(worst, 2e-6);  // far below one gray level (0.0039)
}

BOOST_AUTO_TEST_CASE(test_vector_and_plain_forms_have_the_same_bits) {
  const std::vector<float> inputs = sampleInputs(400000);
  for (const float power : kPowers) {
    // Row lengths that leave 0, 1, 2 and 3 values for the padded tail.
    for (const size_t length : {inputs.size(), inputs.size() - 1, inputs.size() - 2, inputs.size() - 3}) {
      std::vector<float> vector(length), plain(length);
      imageproc::contrastCurveRow(inputs.data(), vector.data(), static_cast<int>(length), power);
      imageproc::contrastCurveRowPlain(inputs.data(), plain.data(), static_cast<int>(length), power);
      BOOST_CHECK(sameBits(vector, plain));
      imageproc::powRow(inputs.data(), vector.data(), static_cast<int>(length), power);
      imageproc::powRowPlain(inputs.data(), plain.data(), static_cast<int>(length), power);
      BOOST_CHECK(sameBits(vector, plain));
    }
  }
}

BOOST_AUTO_TEST_CASE(test_curve_edge_inputs) {
  const float below1 = std::nextafter(1.0f, 0.0f);
  const float tiny = std::numeric_limits<float>::min();
  const float denormal = std::numeric_limits<float>::denorm_min();
  const std::vector<float> inputs = {0.0f, 1.0f, tiny, denormal, below1, 1.0f - 1e-6f, 0.5f, 1e-8f, 0.0f};
  for (const float power : kPowers) {
    std::vector<float> vector(inputs.size()), plain(inputs.size());
    imageproc::contrastCurveRow(inputs.data(), vector.data(), static_cast<int>(inputs.size()), power);
    imageproc::contrastCurveRowPlain(inputs.data(), plain.data(), static_cast<int>(inputs.size()), power);
    BOOST_CHECK(sameBits(vector, plain));
    BOOST_CHECK_EQUAL(vector[0], 0.0f);  // 0 and 1 are kept exactly
    BOOST_CHECK_EQUAL(vector[1], 1.0f);
    BOOST_CHECK_EQUAL(vector[8], 0.0f);
    for (const float value : vector) {
      BOOST_CHECK(std::isfinite(value));
      BOOST_CHECK(value >= 0.0f && value <= 1.0f);
    }
    BOOST_CHECK_SMALL(vector[6] - 0.5f, 1e-6f);  // the curve crosses the middle
  }
}

BOOST_AUTO_TEST_CASE(test_curve_is_monotonic_for_gray_levels) {
  // Rendering turns the curve into 8-bit levels; a lower input must never give a higher level.
  std::vector<float> inputs;
  for (int i = 0; i <= 4096; ++i) {
    inputs.push_back(i / 4096.0f);
  }
  std::vector<float> output(inputs.size());
  for (const float power : kPowers) {
    imageproc::contrastCurveRow(inputs.data(), output.data(), static_cast<int>(inputs.size()), power);
    for (size_t i = 1; i < output.size(); ++i) {
      BOOST_CHECK_GE(output[i] + 1e-6f, output[i - 1]);
    }
  }
}

BOOST_AUTO_TEST_SUITE_END()
