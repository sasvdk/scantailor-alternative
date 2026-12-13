// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

#include "SystemMemory.h"

// Decides during a batch whether one more page may start, from the memory of the PC at that moment. Plain logic
// with no state that changes: the caller passes the number of pages in flight.
class BatchMemoryGate {
 public:
  // No estimate: every page may start.
  BatchMemoryGate() = default;

  // atStart: the memory before the first page; pageEstimateBytes: the peak memory of one page, 0 if unknown;
  // fixedBytes: memory the batch adds once, whatever the number of pages (working buffers, caches).
  BatchMemoryGate(const SystemMemory& atStart, uint64_t pageEstimateBytes, uint64_t fixedBytes = 0);

  // A batch always progresses: with no page in flight the answer is yes. Otherwise the memory the process is
  // expected to hold with one more page must fit the batch budget.
  bool mayStart(int pagesInFlight, const SystemMemory& now) const;

  // The budget for the memory as it is now, for the log.
  uint64_t budget(const SystemMemory& now) const;

  uint64_t pageEstimate() const { return m_pageEstimateBytes; }

  uint64_t fixedEstimate() const { return m_fixedBytes; }

 private:
  uint64_t m_startProcessBytes = 0;
  uint64_t m_pageEstimateBytes = 0;
  uint64_t m_fixedBytes = 0;
};
