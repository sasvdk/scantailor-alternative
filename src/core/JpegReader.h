#ifndef SCANTAILOR_CORE_JPEGREADER_H_
#define SCANTAILOR_CORE_JPEGREADER_H_

#include <QImage>

class QIODevice;

// Decodes plain 8-bit JPEG files with the libjpeg-turbo that STA links (SIMD on x86 and ARM).
// Qt's JPEG plugin bundles its own copy built without SIMD, so this is faster for the same pixels.
class JpegReader {
 public:
  // Whether the device starts with a JPEG signature. The device position is not changed.
  static bool canRead(QIODevice& device);

  // Reads the image from the current position of a seekable device. Returns a null image, with the
  // device position restored, when the file is not one this reader handles exactly as Qt does (CMYK,
  // 12-bit, EXIF orientation, ICC profile, damaged data, ...). The caller then uses QImageReader.
  // A gray file gives Grayscale8, any other RGB32, as Qt does.
  static QImage readImage(QIODevice& device);
};

#endif
