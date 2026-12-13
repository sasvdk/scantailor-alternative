// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ColorParams.h"
namespace output {
enum class ApplyScope { Mode, Paper, Background, Filling, Preparation, Threshold, Color, Picture, Levels };
inline ColorParams scopedColorParams(ColorParams target, const ColorParams& source, ApplyScope scope) {
  auto common = target.colorCommonOptions();
  const auto src = source.colorCommonOptions();
  auto bw = target.blackWhiteOptions();
  const auto sbw = source.blackWhiteOptions();
  switch (scope) {
    case ApplyScope::Mode:
      target.setColorMode(source.colorMode());
      break;
    case ApplyScope::Paper:
      common.setPaperRestoration(src.paperRestoration());
      break;
    case ApplyScope::Background: {
      auto t = common.paperTexture();
      t.enabled = src.paperTexture().enabled && !src.paperTexture().skip;
      t.skip = false;
      t.opacity = src.paperTexture().opacity;
      common.setPaperTexture(t);
      break;
    }
    case ApplyScope::Filling:
      common.setFillOffcut(src.fillOffcut());
      common.setFillOffcutFromPaper(src.fillOffcutFromPaper());
      common.setFillOutsidePageBox(src.fillOutsidePageBox());
      common.setFillMargins(src.fillMargins());
      common.setFillingColor(src.getFillingColor());
      break;
    case ApplyScope::Preparation:
      common.setNormalizeIllumination(src.normalizeIllumination());
      bw.setNormalizeIllumination(sbw.normalizeIllumination());
      bw.setSavitzkyGolaySmoothingEnabled(sbw.isSavitzkyGolaySmoothingEnabled());
      bw.setMorphologicalSmoothingEnabled(sbw.isMorphologicalSmoothingEnabled());
      break;
    case ApplyScope::Threshold:
      bw.setBinarizationMethod(sbw.getBinarizationMethod());
      bw.setThresholdAdjustment(sbw.thresholdAdjustment());
      bw.setWindowSize(sbw.getWindowSize());
      bw.setSauvolaCoef(sbw.getSauvolaCoef());
      bw.setWolfCoef(sbw.getWolfCoef());
      bw.setWolfLowerBound(sbw.getWolfLowerBound());
      bw.setWolfUpperBound(sbw.getWolfUpperBound());
      break;
    case ApplyScope::Color:
      common.setWienerCoef(src.wienerCoef());
      common.setWienerWindowSize(src.wienerWindowSize());
      common.setPosterizationOptions(src.getPosterizationOptions());
      bw.setColorSegmenterOptions(sbw.getColorSegmenterOptions());
      break;
    case ApplyScope::Picture:
      break;
    case ApplyScope::Levels:
      common.setLevelPresets(src.levelPresets());
      break;
  }
  target.setColorCommonOptions(common);
  target.setBlackWhiteOptions(bw);
  return target;
}
}  // namespace output
