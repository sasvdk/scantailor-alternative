#include "JpegWriter.h"

#include <QByteArray>
#include <QIODevice>
#include <algorithm>
#include <cmath>
#include <csetjmp>
#include <cstdio>
#include <cstdlib>

#include "Utils.h"

extern "C" {
#include <jpeglib.h>
}

namespace {
struct ErrorManager {
  jpeg_error_mgr base{};
  std::jmp_buf jump{};
  char message[JMSG_LENGTH_MAX]{};
};

void onError(j_common_ptr info) {
  auto* manager = reinterpret_cast<ErrorManager*>(info->err);
  (*info->err->format_message)(info, manager->message);
  std::longjmp(manager->jump, 1);
}

void onMessage(j_common_ptr, int) {}

void applyJpegSettings(jpeg_compress_struct& info, bool gray, const JpegOptions& options, double dpiX, double dpiY) {
  jpeg_set_defaults(&info);
  jpeg_set_quality(&info, std::clamp(options.quality, 1, 100), TRUE);
  // Huffman tables fitted to each image (a second pass over the coefficients): the same pixels,
  // 2-12% smaller files. IrfanView does the same; with it the files match IrfanView's byte for byte.
  info.optimize_coding = TRUE;
  if (!gray) {
    // libjpeg's default is 2x2 luma sampling (4:2:0); 1x1 keeps full colour detail (4:4:4).
    const int factor = options.noSubsampling ? 1 : 2;
    info.comp_info[0].h_samp_factor = factor;
    info.comp_info[0].v_samp_factor = factor;
    info.comp_info[1].h_samp_factor = info.comp_info[1].v_samp_factor = 1;
    info.comp_info[2].h_samp_factor = info.comp_info[2].v_samp_factor = 1;
  }
  if (options.progressive) {
    jpeg_simple_progression(&info);
  }
  info.write_JFIF_header = TRUE;
  if (options.keepDpi && dpiX >= 1 && dpiY >= 1) {
    info.density_unit = 1;  // dots per inch
    info.X_density = UINT16(std::lround(dpiX));
    info.Y_density = UINT16(std::lround(dpiY));
  } else {
    info.density_unit = 0;
    info.X_density = info.Y_density = 1;
  }
}

// Encodes image (already Grayscale8 or RGB888) into bytes. On failure, message tells why.
bool encodeJpeg(const QImage& image,
                bool gray,
                const JpegOptions& options,
                double dpiX,
                double dpiY,
                QByteArray* bytes,
                QString* message) {
  jpeg_compress_struct info{};
  ErrorManager errors;
  unsigned char* buffer = nullptr;  // libjpeg allocates and grows it
  unsigned long bufferSize = 0;
  info.err = jpeg_std_error(&errors.base);
  errors.base.error_exit = onError;
  errors.base.emit_message = onMessage;
  if (setjmp(errors.jump)) {
    jpeg_destroy_compress(&info);
    std::free(buffer);
    *message = QString::fromLocal8Bit(errors.message);
    return false;
  }
  jpeg_create_compress(&info);
  jpeg_mem_dest(&info, &buffer, &bufferSize);
  info.image_width = JDIMENSION(image.width());
  info.image_height = JDIMENSION(image.height());
  info.input_components = gray ? 1 : 3;
  info.in_color_space = gray ? JCS_GRAYSCALE : JCS_RGB;
  applyJpegSettings(info, gray, options, dpiX, dpiY);
  jpeg_start_compress(&info, TRUE);
  while (info.next_scanline < info.image_height) {
    JSAMPROW row = const_cast<JSAMPROW>(image.constScanLine(int(info.next_scanline)));
    jpeg_write_scanlines(&info, &row, 1);
  }
  jpeg_finish_compress(&info);
  jpeg_destroy_compress(&info);
  *bytes = QByteArray(reinterpret_cast<const char*>(buffer), qsizetype(bufferSize));
  std::free(buffer);
  return true;
}
}  // namespace

bool isGrayImage(const QImage& image) {
  if (image.isNull())
    return false;
  switch (image.format()) {
    case QImage::Format_Grayscale8:
    case QImage::Format_Grayscale16:
    case QImage::Format_Mono:
    case QImage::Format_MonoLSB:
      return true;
    case QImage::Format_Indexed8:
      return image.isGrayscale();
    default:
      break;
  }
  const QImage rgb = image.convertToFormat(QImage::Format_RGB32);
  for (int y = 0; y < rgb.height(); ++y) {
    const auto* line = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
    for (int x = 0; x < rgb.width(); ++x) {
      const QRgb p = line[x];
      if (qRed(p) != qGreen(p) || qGreen(p) != qBlue(p))
        return false;
    }
  }
  return true;
}

bool writeJpegFile(const QImage& source, const QString& path, const JpegOptions& options, QString* error) {
  if (source.isNull()) {
    if (error)
      *error = QStringLiteral("No image to write to %1").arg(path);
    return false;
  }
  QImage image = source;
  double dpiX = image.dotsPerMeterX() * 0.0254, dpiY = image.dotsPerMeterY() * 0.0254;
  // Convert to the project's DPI: a 600 dpi cover in a 300 dpi project becomes half as wide and high.
  if (options.targetDpi > 0 && dpiX > options.targetDpi * 1.02) {
    const double scale = options.targetDpi / dpiX;
    image = image.scaled(std::max(1, int(std::lround(image.width() * scale))),
                         std::max(1, int(std::lround(image.height() * scale))), Qt::IgnoreAspectRatio,
                         Qt::SmoothTransformation);
    dpiX = options.targetDpi;
    dpiY = dpiY * scale;
  }
  if (options.maxHeight > 0 && image.height() > options.maxHeight) {
    const double scale = double(options.maxHeight) / image.height();
    image = image.scaledToHeight(options.maxHeight, Qt::SmoothTransformation);
    dpiX *= scale;
    dpiY *= scale;
  }
  const bool gray = options.grayscaleAsGray && isGrayImage(image);
  image = image.convertToFormat(gray ? QImage::Format_Grayscale8 : QImage::Format_RGB888);

  // The whole JPEG is encoded in memory first: a failure while encoding then never touches an
  // earlier file at path, and the file appears (or replaces the old one) in a single step.
  QByteArray bytes;
  QString message;
  if (!encodeJpeg(image, gray, options, dpiX, dpiY, &bytes, &message)) {
    if (error)
      *error = QStringLiteral("Could not write %1: %2").arg(path, message);
    return false;
  }
  const bool written = core::Utils::writeFileAtomically(
      path, [&bytes](QIODevice& device) { return device.write(bytes) == bytes.size(); });
  if (!written && error)
    *error = QStringLiteral("Could not write %1").arg(path);
  return written;
}
