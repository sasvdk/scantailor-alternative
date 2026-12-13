// SPDX-License-Identifier: GPL-3.0-or-later
#include "BatchMemoryEstimate.h"

#include <algorithm>

#include "BatchMemoryPlan.h"
#include "ColorParams.h"
#include "PageInfo.h"
#include "PageSequence.h"
#include "Params.h"
#include "Settings.h"
#include "restoration/MatBufferCache.h"
#include "restoration/PaperTexture.h"

namespace output {
namespace {
// Black and white output is 1 bit; paper grayscale and mixed need the most working copies.
BatchMemoryPlan::PageKind pageKindOf(ColorMode mode) {
  switch (mode) {
    case BLACK_AND_WHITE:
      return BatchMemoryPlan::PageKind::BlackAndWhite;
    case COLOR_GRAYSCALE:
      return BatchMemoryPlan::PageKind::Color;
    case PAPER_GRAYSCALE:
    case MIXED:
      break;
  }
  return BatchMemoryPlan::PageKind::PaperGrayscale;
}

uint64_t pageBytes(const PageInfo& page, const Params& params) {
  return BatchMemoryPlan::estimatePageBytes(page.metadata().size(), page.imageSubPages(), page.metadata().dpi(),
                                            params.outputDpi(), pageKindOf(params.colorParams().colorMode()));
}

// Both texture caches fill up to their bounds as soon as a batch uses a texture, so count them once.
uint64_t fixedBytes(bool usesPaperTexture) {
  uint64_t bytes = BatchMemoryPlan::kBatchWorkingBytes + matcache::stats().budgetBytes;
  if (usesPaperTexture) {
    bytes += uint64_t(kPaperTextureSourceCacheBytes + kPaperTextureFittedCacheBytes);
  }
  return bytes;
}
}  // namespace

BatchMemoryEstimate estimateBatchMemory(const PageSequence& pages,
                                        const Settings& settings,
                                        size_t firstPage,
                                        size_t endPage) {
  BatchMemoryEstimate estimate;
  bool usesPaperTexture = false;
  const size_t end = std::min(endPage, pages.numPages());
  for (size_t index = firstPage; index < end; ++index) {
    const PageInfo page = pages.pageAt(index);
    const Params params = settings.getParams(page.id());
    estimate.pageBytes = std::max(estimate.pageBytes, pageBytes(page, params));
    usesPaperTexture = usesPaperTexture || params.colorParams().colorCommonOptions().paperTexture().enabled;
  }
  estimate.fixedBytes = fixedBytes(usesPaperTexture);
  return estimate;
}
}  // namespace output
