// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>
#include "ImageMetadata.h"
class QIODevice;

// Basic PSD v1 composite reader, shared by source pages and paper backgrounds.
// Supports 8-bit RGB/grayscale and raw/PackBits compression. Layer data,
// additional channels and colour profiles are not interpreted.
class PsdReader {
 public:
  static bool canRead(QIODevice& device);
  static ImageMetadata readMetadata(QIODevice& device);
  static QImage readImage(QIODevice& device);
};
