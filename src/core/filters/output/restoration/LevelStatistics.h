// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

// Exact order statistics of the three channels of a float RGB image, for the percentile stretch of
// the restoration levels. Nothing here depends on OpenCV, so a unit test can run it on plain arrays.
//
// The values are what std::nth_element would select. They come from two counting passes over sortable
// 32-bit keys of the floats (16 high bits, then 16 low bits inside the bins that hold the wanted
// ranks). Counts are integers, so splitting the rows into stripes that are counted in parallel and
// then added up gives exactly the same numbers as one serial pass.
namespace restoration {
namespace stats {
// Order of the keys is the order of the floats; the sign bit is flipped for positives and all bits for
// negatives.
inline uint32_t sortKey(float value) {
  uint32_t bits;
  std::memcpy(&bits, &value, 4);
  return (bits & 0x80000000u) ? ~bits : (bits | 0x80000000u);
}

inline float fromKey(uint32_t key) {
  const uint32_t bits = (key & 0x80000000u) ? (key & 0x7fffffffu) : ~key;
  float value;
  std::memcpy(&value, &bits, 4);
  return value;
}

// Interleaved RGB floats; strideFloats is the distance between rows in floats.
struct FloatRgbView {
  const float* data = nullptr;
  int rows = 0;
  int cols = 0;
  std::ptrdiff_t strideFloats = 0;

  const float* row(int y) const { return data + y * strideFloats; }
};

struct OrderStatistics {
  // True when every pixel has equal red, green and blue; then only channel 0 is computed.
  bool neutral = true;
  int channels = 1;
  // values[channel][i] is the value at ranks[i] (0-based, ascending) of that channel.
  std::array<std::vector<float>, 3> values;
};

namespace detail {
constexpr int kBinCount = 65536;
constexpr int kBlockRows = 256;

struct Stripe {
  std::array<std::vector<uint32_t>, 3> high;
  // Low-bit counts per channel and per target bin of that channel.
  std::array<std::vector<std::vector<uint32_t>>, 3> low;
  // Some pixel so far has different bits in its three channels; until then the green and blue
  // counts equal the red counts and are not kept.
  bool channelsDiffer = false;
  // Some pixel so far has unequal float values in its channels (NaN counts as unequal).
  bool notNeutral = false;
};

struct Target {
  size_t rank = 0;
  uint32_t bin = 0;
  size_t inBin = 0;
};

inline void countHighRows(const FloatRgbView& image, int firstRow, int endRow, Stripe& stripe) {
  for (int y = firstRow; y < endRow; ++y) {
    const float* pixels = image.row(y);
    uint32_t* red = stripe.high[0].data();
    if (!stripe.channelsDiffer) {
      uint32_t bitsDiffer = 0;
      bool valuesDiffer = false;
      for (int x = 0; x < image.cols; ++x) {
        const float* pixel = pixels + 3 * x;
        uint32_t bits[3];
        std::memcpy(bits, pixel, 12);
        bitsDiffer |= (bits[0] ^ bits[1]) | (bits[1] ^ bits[2]);
        valuesDiffer |= (pixel[0] != pixel[1]) | (pixel[1] != pixel[2]);
      }
      stripe.notNeutral |= valuesDiffer;
      if (bitsDiffer == 0) {
        for (int x = 0; x < image.cols; ++x)
          ++red[sortKey(pixels[3 * x]) >> 16];
        continue;
      }
      // The rows so far had identical channels, so the other two start as copies of red.
      stripe.channelsDiffer = true;
      stripe.high[1] = stripe.high[0];
      stripe.high[2] = stripe.high[0];
    }
    uint32_t* green = stripe.high[1].data();
    uint32_t* blue = stripe.high[2].data();
    for (int x = 0; x < image.cols; ++x) {
      const float* pixel = pixels + 3 * x;
      ++red[sortKey(pixel[0]) >> 16];
      ++green[sortKey(pixel[1]) >> 16];
      ++blue[sortKey(pixel[2]) >> 16];
      stripe.notNeutral |= (pixel[0] != pixel[1]) | (pixel[1] != pixel[2]);
    }
  }
}

inline void countLowRows(const FloatRgbView& image,
                         int firstRow,
                         int endRow,
                         int channels,
                         const std::array<std::vector<uint32_t>, 3>& targetBins,
                         Stripe& stripe) {
  for (int y = firstRow; y < endRow; ++y) {
    const float* pixels = image.row(y);
    for (int channel = 0; channel < channels; ++channel) {
      const std::vector<uint32_t>& bins = targetBins[channel];
      auto& counts = stripe.low[channel];
      for (int x = 0; x < image.cols; ++x) {
        const uint32_t key = sortKey(pixels[3 * x + channel]);
        const uint32_t bin = key >> 16;
        for (size_t j = 0; j < bins.size(); ++j) {
          if (bins[j] == bin) {
            ++counts[j][key & 0xffffu];
            break;
          }
        }
      }
    }
  }
}

// Row range of stripe s when n stripes share rows [first, end).
inline int stripeStart(int first, int end, int stripes, int s) {
  return first + static_cast<int>((static_cast<int64_t>(end - first) * s) / stripes);
}

inline std::vector<Target> findTargets(const std::vector<uint32_t>& high, const std::vector<size_t>& ranks) {
  std::vector<Target> targets;
  for (const size_t rank : ranks) {
    size_t sum = 0;
    uint32_t bin = 0;
    for (; bin < kBinCount; ++bin) {
      if (sum + high[bin] > rank)
        break;
      sum += high[bin];
    }
    targets.push_back({rank, bin, rank - sum});
  }
  return targets;
}

inline std::vector<uint32_t> distinctBins(const std::vector<Target>& targets) {
  std::vector<uint32_t> bins;
  for (const Target& target : targets) {
    if (std::find(bins.begin(), bins.end(), target.bin) == bins.end())
      bins.push_back(target.bin);
  }
  return bins;
}
}  // namespace detail

// ranks: 0-based positions in ascending order. stripes: how many row ranges are counted at the same
// time. runner(count, body) must call body(0) .. body(count - 1), in any order and on any threads.
// cancel() is called between blocks of rows and may throw.
template <class Runner, class Cancel>
OrderStatistics channelOrderStatistics(const FloatRgbView& image,
                                       const std::vector<size_t>& ranks,
                                       int stripeCount,
                                       Runner runner,
                                       Cancel cancel) {
  using namespace detail;
  const int stripes = std::max(1, stripeCount);
  std::vector<Stripe> parts(stripes);
  for (Stripe& stripe : parts) {
    for (auto& counts : stripe.high)
      counts.assign(kBinCount, 0);
    // High counts of green and blue stay empty until the stripe sees a pixel whose channels differ.
    stripe.high[1].clear();
    stripe.high[2].clear();
  }
  for (int y0 = 0; y0 < image.rows; y0 += kBlockRows) {
    cancel();
    const int y1 = std::min(image.rows, y0 + kBlockRows);
    runner(stripes, [&](int s) {
      countHighRows(image, stripeStart(y0, y1, stripes, s), stripeStart(y0, y1, stripes, s + 1), parts[s]);
    });
  }

  OrderStatistics result;
  for (const Stripe& stripe : parts)
    result.neutral = result.neutral && !stripe.notNeutral;
  result.channels = result.neutral ? 1 : 3;

  std::array<std::vector<uint32_t>, 3> high;
  for (int channel = 0; channel < result.channels; ++channel) {
    high[channel].assign(kBinCount, 0);
    for (const Stripe& stripe : parts) {
      // A stripe whose pixels never differed in bits has equal counts in every channel.
      const std::vector<uint32_t>& counts = stripe.channelsDiffer ? stripe.high[channel] : stripe.high[0];
      for (int bin = 0; bin < kBinCount; ++bin)
        high[channel][bin] += counts[bin];
    }
  }

  std::array<std::vector<Target>, 3> targets;
  std::array<std::vector<uint32_t>, 3> targetBins;
  for (int channel = 0; channel < result.channels; ++channel) {
    targets[channel] = findTargets(high[channel], ranks);
    targetBins[channel] = distinctBins(targets[channel]);
  }
  for (Stripe& stripe : parts) {
    for (int channel = 0; channel < result.channels; ++channel)
      stripe.low[channel].assign(targetBins[channel].size(), std::vector<uint32_t>(kBinCount, 0));
  }
  for (int y0 = 0; y0 < image.rows; y0 += kBlockRows) {
    cancel();
    const int y1 = std::min(image.rows, y0 + kBlockRows);
    runner(stripes, [&](int s) {
      countLowRows(image, stripeStart(y0, y1, stripes, s), stripeStart(y0, y1, stripes, s + 1), result.channels,
                   targetBins, parts[s]);
    });
  }

  for (int channel = 0; channel < result.channels; ++channel) {
    // Add the stripes up once per target bin; a stripe's counts are never read again after that.
    std::vector<std::vector<uint32_t>> low = std::move(parts[0].low[channel]);
    for (size_t s = 1; s < parts.size(); ++s) {
      for (size_t j = 0; j < low.size(); ++j) {
        for (int lowBits = 0; lowBits < kBinCount; ++lowBits)
          low[j][lowBits] += parts[s].low[channel][j][lowBits];
      }
    }
    for (const Target& target : targets[channel]) {
      const size_t j
          = std::find(targetBins[channel].begin(), targetBins[channel].end(), target.bin) - targetBins[channel].begin();
      size_t sum = 0;
      uint32_t lowBits = 0;
      for (; lowBits < kBinCount; ++lowBits) {
        if (sum + low[j][lowBits] > target.inBin)
          break;
        sum += low[j][lowBits];
      }
      result.values[channel].push_back(fromKey((target.bin << 16) | lowBits));
    }
  }
  return result;
}
}  // namespace stats
}  // namespace restoration
