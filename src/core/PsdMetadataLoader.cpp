// SPDX-License-Identifier: GPL-3.0-or-later
#include "PsdMetadataLoader.h"
#include "PsdReader.h"
#include <stdexcept>
ImageMetadataLoader::Status PsdMetadataLoader::loadMetadata(QIODevice& device,
                                                            const VirtualFunction<void, const ImageMetadata&>& out) {
  if (!PsdReader::canRead(device))
    return FORMAT_NOT_RECOGNIZED;
  try {
    out(PsdReader::readMetadata(device));
    return LOADED;
  } catch (const std::runtime_error&) {
    return GENERIC_ERROR;
  }
}
