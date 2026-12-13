// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdlib>
#include <algorithm>
namespace output {
// Each step applies exactly half the previous Levels pixel change (rounded).
// White-point adjustment remains a separate final operation.
inline std::array<unsigned char, 256> grayscaleToneLut(int steps, int whitePoint = 255) {
  std::array<unsigned char, 256> lut{};
  whitePoint = std::clamp(whitePoint, 1, 255);
  steps = std::clamp(steps, -10, 10);
  for (int i = 0; i < 256; ++i) {
    int v = i;
    for (int n = 0; n < std::abs(steps); ++n) {
      const int full = std::clamp(((v - (steps > 0 ? 60 : 0)) * 255 + 97) / 195, 0, 255);
      v = (v + full + 1) / 2;
    }
    lut[i] = static_cast<unsigned char>(std::min(255, (v * 255 + whitePoint / 2) / whitePoint));
  }
  return lut;
}
}  // namespace output
