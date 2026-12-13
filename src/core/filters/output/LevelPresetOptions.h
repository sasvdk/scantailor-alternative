// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QDomDocument>
#include <QDomElement>
#include <QImage>
#include <array>

namespace output {
// Experimental Level presets: a "lightened" look made in Photoshop in two steps.
//  1. Levels, right (white) slider moved in by `lighten` (input white = 255 - lighten).
//  2. Auto Contrast, then the middle slider moved left by `midtones`.
// Colour and grayscale output only; pure black and white output is left alone.
// Then, optionally, Darken ink: shadows pulled towards black, paper and light tones untouched.
struct LevelPresetOptions {
  bool enabled = false;
  int lighten = 60;  // 0..100: input white point 255 - lighten.
  bool autoContrast = true;
  int midtones = 75;  // 0..100: midtone handle moved left from 128 by this much.
  int darkenInk = 0;  // 0..100: strength of the shadow curve after the levels.
  static constexpr int version = 1;

  LevelPresetOptions() = default;
  explicit LevelPresetOptions(const QDomElement& el);
  // Written only when enabled, so projects without Level presets are unchanged.
  void appendXml(QDomDocument& doc, QDomElement& parent) const;
  bool operator==(const LevelPresetOptions& o) const {
    return enabled == o.enabled
           && (!enabled
               || (lighten == o.lighten && autoContrast == o.autoContrast && midtones == o.midtones
                   && darkenInk == o.darkenInk));
  }
  bool operator!=(const LevelPresetOptions& o) const { return !(*this == o); }
};

namespace levels {
// One Photoshop Levels step: input black, input white and gamma, rounded to 8 bits.
std::array<unsigned char, 256> lut(int black, int white, double gamma);
// Gamma for the middle slider moved left by `amount` from 128 (amount 75 gives 2.27).
double midtoneGamma(int amount);
// Auto Contrast as Photoshop does it: one black and white point for all channels, from a
// histogram of every channel's values with 0.15% clipped at each end. A page with too
// little contrast to measure (a blank page) gets the black point of a typical text page.
struct AutoRange {
  int black = 0;
  int white = 255;
  bool fallback = false;
};
AutoRange autoContrastRange(const std::array<qint64, 256>& histogram);
inline constexpr int fallbackBlack = 50;
// The full mapping for one page: step 1, then Auto Contrast measured on the step 1 result,
// then the midtones. `range` reports what Auto Contrast found.
std::array<unsigned char, 256> pageLut(const QImage& image,
                                       const LevelPresetOptions& options,
                                       AutoRange* range = nullptr);
// Applies a mapping to every colour channel (or the gray values). Black and white images are
// returned unchanged.
QImage apply(const QImage& image, const std::array<unsigned char, 256>& lut);
// Darken ink: each pixel's brightness L (below inkKnee) becomes L - s * L * (1 - L / inkKnee)^2,
// s = amount / 100, with the colour scaled by the same factor so the ink keeps its hue. Pixels
// at or above inkKnee (paper and light tones) are not changed. Black and white images are
// returned unchanged.
inline constexpr int inkKnee = 192;
QImage darkenInk(const QImage& image, int amount);
// The whole Level presets step for one page (levels, then Darken ink).
QImage applyPage(const QImage& image, const std::array<unsigned char, 256>& lut, const LevelPresetOptions& options);
}  // namespace levels
}  // namespace output
