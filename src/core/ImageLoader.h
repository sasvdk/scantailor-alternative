// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_CORE_IMAGELOADER_H_
#define SCANTAILOR_CORE_IMAGELOADER_H_
#include <QtGlobal>

class ImageId;
class Dpi;
class QImage;
class QString;
class QIODevice;

class ImageLoader {
 public:
  static void clearCache();
  static quint64 physicalReadCount();
  static quint64 prefetchFinishedCount();
  static quint64 prefetchSkippedCount();
  static quint64 sharedReadWaitCount();
  static int cacheBudgetMiB();
  static QImage loadForProcessing(const ImageId& imageId, const Dpi& dpi);
  static void prefetch(const ImageId& imageId, const Dpi& dpi, const QString& outputPath);
  static void cancelPrefetch();
  static void invalidate(const QString& filePath);
  // Seed the existing bounded cache after writing these pixels losslessly.
  static void cacheWrittenImage(const QString& filePath, const QImage& image);
  static QImage load(const QString& filePath, int pageNum = 0);

  static QImage load(const ImageId& imageId);

  static QImage load(QIODevice& ioDev, int pageNum);
};


#endif
