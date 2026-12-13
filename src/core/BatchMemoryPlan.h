// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QSize>
#include <cstdint>

#include "Dpi.h"

// How much memory a batch may use and how many workers suit this PC. Plain logic, no widgets.
namespace BatchMemoryPlan {
// What the output stage does to a page decides how much memory one page needs.
enum class PageKind { BlackAndWhite, Color, PaperGrayscale };

// Measured slopes of peak memory per output pixel and extra worker (6, 12 and 28 to 29 bytes), rounded up.
// Mixed output is treated as PaperGrayscale.
constexpr uint64_t kBytesPerPixelBlackAndWhite = 8;
constexpr uint64_t kBytesPerPixelColor = 16;
constexpr uint64_t kBytesPerPixelPaperGrayscale = 32;

uint64_t bytesPerOutputPixel(PageKind kind);

// Memory a batch adds once besides its pages: OpenCV's per-thread working buffers, the decoded sources and the
// output writer. Measured as the peak with one worker minus one page estimate: 0.25 to 0.9 GiB.
constexpr uint64_t kBatchWorkingBytes = uint64_t(768) << 20;

// Peak memory of one page: its output pixels (after the split and the dpi change) times bytesPerOutputPixel.
uint64_t estimatePageBytes(QSize sourcePixels, int subPages, const Dpi& sourceDpi, const Dpi& outputDpi, PageKind kind);

// The share of the physical memory a batch may hold: users need the rest for Windows and other programs, and
// a small PC needs it most. 25 % up to 8 GiB, linear to 50 % at 32 GiB.
constexpr double kShareSmallPc = 0.25;
constexpr double kShareLargePc = 0.50;
double memoryShare(uint64_t totalBytes);

// Memory that stays free for Windows, the GUI and other programs: the larger of 2 GiB and an eighth.
uint64_t reserveBytes(uint64_t totalBytes);

// The most private memory this process should hold during a batch: the share of the total, and no more than what
// the PC can still give above the reserve. When there is no room to grow, this is what the process holds now.
uint64_t batchBudget(uint64_t totalBytes, uint64_t availableBytes, uint64_t processBytes);

// Workers when the user has not chosen a number. Up to 8 GiB memory comes first and the extra SMT threads gave
// only 0 to 17 % for a lot of memory, so use physical cores; above it every thread, as the memory gate holds
// back heavy jobs. Never below 1.
constexpr uint64_t kSmallPcBytes = uint64_t(8) << 30;
int defaultWorkerCount(int physicalCores, int logicalThreads, uint64_t totalBytes);
}  // namespace BatchMemoryPlan
