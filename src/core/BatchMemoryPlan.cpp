// SPDX-License-Identifier: GPL-3.0-or-later
#include "BatchMemoryPlan.h"

#include <algorithm>

namespace BatchMemoryPlan {
namespace {
constexpr uint64_t kGiB = uint64_t(1) << 30;
constexpr uint64_t kShareRisesUntilBytes = 32 * kGiB;

double dpiRatio(int outputDpi, int sourceDpi) {
  if (outputDpi <= 0 || sourceDpi <= 0) {
    return 1.0;
  }
  return double(outputDpi) / double(sourceDpi);
}
}  // namespace

uint64_t bytesPerOutputPixel(PageKind kind) {
  switch (kind) {
    case PageKind::BlackAndWhite:
      return kBytesPerPixelBlackAndWhite;
    case PageKind::Color:
      return kBytesPerPixelColor;
    case PageKind::PaperGrayscale:
      break;
  }
  return kBytesPerPixelPaperGrayscale;
}

uint64_t estimatePageBytes(QSize sourcePixels,
                           int subPages,
                           const Dpi& sourceDpi,
                           const Dpi& outputDpi,
                           PageKind kind) {
  if (sourcePixels.isEmpty()) {
    return 0;
  }
  const double pixels = double(sourcePixels.width()) * double(sourcePixels.height()) / double(std::max(1, subPages));
  const double scaleX = dpiRatio(outputDpi.horizontal(), sourceDpi.horizontal());
  const double scaleY = dpiRatio(outputDpi.vertical(), sourceDpi.vertical());
  return uint64_t(pixels * scaleX * scaleY) * bytesPerOutputPixel(kind);
}

double memoryShare(uint64_t totalBytes) {
  if (totalBytes <= kSmallPcBytes) {
    return kShareSmallPc;
  }
  if (totalBytes >= kShareRisesUntilBytes) {
    return kShareLargePc;
  }
  const double position = double(totalBytes - kSmallPcBytes) / double(kShareRisesUntilBytes - kSmallPcBytes);
  return kShareSmallPc + (kShareLargePc - kShareSmallPc) * position;
}

uint64_t reserveBytes(uint64_t totalBytes) {
  return std::max(2 * kGiB, totalBytes / 8);
}

uint64_t batchBudget(uint64_t totalBytes, uint64_t availableBytes, uint64_t processBytes) {
  const uint64_t shareBytes = uint64_t(double(totalBytes) * memoryShare(totalBytes));
  const uint64_t reachable = processBytes + availableBytes;
  const uint64_t reserve = reserveBytes(totalBytes);
  if (reachable <= reserve) {
    return processBytes;
  }
  return std::min(shareBytes, reachable - reserve);
}

int defaultWorkerCount(int physicalCores, int logicalThreads, uint64_t totalBytes) {
  const int threads = std::max(1, logicalThreads);
  if (totalBytes != 0 && totalBytes <= kSmallPcBytes) {
    return std::clamp(physicalCores, 1, threads);
  }
  return threads;
}
}  // namespace BatchMemoryPlan
