// SPDX-License-Identifier: GPL-3.0-or-later
// restoration::blendWithGaussianBlur must give the same bits as the two whole-image OpenCV calls it
// replaced, for any image size and any number of OpenCV threads.
#include <cstring>
#include <iostream>
#include <opencv2/core/utility.hpp>
#include <opencv2/imgproc.hpp>
#include <random>
#include "filters/output/restoration/Restoration.h"

namespace {
cv::Mat randomFloatImage(int rows, int cols, std::mt19937& rng) {
  cv::Mat image(rows, cols, CV_32FC3);
  std::uniform_real_distribution<float> unit(0.f, 1.f);
  for (int y = 0; y < rows; ++y) {
    auto* pixel = image.ptr<cv::Vec3f>(y);
    for (int x = 0; x < cols; ++x)
      pixel[x] = cv::Vec3f(unit(rng), unit(rng), unit(rng));
  }
  return image;
}

bool sameBits(const cv::Mat& a, const cv::Mat& b) {
  if (a.size() != b.size() || a.type() != b.type())
    return false;
  for (int y = 0; y < a.rows; ++y)
    if (std::memcmp(a.ptr(y), b.ptr(y), a.cols * a.elemSize()) != 0)
      return false;
  return true;
}

int failures = 0;

void check(int rows, int cols, float radius, float fade, int threads, std::mt19937& rng) {
  cv::setNumThreads(threads);
  const cv::Mat original = randomFloatImage(rows, cols, rng);
  // The code that process() contained before the banded version.
  cv::Mat expected = original.clone();
  cv::Mat blurred;
  cv::GaussianBlur(expected, blurred, {}, radius);
  expected = expected * (1 - fade) + blurred * fade;
  cv::Mat actual = original.clone();
  restoration::blendWithGaussianBlur(actual, radius, fade);
  if (!sameBits(expected, actual)) {
    std::cerr << "FAIL " << rows << "x" << cols << " radius " << radius << " fade " << fade << " threads " << threads
              << "\n";
    ++failures;
  }
}
}  // namespace

int main() {
  std::mt19937 rng(20261212);
  const int sizes[][2]
      = {{1, 1}, {2, 3}, {5, 7}, {127, 129}, {128, 33}, {129, 1001}, {300, 1971}, {777, 555}, {1500, 1000}};
  for (const auto& size : sizes)
    for (const int threads : {1, 4, -1})
      for (const float radius : {.3f, 1.f, 2.5f})
        check(size[0], size[1], radius, radius == .3f ? .31f : .6f, threads, rng);
  if (failures) {
    std::cerr << failures << " banded blur checks failed\n";
    return 1;
  }
  std::cout << "banded blur checks: ok\n";
  return 0;
}
