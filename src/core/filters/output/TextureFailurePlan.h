// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_OUTPUT_TEXTUREFAILUREPLAN_H_
#define SCANTAILOR_OUTPUT_TEXTUREFAILUREPLAN_H_

#include <stdexcept>

#include "PageFailure.h"

namespace output {
// What Output::Task knows about the page when a render throws.
struct TextureFailureContext {
  bool paperGrayscale = false;   // Color to grayscale: the zones can be edited to fix the sources
  bool batchProcessing = false;  // no editor opens in a batch
  bool onFillZonesTab = false;   // the user is looking at the Fill Zones tab
};

// What a failed render shows: the reason the page failed with, and the actions on offer.
struct TextureFailurePlan {
  PageFailureReason reason = PageFailureReason::Unexpected;
  bool showFillZones = false;   // the page opens in the Fill Zones tab, without the failed fills
  bool offerSolidFill = false;  // "Switch texture zones on this page back to solid fill"
  bool offerEdit = false;       // "Open Fill Zones to fix sources manually"
  bool offerRepair = false;     // "Find replacement sources and keep texture fills"
};

// Decides from the type of the error: a TextureFillError is a texture fill failure, anything else is
// unexpected and offers nothing. Only overlapping sources can be repaired automatically.
TextureFailurePlan planTextureFailure(const std::runtime_error& error, const TextureFailureContext& context);
}  // namespace output

#endif  // SCANTAILOR_OUTPUT_TEXTUREFAILUREPLAN_H_
