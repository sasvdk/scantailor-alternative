// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ImageMetadataLoader.h"
class PsdMetadataLoader : public ImageMetadataLoader {
 protected:
  Status loadMetadata(QIODevice& device, const VirtualFunction<void, const ImageMetadata&>& out) override;
};
