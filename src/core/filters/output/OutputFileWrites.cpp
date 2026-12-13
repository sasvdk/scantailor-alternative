// SPDX-License-Identifier: GPL-3.0-or-later
#include "OutputFileWrites.h"

#include <core/TiffWriter.h>

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include "ImageLoader.h"
#include "filters/output/render/FillEditingCache.h"

namespace output {
namespace {
// TIFFClose closes its supplied QIODevice. Delay that close until QSaveFile's
// explicit commit, which must retain ownership of the open temporary file.
class TiffCacheSaveFile final : public QSaveFile {
 public:
  explicit TiffCacheSaveFile(const QString& path) : QSaveFile(path) {}
  void close() override {}
};
}  // namespace

bool ExportWrites::writeTiff(const QString& path, const QImage& image) {
  const bool written = TiffWriter::writeImage(path, image);
  if (!written && !image.isNull()) {
    unwrittenFiles << path;
  }
  return written;
}

bool writeCacheImage(const QString& path, const QImage& image) {
  TiffCacheSaveFile file(path);
  if (file.open(QIODevice::WriteOnly) && TiffWriter::writeImage(file, image, true) && file.commit()) {
    stampFillEditingCache(path, image.size());
    ImageLoader::invalidate(path);
    ImageLoader::cacheWrittenImage(path, image);
    return true;
  }
  return false;
}

void removeOtherCacheVersions(const QDir& dir, const QString& prefix, const QString& keptPath) {
  for (const auto& old : dir.entryList({prefix + "-*.tif"}, QDir::Files)) {
    if (old != QFileInfo(keptPath).fileName()) {
      const auto obsolete = dir.filePath(old);
      if (QFile::remove(obsolete)) {
        QFile::remove(obsolete + ".json");
      }
    }
  }
}
}  // namespace output
