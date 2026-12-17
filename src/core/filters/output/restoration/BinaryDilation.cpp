// SPDX-License-Identifier: GPL-3.0-or-later

#include "BinaryDilation.h"

#include <algorithm>
#include <cstring>
#include <opencv2/imgproc.hpp>
#include <vector>

namespace restoration {
namespace {
struct Run {
  int begin;
  int end;
};

// The half-width of every kernel row, or an empty list when a row is not one run centered on
// the middle column (then only cv::dilate gives the same result).
std::vector<int> centeredRowHalfWidths(const cv::Mat& kernel) {
  const int center = kernel.cols / 2;
  std::vector<int> halves(size_t(kernel.rows), -1);
  for (int ky = 0; ky < kernel.rows; ++ky) {
    const uchar* row = kernel.ptr<uchar>(ky);
    int first = -1;
    int last = -1;
    for (int kx = 0; kx < kernel.cols; ++kx) {
      if (!row[kx])
        continue;
      if (first < 0)
        first = kx;
      else if (last != kx - 1)
        return {};  // a gap: more than one run
      last = kx;
    }
    if (first < 0)
      continue;  // an empty row adds nothing
    if (center - first != last - center)
      return {};
    halves[size_t(ky)] = center - first;
  }
  return halves;
}

bool onlyZeroAnd255(const cv::Mat& mask) {
  for (int y = 0; y < mask.rows; ++y) {
    const uchar* row = mask.ptr<uchar>(y);
    for (int x = 0; x < mask.cols; ++x) {
      if (row[x] != 0 && row[x] != 255)
        return false;
    }
  }
  return true;
}

// All runs of 255, row after row; rowStart[y] .. rowStart[y + 1] are the runs of row y.
void collectRuns(const cv::Mat& mask, std::vector<Run>& runs, std::vector<size_t>& rowStart) {
  rowStart.assign(size_t(mask.rows) + 1, 0);
  for (int y = 0; y < mask.rows; ++y) {
    rowStart[size_t(y)] = runs.size();
    const uchar* row = mask.ptr<uchar>(y);
    int x = 0;
    while (x < mask.cols) {
      while (x < mask.cols && !row[x])
        ++x;
      if (x == mask.cols)
        break;
      const int begin = x;
      while (x < mask.cols && row[x])
        ++x;
      runs.push_back({begin, x});
    }
  }
  rowStart[size_t(mask.rows)] = runs.size();
}
cv::Mat ellipseKernel(int radius) {
  return cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(2 * radius + 1, 2 * radius + 1));
}

// The one decision between the run-based way and cv::dilate. A view into a larger image goes to
// cv::dilate, which reads the pixels around the view from that image.
bool runsApply(const cv::Mat& mask, const std::vector<int>& halves) {
  return mask.type() == CV_8UC1 && !mask.isSubmatrix() && !halves.empty() && onlyZeroAnd255(mask);
}
}  // namespace

bool dilatesBinaryEllipseByRuns(const cv::Mat& mask, const int radius) {
  return runsApply(mask, centeredRowHalfWidths(ellipseKernel(radius)));
}

cv::Mat dilateBinaryEllipse(const cv::Mat& mask, const int radius) {
  const cv::Mat kernel = ellipseKernel(radius);
  const std::vector<int> halves = centeredRowHalfWidths(kernel);
  if (!runsApply(mask, halves)) {
    cv::Mat result;
    cv::dilate(mask, result, kernel);
    return result;
  }
  std::vector<Run> runs;
  std::vector<size_t> rowStart;
  collectRuns(mask, runs, rowStart);
  // Pixels outside the image add nothing, as with cv::dilate's default border.
  cv::Mat result = cv::Mat::zeros(mask.size(), CV_8UC1);
  for (int y = 0; y < mask.rows; ++y) {
    uchar* out = result.ptr<uchar>(y);
    for (int ky = 0; ky < kernel.rows; ++ky) {
      const int sourceRow = y + ky - radius;
      const int half = halves[size_t(ky)];
      if (sourceRow < 0 || sourceRow >= mask.rows || half < 0)
        continue;
      for (size_t i = rowStart[size_t(sourceRow)]; i < rowStart[size_t(sourceRow) + 1]; ++i) {
        const int begin = std::max(0, runs[i].begin - half);
        const int end = std::min(mask.cols, runs[i].end + half);
        std::memset(out + begin, 255, size_t(end - begin));
      }
    }
  }
  return result;
}

}  // namespace restoration
