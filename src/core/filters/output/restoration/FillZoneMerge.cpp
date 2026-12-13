// SPDX-License-Identifier: GPL-3.0-or-later
#include "FillZoneMerge.h"
#include <tiffio.h>
#include <QBuffer>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageWriter>
#include <QSaveFile>
#include <QUuid>
#include <stdexcept>
#include "ImageLoader.h"
#include "TextureFill.h"
#include "TiffFileOpen.h"
#include "TiffWriter.h"
#include "ZoneSet.h"

namespace output {
namespace {
[[noreturn]] void fail(const char* message) {
  throw std::runtime_error(message);
}

bool isTiff(const QString& extension) {
  return extension == "tif" || extension == "tiff";
}

void checkSourceFormat(const QString& extension) {
  if (!isTiff(extension) && extension != "jpg" && extension != "jpeg" && extension != "png" && extension != "bmp")
    fail("Merge: supported source formats are single-page 8-bit TIFF, JPEG, PNG and BMP.");
}

// The writer below produces one top-left 8-bit directory; anything else would silently change layout.
void checkTiffLayout(const QString& path) {
  TIFF* tif = openTiffFileForReading(path);
  if (!tif)
    fail("Merge: cannot inspect source TIFF.");
  uint16_t bits = 0, orientation = 0, photo = 0;
  TIFFGetFieldDefaulted(tif, TIFFTAG_BITSPERSAMPLE, &bits);
  TIFFGetFieldDefaulted(tif, TIFFTAG_ORIENTATION, &orientation);
  TIFFGetFieldDefaulted(tif, TIFFTAG_PHOTOMETRIC, &photo);
  bool valid = bits <= 8 && orientation == ORIENTATION_TOPLEFT
               && (photo == PHOTOMETRIC_RGB || photo == PHOTOMETRIC_MINISBLACK || photo == PHOTOMETRIC_MINISWHITE
                   || photo == PHOTOMETRIC_PALETTE)
               && TIFFNumberOfDirectories(tif) == 1;
  TIFFClose(tif);
  if (!valid)
    fail(
        "Merge: TIFF must be single-page, top-left orientation, and at most 8 bits per channel. The source was not "
        "changed.");
}

QByteArray readWholeFile(const QString& path, const char* openError) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly))
    fail(openError);
  return file.readAll();
}

void rejectTransparency(const QImage& source) {
  if (!source.hasAlphaChannel())
    return;
  for (int y = 0; y < source.height(); ++y)
    for (int x = 0; x < source.width(); ++x)
      if (qAlpha(source.pixel(x, y)) < 255)
        fail("Merge: transparent source images are not supported. The source was not changed.");
}

QImage decodeAndRender(const QByteArray& original, const ZoneSet& zones, int originalDpmX, int originalDpmY) {
  QBuffer input;
  input.setData(original);
  input.open(QIODevice::ReadOnly);
  QImage source = ImageLoader::load(input, 0);
  if (source.depth() > 32)
    fail("Merge: high-bit-depth sources are not supported.");
  rejectTransparency(source);
  // The zones were drawn against the page's real resolution, which can differ from the stored one.
  const int storedX = source.dotsPerMeterX();
  const int storedY = source.dotsPerMeterY();
  if (originalDpmX > 0)
    source.setDotsPerMeterX(originalDpmX);
  if (originalDpmY > 0)
    source.setDotsPerMeterY(originalDpmY);
  QImage result = renderFillZonesToSource(source, zones);
  result.setDotsPerMeterX(storedX);
  result.setDotsPerMeterY(storedY);
  return result;
}

QByteArray encodeImage(const QImage& image, const QString& extension) {
  QByteArray encoded;
  QBuffer buffer(&encoded);
  buffer.open(QIODevice::WriteOnly);
  bool written = false;
  if (isTiff(extension))
    written = TiffWriter::writeImage(buffer, image);
  else {
    QImageWriter writer(&buffer, extension == "jpg" ? QByteArray("jpeg") : extension.toLatin1());
    writer.setQuality(100);
    written = writer.write(image);
  }
  if (!written)
    fail("Merge: could not encode the repaired image. Source and zones were not changed.");
  return encoded;
}

// Never overwrite an existing backup: the name carries the time and a random suffix, and
// NewOnly makes the open fail if it exists anyway.
QString writeBackup(const QString& path, const QString& extension, const QByteArray& original) {
  const QString backup = path + ".before-fill-merge-" + QDateTime::currentDateTimeUtc().toString("yyyyMMdd-hhmmss-zzz")
                         + "-" + QUuid::createUuid().toString(QUuid::Id128).left(8) + "." + extension;
  QFile saved(backup);
  if (!saved.open(QIODevice::WriteOnly | QIODevice::NewOnly) || saved.write(original) != original.size()
      || !saved.flush())
    fail("Merge: cannot create a complete backup. Source and zones were not changed.");
  saved.close();
  return backup;
}

void replaceSource(const QString& path, const QByteArray& encoded) {
  QSaveFile output(path);
  output.setDirectWriteFallback(false);
  if (!output.open(QIODevice::WriteOnly) || output.write(encoded) != encoded.size() || !output.commit())
    fail("Merge: atomic source replacement failed. The backup is preserved and fill zones have not been cleared.");
}

// The backup path is set as soon as the backup exists, so a failed replacement still reports it.
void mergeOrThrow(const QString& path,
                  const ZoneSet& zones,
                  int originalDpmX,
                  int originalDpmY,
                  FillZoneMergeResult& result) {
  if (zones.begin() == zones.end())
    fail("Merge: there are no fill zones on this page.");
  const QString extension = QFileInfo(path).suffix().toLower();
  checkSourceFormat(extension);
  if (isTiff(extension))
    checkTiffLayout(path);
  const QByteArray original = readWholeFile(path, "Merge: cannot open source image.");
  const QImage merged = decodeAndRender(original, zones, originalDpmX, originalDpmY);
  const QByteArray encoded = encodeImage(merged, extension);
  if (readWholeFile(path, "Merge: cannot recheck source image.") != original)
    fail("Merge: the source changed during this operation. Nothing was overwritten.");
  result.backupPath = writeBackup(path, extension, original);
  replaceSource(path, encoded);
  ImageLoader::invalidate(path);
}
}  // namespace

FillZoneMergeResult mergeFillZonesIntoSource(const QString& path,
                                             const ZoneSet& zones,
                                             int originalDpmX,
                                             int originalDpmY) {
  FillZoneMergeResult result;
  try {
    mergeOrThrow(path, zones, originalDpmX, originalDpmY, result);
    result.writtenPath = path;
    result.success = true;
  } catch (const std::exception& error) {
    result.error = QString::fromUtf8(error.what());
  }
  return result;
}
}  // namespace output
