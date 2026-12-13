// SPDX-License-Identifier: GPL-3.0-or-later
#include "BatchMemoryGate.h"

#include <algorithm>

#include "BatchMemoryPlan.h"

BatchMemoryGate::BatchMemoryGate(const SystemMemory& atStart, uint64_t pageEstimateBytes, uint64_t fixedBytes)
    : m_startProcessBytes(atStart.processBytes), m_pageEstimateBytes(pageEstimateBytes), m_fixedBytes(fixedBytes) {}

bool BatchMemoryGate::mayStart(int pagesInFlight, const SystemMemory& now) const {
  if (pagesInFlight <= 0 || now.totalBytes == 0 || m_pageEstimateBytes == 0) {
    return true;
  }
  // The model covers pages that have just started and have not allocated yet, and the fixed part before it has
  // grown; what the process holds already covers anything the model misses.
  const uint64_t modeled = m_startProcessBytes + m_fixedBytes + uint64_t(pagesInFlight) * m_pageEstimateBytes;
  const uint64_t projected = std::max(now.processBytes, modeled);
  return projected + m_pageEstimateBytes <= budget(now);
}

uint64_t BatchMemoryGate::budget(const SystemMemory& now) const {
  return BatchMemoryPlan::batchBudget(now.totalBytes, now.availableBytes, now.processBytes);
}
