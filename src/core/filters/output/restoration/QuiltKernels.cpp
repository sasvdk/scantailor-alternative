// SPDX-License-Identifier: GPL-3.0-or-later
#include "QuiltKernels.h"
#include <QColor>
#include <algorithm>
#include <cmath>
#include <opencv2/core.hpp>
#include "PerformanceDiagnostics.h"

namespace output {
namespace {
// Rows per block: cancellation is checked between blocks, the rows inside a block run in parallel. Each row
// is written by one thread only, so the result does not depend on the split.
constexpr int kRowBlock = 128;

template <class Body>
void forRowBlocks(int rows, const std::function<void()>& cancel, const Body& body) {
  for (int blockStart = 0; blockStart < rows; blockStart += kRowBlock) {
    if (cancel)
      cancel();
    const int blockEnd = std::min(rows, blockStart + kRowBlock);
    cv::parallel_for_(cv::Range(blockStart, blockEnd), [&](const cv::Range& range) { body(range.start, range.end); });
  }
}

// Weight of the new patch at column (or row) `index` of an overlap whose seam is at `cut`.
float seamWeight(int index, int cut) {
  return std::clamp((index - cut + 2.f) / 4.f, 0.f, 1.f);
}

void blendPixel(cv::Vec4b& dst, const cv::Vec4b& src, float alpha) {
  for (int c = 0; c < 3; ++c)
    dst[c] = cv::saturate_cast<uchar>(dst[c] * (1 - alpha) + src[c] * alpha);
  dst[3] = 255;
}

void copyPixel(cv::Vec4b& dst, const cv::Vec4b& src) {
  dst[0] = src[0];
  dst[1] = src[1];
  dst[2] = src[2];
  dst[3] = 255;
}

struct ToneColumn {
  int low;
  int high;
  float fraction;
};

std::vector<ToneColumn> toneColumns(int columns, int fieldColumns) {
  std::vector<ToneColumn> table;
  table.resize(static_cast<size_t>(columns));
  for (int x = 0; x < columns; ++x) {
    const float position = float(x) * fieldColumns / columns;
    const int low = std::min(int(position), fieldColumns - 1);
    table[size_t(x)] = {low, std::min(low + 1, fieldColumns - 1), position - low};
  }
  return table;
}

void toneRow(cv::Mat& quilt,
             const cv::Mat& correction,
             const cv::Mat& covered,
             const cv::Mat& distance,
             int feather,
             const std::vector<ToneColumn>& columns,
             int y) {
  const float position = float(y) * correction.rows / quilt.rows;
  const int lowRow = std::min(int(position), correction.rows - 1);
  const int highRow = std::min(lowRow + 1, correction.rows - 1);
  const float fy = position - lowRow;
  const auto* lowValues = correction.ptr<cv::Vec3f>(lowRow);
  const auto* highValues = correction.ptr<cv::Vec3f>(highRow);
  const auto* coveredRow = covered.ptr<uchar>(y);
  const auto* distanceRow = distance.ptr<float>(y);
  auto* pixels = quilt.ptr<cv::Vec4b>(y);
  for (int x = 0; x < quilt.cols; ++x) {
    if (!quiltPixelIsRead(coveredRow[x] != 0, distanceRow[x], feather))
      continue;
    const ToneColumn& column = columns[size_t(x)];
    const float fx = column.fraction;
    const auto delta = (lowValues[column.low] * (1 - fx) + lowValues[column.high] * fx) * (1 - fy)
                       + (highValues[column.low] * (1 - fx) + highValues[column.high] * fx) * fy;
    auto& pixel = pixels[x];
    for (int c = 0; c < 3; ++c)
      pixel[c] = cv::saturate_cast<uchar>(pixel[c] + delta[c]);
  }
}

void compositeRow(uchar* canvasBits,
                  qsizetype canvasStride,
                  const QRect& bounds,
                  const cv::Mat& covered,
                  const cv::Mat& distance,
                  const cv::Mat& quilt,
                  int feather,
                  int y) {
  auto* row = reinterpret_cast<QRgb*>(canvasBits + (y + bounds.y()) * canvasStride) + bounds.x();
  const auto* coveredRow = covered.ptr<uchar>(y);
  const auto* distanceRow = distance.ptr<float>(y);
  const auto* pixels = quilt.ptr<cv::Vec4b>(y);
  for (int x = 0; x < bounds.width(); ++x) {
    const float d = distanceRow[x];
    if (!quiltPixelIsRead(coveredRow[x] != 0, d, feather))
      continue;
    const auto& v = pixels[x];
    const QRgb old = row[x];
    float a = 1.f;
    if (!coveredRow[x]) {
      float t = std::clamp(1.f - d / feather, 0.f, 1.f);
      a = t * t * (3.f - 2.f * t);
    }
    row[x] = qRgb(qRound(qRed(old) * (1 - a) + v[2] * a), qRound(qGreen(old) * (1 - a) + v[1] * a),
                  qRound(qBlue(old) * (1 - a) + v[0] * a));
  }
}
}  // namespace

void blendQuiltPatch(cv::Mat& quilt,
                     int x,
                     int y,
                     int w,
                     int h,
                     const cv::Mat& sample,
                     int sx,
                     int sy,
                     int patch,
                     int overlap,
                     int flip,
                     const std::vector<int>& left,
                     const std::vector<int>& top) {
  // Columns before `leftStrip` lie in the vertical seam strip; rows before `topStrip` in the horizontal one.
  const int leftStrip = x ? std::min(overlap, w) : 0;
  const int topStrip = y ? std::min(overlap, h) : 0;
  const int columnStep = (flip & 1) ? -1 : 1;
  const int firstColumn = (flip & 1) ? sx + patch - 1 : sx;
  for (int v = 0; v < h; ++v) {
    const auto* sourceRow = sample.ptr<cv::Vec4b>(sy + ((flip & 2) ? patch - 1 - v : v)) + firstColumn;
    auto* destinationRow = quilt.ptr<cv::Vec4b>(y + v) + x;
    // Below the horizontal strip only the vertical strip needs the weights; the rest is the patch itself.
    const int blendedColumns = v < topStrip ? w : leftStrip;
    for (int u = 0; u < blendedColumns; ++u) {
      float alpha = 1.f;
      if (u < leftStrip)
        alpha = std::min(alpha, seamWeight(u, left[size_t(v)]));
      if (v < topStrip)
        alpha = std::min(alpha, seamWeight(v, top[size_t(u)]));
      blendPixel(destinationRow[u], sourceRow[u * columnStep], alpha);
    }
    for (int u = blendedColumns; u < w; ++u)
      copyPixel(destinationRow[u], sourceRow[u * columnStep]);
  }
}

void applyQuiltTone(cv::Mat& quilt,
                    const cv::Mat& correction,
                    const cv::Mat& covered,
                    const cv::Mat& distance,
                    int feather,
                    const std::function<void()>& cancel) {
  const std::vector<ToneColumn> columns = toneColumns(quilt.cols, correction.cols);
  forRowBlocks(quilt.rows, cancel, [&](int firstRow, int endRow) {
    for (int y = firstRow; y < endRow; ++y)
      toneRow(quilt, correction, covered, distance, feather, columns, y);
  });
}

void compositeQuilt(QImage& canvas,
                    const QRect& bounds,
                    const cv::Mat& covered,
                    const cv::Mat& distance,
                    const cv::Mat& quilt,
                    int feather,
                    const std::function<void()>& cancel) {
  PerformanceDiagnostics::StageTimer timer("fill.composite");
  // bits() detaches a canvas that shares its pixels (a convertToFormat result of the same format); doing
  // it here keeps the row threads from detaching it at the same time.
  uchar* canvasBits = canvas.bits();
  const qsizetype canvasStride = canvas.bytesPerLine();
  forRowBlocks(bounds.height(), cancel, [&](int firstRow, int endRow) {
    for (int y = firstRow; y < endRow; ++y)
      compositeRow(canvasBits, canvasStride, bounds, covered, distance, quilt, feather, y);
  });
}

}  // namespace output
