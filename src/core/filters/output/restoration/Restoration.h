// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Constants.h>
#include <functional>
#include <opencv2/core.hpp>
#include <string>
#include <vector>

namespace restoration {
// RGB byte order throughout. References never enter the restoration algorithm.
struct Options {
  std::vector<cv::Point2f> sourceBoundary;  // Original scan footprint in final output coordinates.
  cv::Rect contextContent;                  // Guide envelope validated by layout, margins and peers.
  float pixelsPerMm = 300.f / static_cast<float>(constants::INCH2MM);
  bool diagnostics = true;  // False skips retained masks and overlay rendering; pixels are unchanged.
  float hueLightness = 1.f, autoClipPercent = .1f;
  float shadows = .35f, shadowWidth = .5f, shadowRadius = 30.f;
  float midtoneContrast = .72f, colorCorrection = .16f, tonalClipPercent = .01f;
  float tolerance = 20.f, blurRadius = .3f, blurFade = .31f;
  bool paperCleanup = true, grayscaleAuto = true;
  float grayscalePaperPercentile = 20.f, grayscaleContrast = .35f;
  bool marginCleanup = true, preserveMarginMarks = true, interiorCleanup = true;
  float marginBandFraction = .12f, marginPaddingFraction = .008f;
  int marginKeepArea = 16, contract = 1;
  float interiorTolerance = 40.f, interiorDensityLimit = .35f;
};
struct Result {
  cv::Mat gray, paperMask, marginMask, interiorMask, overlay;
  bool neutral = false, marginAccepted = false;
  cv::Rect contentBox;
  std::vector<std::string> warnings;
};
// Called between stages and long row operations. May throw the caller's
// cancellation exception. Input remains unmodified, including on cancellation.
using CheckCancel = std::function<void()>;
// x = x * (1 - fade) + GaussianBlur(x, radius) * fade for a float image, in place. Same pixels as
// the two whole-image OpenCV calls, computed in parallel row bands.
void blendWithGaussianBlur(cv::Mat& x, float radius, float fade, const CheckCancel& cancel = {});
Result process(const cv::Mat& rgb,
               const Options& options = {},
               CheckCancel cancel = {},
               std::function<void(const char*, double)> observeStage = {});
}  // namespace restoration
