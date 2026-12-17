// SPDX-License-Identifier: GPL-3.0-or-later
// restoration::dilateBinaryEllipse must give the same bits as cv::dilate with OpenCV's ellipse: every
// radius textured fill can use, masks smaller than the kernel, runs touching every border, empty and
// full masks, a mask that is a view into a larger image, and masks that are not only 0 and 255.
#include <chrono>
#include <cstring>
#include <functional>
#include <iostream>
#include <opencv2/imgproc.hpp>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "filters/output/restoration/BinaryDilation.h"

namespace {
void require(bool ok, const std::string& why) {
  if (!ok)
    throw std::runtime_error(why);
}

cv::Mat reference(const cv::Mat& mask, int radius) {
  cv::Mat result;
  cv::dilate(mask, result, cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(2 * radius + 1, 2 * radius + 1)));
  return result;
}

bool sameBits(const cv::Mat& a, const cv::Mat& b) {
  if (a.size() != b.size() || a.type() != b.type())
    return false;
  for (int y = 0; y < a.rows; ++y) {
    if (std::memcmp(a.ptr(y), b.ptr(y), size_t(a.cols) * a.elemSize()) != 0)
      return false;
  }
  return true;
}

// Both ways give the same bits, so the equality alone cannot tell which way was taken: the
// decision is checked as well.
void compare(const cv::Mat& mask, int radius, const std::string& what, bool byRuns = true) {
  const std::string where = what + ", radius " + std::to_string(radius);
  require(restoration::dilatesBinaryEllipseByRuns(mask, radius) == byRuns,
          where + (byRuns ? ": went to cv::dilate instead of the run-based way" : ": was not left to cv::dilate"));
  require(sameBits(restoration::dilateBinaryEllipse(mask, radius), reference(mask, radius)),
          where + ": differs from cv::dilate");
}

cv::Mat randomMask(int rows, int cols, unsigned perThousand, std::mt19937& rng) {
  cv::Mat mask(rows, cols, CV_8UC1);
  for (int y = 0; y < rows; ++y) {
    uchar* row = mask.ptr<uchar>(y);
    for (int x = 0; x < cols; ++x)
      row[x] = rng() % 1000 < perThousand ? 255 : 0;
  }
  return mask;
}

void randomMasks(std::mt19937& rng) {
  int count = 0;
  for (int radius = 0; radius <= 120; radius += (radius < 60 ? 1 : 7)) {
    for (int trial = 0; trial < 3; ++trial) {
      const int rows = 1 + int(rng() % 260);
      const int cols = 1 + int(rng() % 260);
      cv::Mat mask = randomMask(rows, cols, 1 + unsigned(rng() % 60), rng);
      // Runs that touch each border in turn.
      mask.row(0).setTo(trial == 0 ? 255 : 0);
      mask.col(cols - 1).setTo(trial == 1 ? 255 : 0);
      mask.row(rows - 1).colRange(0, (cols + 1) / 2).setTo(trial == 2 ? 255 : 0);
      compare(mask, radius, "random mask " + std::to_string(rows) + "x" + std::to_string(cols));
      ++count;
    }
  }
  std::cout << "random masks: " << count << " identical" << std::endl;
}

void specialMasks(std::mt19937& rng) {
  for (int radius : {0, 1, 2, 7, 15, 30, 59}) {
    compare(cv::Mat::zeros(40, 50, CV_8UC1), radius, "empty mask");
    compare(cv::Mat(40, 50, CV_8UC1, cv::Scalar(255)), radius, "full mask");
    cv::Mat tiny = cv::Mat::zeros(3, 2, CV_8UC1);
    tiny.at<uchar>(1, 0) = 255;
    compare(tiny, radius, "mask smaller than the kernel");
    cv::Mat frame(120, 90, CV_8UC1, cv::Scalar(255));
    frame(cv::Rect(9, 11, 70, 95)).setTo(0);
    compare(frame, radius, "frame mask");
  }
  // Rows with padding at their end, as TextureSampling passes a QImage's bits.
  std::vector<uchar> padded(size_t(173) * 216, 0);
  cv::Mat paddedRows(173, 211, CV_8UC1, padded.data(), 216);
  randomMask(173, 211, 20, rng).copyTo(paddedRows);
  for (int y = 0; y < 173; ++y)
    std::memset(padded.data() + size_t(y) * 216 + 211, 255, 5);  // padding that must not count
  compare(paddedRows, 15, "mask with padded rows");
  // A view into a larger image: cv::dilate reads the pixels around the view.
  cv::Mat large = randomMask(300, 400, 20, rng);
  compare(large(cv::Rect(37, 21, 211, 173)), 15, "view into a larger mask", false);
  std::cout << "special masks: identical" << std::endl;
}

// A page-sized mask with padded rows, as textured fill passes it, takes the run-based way. The
// times are only printed: how much faster that is depends on the OpenCV build (Homebrew's on a
// Mac was only 3.7 times slower, the Windows build 45 times).
void fastPathTaken(std::mt19937& rng) {
  const int rows = 2907;
  const int cols = 1928;
  const int step = 1932;
  std::vector<uchar> buffer(size_t(rows) * step, 0);
  cv::Mat page(rows, cols, CV_8UC1, buffer.data(), size_t(step));
  randomMask(rows, cols, 1, rng).copyTo(page);
  page.rowRange(0, 8).setTo(255);
  const auto timeIt = [](const std::function<void()>& work) {
    const auto start = std::chrono::steady_clock::now();
    work();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  };
  require(restoration::dilatesBinaryEllipseByRuns(page, 30), "page mask: went to cv::dilate");
  cv::Mat fast;
  cv::Mat slow;
  const double fastMs = timeIt([&] { fast = restoration::dilateBinaryEllipse(page, 30); });
  const double slowMs = timeIt([&] { slow = reference(page, 30); });
  std::cout << "page mask, radius 30: " << fastMs << " ms, cv::dilate " << slowMs << " ms" << std::endl;
  require(sameBits(fast, slow), "page mask: differs from cv::dilate");
}

void otherMasks(std::mt19937& rng) {
  // Values other than 0 and 255 must still give OpenCV's result (by falling back to it).
  cv::Mat gray(80, 90, CV_8UC1);
  for (int y = 0; y < gray.rows; ++y) {
    for (int x = 0; x < gray.cols; ++x)
      gray.at<uchar>(y, x) = uchar(rng() % 256);
  }
  compare(gray, 6, "gray mask", false);
  cv::Mat ones = randomMask(60, 70, 50, rng) / 255;
  compare(ones, 6, "mask of 0 and 1", false);
  std::cout << "other masks: identical" << std::endl;
}
}  // namespace

int main() {
  try {
    std::mt19937 rng(1934);
    randomMasks(rng);
    specialMasks(rng);
    fastPathTaken(rng);
    otherMasks(rng);
  } catch (const std::exception& e) {
    std::cerr << "FAILED: " << e.what() << std::endl;
    return 1;
  }
  std::cout << "binary dilation checks passed" << std::endl;
  return 0;
}
