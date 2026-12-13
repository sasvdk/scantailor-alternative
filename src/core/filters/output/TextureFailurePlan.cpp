// SPDX-License-Identifier: GPL-3.0-or-later
#include "TextureFailurePlan.h"

#include "restoration/TextureFillError.h"

namespace output {
TextureFailurePlan planTextureFailure(const std::runtime_error& error, const TextureFailureContext& context) {
  TextureFailurePlan plan;
  const auto* textureError = dynamic_cast<const TextureFillError*>(&error);
  if (!textureError) {
    return plan;
  }
  plan.reason = PageFailureReason::TextureFill;
  // No silent fallback overwrites the output: the user chooses how to recover.
  if (!context.batchProcessing && context.paperGrayscale && context.onFillZonesTab) {
    plan.showFillZones = true;
    return plan;
  }
  plan.offerSolidFill = true;
  plan.offerEdit = !context.batchProcessing && context.paperGrayscale;
  plan.offerRepair = textureError->kind() == TextureFillError::Kind::OverlappingSources;
  return plan;
}
}  // namespace output
