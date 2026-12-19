#include "JpegReader.h"

#include <QByteArray>
#include <QIODevice>
#include <QImageReader>
#include <cmath>
#include <csetjmp>
#include <cstring>

extern "C" {
#include <jpeglib.h>
}

namespace {
struct ErrorManager {
  jpeg_error_mgr base{};
  std::jmp_buf jump{};
};

void onError(j_common_ptr info) {
  auto* manager = reinterpret_cast<ErrorManager*>(info->err);
  std::longjmp(manager->jump, 1);
}

void onMessage(j_common_ptr info, int level) {
  // level -1 is a warning (damaged or odd data). Qt would repair it its own way, so count it and let
  // the caller hand such a file to Qt.
  if (level < 0) {
    ++info->err->num_warnings;
  }
}

constexpr int kExifMarker = JPEG_APP0 + 1;
constexpr int kIccMarker = JPEG_APP0 + 2;
constexpr quint16 kOrientationTag = 0x0112;
constexpr quint16 kResolutionTags[] = {0x011A, 0x011B, 0x0128};

bool startsWith(const jpeg_saved_marker_ptr marker, const char* text, size_t length) {
  return marker->data_length >= length && std::memcmp(marker->data, text, length) == 0;
}

quint16 readU16(const JOCTET* data, bool littleEndian) {
  return littleEndian ? quint16(data[0] | (data[1] << 8)) : quint16((data[0] << 8) | data[1]);
}

quint32 readU32(const JOCTET* data, bool littleEndian) {
  const quint32 low = readU16(data, littleEndian);
  const quint32 high = readU16(data + 2, littleEndian);
  return littleEndian ? (high << 16) | low : (low << 16) | high;
}

// An Exif block is harmless only when it says "no rotation" and carries no resolution that Qt might
// prefer over the JFIF one. Anything unclear counts as not harmless.
bool exifIsPlain(const jpeg_saved_marker_ptr marker) {
  constexpr size_t headerSize = 6;  // "Exif\0\0"
  const JOCTET* tiff = marker->data + headerSize;
  const size_t size = marker->data_length - headerSize;
  if (size < 8 || !((tiff[0] == 'I' && tiff[1] == 'I') || (tiff[0] == 'M' && tiff[1] == 'M'))) {
    return false;
  }
  const bool littleEndian = tiff[0] == 'I';
  const quint32 ifdOffset = readU32(tiff + 4, littleEndian);
  if (readU16(tiff + 2, littleEndian) != 0x2A || ifdOffset > size - 2) {
    return false;
  }
  const quint32 count = readU16(tiff + ifdOffset, littleEndian);
  if (size < 2 + 12 * size_t(count) || ifdOffset > size - 2 - 12 * size_t(count)) {
    return false;
  }
  for (quint32 i = 0; i < count; ++i) {
    const JOCTET* entry = tiff + ifdOffset + 2 + 12 * i;
    const quint16 tag = readU16(entry, littleEndian);
    if (tag == kOrientationTag && readU16(entry + 8, littleEndian) != 1) {
      return false;
    }
    for (const quint16 resolutionTag : kResolutionTags) {
      if (tag == resolutionTag) {
        return false;
      }
    }
  }
  return true;
}

bool markersArePlain(const jpeg_decompress_struct& info) {
  for (jpeg_saved_marker_ptr marker = info.marker_list; marker; marker = marker->next) {
    if (marker->marker == kIccMarker && startsWith(marker, "ICC_PROFILE", 11)) {
      return false;  // Qt attaches a color space to the image
    }
    if (marker->marker == kExifMarker && startsWith(marker, "Exif\0\0", 6) && !exifIsPlain(marker)) {
      return false;
    }
  }
  return true;
}

bool isHandledColorSpace(const jpeg_decompress_struct& info) {
  const bool gray = info.jpeg_color_space == JCS_GRAYSCALE && info.num_components == 1;
  const bool color
      = (info.jpeg_color_space == JCS_YCbCr || info.jpeg_color_space == JCS_RGB) && info.num_components == 3;
  return (gray || color) && info.data_precision == 8 && info.image_width > 0 && info.image_height > 0;
}

// Qt refuses images above QImageReader::allocationLimit() (MB, 0 = no limit; QT_IMAGEIO_MAXALLOC sets it).
// The user's choice of limit has to hold for this reader too, so such a file is left to Qt, which refuses it.
bool exceedsAllocationLimit(const jpeg_decompress_struct& info, bool gray) {
  const qint64 limitMb = QImageReader::allocationLimit();
  if (limitMb <= 0) {
    return false;
  }
  const qint64 bytesPerPixel = gray ? 1 : 4;
  const qint64 bytes = qint64(info.image_width) * qint64(info.image_height) * bytesPerPixel;
  return (bytes >> 20) >= limitMb;
}

// QImage's resolution is in dots per meter. JFIF stores dots per inch (unit 1) or per centimeter (2).
void applyResolution(const jpeg_decompress_struct& info, QImage* image) {
  if (info.density_unit == 1 && info.X_density > 0 && info.Y_density > 0) {
    image->setDotsPerMeterX(int(info.X_density / 0.0254));
    image->setDotsPerMeterY(int(info.Y_density / 0.0254));
  } else if (info.density_unit == 2 && info.X_density > 0 && info.Y_density > 0) {
    image->setDotsPerMeterX(info.X_density * 100);
    image->setDotsPerMeterY(info.Y_density * 100);
  }
}

// Decodes into *image. The image lives in the caller, so a longjmp from libjpeg never skips a
// destructor here: nothing with one is created between setjmp and the exits.
bool decode(const QByteArray& bytes, QImage* image) {
  jpeg_decompress_struct info{};
  ErrorManager errors;
  info.err = jpeg_std_error(&errors.base);
  errors.base.error_exit = onError;
  errors.base.emit_message = onMessage;
  if (setjmp(errors.jump)) {
    jpeg_destroy_decompress(&info);
    return false;
  }
  jpeg_create_decompress(&info);
  jpeg_mem_src(&info, reinterpret_cast<const unsigned char*>(bytes.constData()), unsigned(bytes.size()));
  jpeg_save_markers(&info, kExifMarker, 0xFFFF);
  jpeg_save_markers(&info, kIccMarker, 0xFFFF);
  jpeg_read_header(&info, TRUE);
  const bool gray = info.num_components == 1;
  if (!isHandledColorSpace(info) || !markersArePlain(info) || info.err->num_warnings > 0
      || exceedsAllocationLimit(info, gray)) {
    jpeg_destroy_decompress(&info);
    return false;
  }
  // Little-endian BGRX is the byte order of QImage::Format_RGB32; libjpeg-turbo sets the X byte to 255.
  info.out_color_space = gray ? JCS_GRAYSCALE : JCS_EXT_BGRX;
  *image
      = QImage(int(info.image_width), int(info.image_height), gray ? QImage::Format_Grayscale8 : QImage::Format_RGB32);
  if (image->isNull()) {
    jpeg_destroy_decompress(&info);
    return false;
  }
  jpeg_start_decompress(&info);
  while (info.output_scanline < info.output_height) {
    JSAMPROW row = image->scanLine(int(info.output_scanline));
    jpeg_read_scanlines(&info, &row, 1);
  }
  jpeg_finish_decompress(&info);
  const bool clean = info.err->num_warnings == 0;
  applyResolution(info, image);
  jpeg_destroy_decompress(&info);
  return clean;
}
}  // namespace

bool JpegReader::canRead(QIODevice& device) {
  const QByteArray head = device.peek(3);
  return head.size() == 3 && uchar(head[0]) == 0xFF && uchar(head[1]) == 0xD8 && uchar(head[2]) == 0xFF;
}

QImage JpegReader::readImage(QIODevice& device) {
#if Q_BYTE_ORDER != Q_LITTLE_ENDIAN
  return QImage();
#else
  if (device.isSequential()) {
    return QImage();
  }
  const qint64 start = device.pos();
  const QByteArray bytes = device.readAll();
  QImage image;
  if (!decode(bytes, &image)) {
    image = QImage();
  }
  if (image.isNull()) {
    device.seek(start);
  }
  return image;
#endif
}
