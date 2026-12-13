// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_OUTPUT_OUTPUTFILEWRITES_H_
#define SCANTAILOR_OUTPUT_OUTPUTFILEWRITES_H_

#include <QDir>
#include <QImage>
#include <QString>
#include <QStringList>

namespace output {
/** The TIFF exports of one page and what failed. */
struct ExportWrites {
  bool invalidateParams = false;  // A write failed: the stored output params are dropped.
  QStringList unwrittenFiles;     // Reported to the user as a processing error.

  // A failed write of a non-empty image is recorded in unwrittenFiles.
  // The caller still sets invalidateParams, exactly where it did before.
  bool writeTiff(const QString& path, const QImage& image);
};

// Writes an uncompressed cache TIFF with QSaveFile, then stamps it and updates ImageLoader's cache.
bool writeCacheImage(const QString& path, const QImage& image);

// Removes the other versions "<prefix>-*.tif" (and their ".json" stamps) in dir.
void removeOtherCacheVersions(const QDir& dir, const QString& prefix, const QString& keptPath);
}  // namespace output
#endif  // ifndef SCANTAILOR_OUTPUT_OUTPUTFILEWRITES_H_
