// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>

class PageSequence;

namespace output {
class Settings;

struct BatchMemoryEstimate {
  uint64_t pageBytes = 0;   // The largest BatchMemoryPlan::estimatePageBytes over the pages.
  uint64_t fixedBytes = 0;  // Added once per batch: working buffers, the block cache and the paper texture caches.
};

// The memory a batch needs, from the output dpi and color mode in the settings. The output stage needs the most
// memory, so the estimate serves for every stage of a batch.
BatchMemoryEstimate estimateBatchMemory(const PageSequence& pages,
                                        const Settings& settings,
                                        size_t firstPage = 0,
                                        size_t endPage = SIZE_MAX);
}  // namespace output
