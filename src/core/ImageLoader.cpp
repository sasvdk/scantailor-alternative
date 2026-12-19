// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "ImageLoader.h"
#include "PerformanceDiagnostics.h"

#include <QFile>
#include <QDir>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QImage>
#include <QCache>
#include <QMutex>
#include <QMutexLocker>
#include <QDateTime>
#include <QElapsedTimer>
#include <QtGui/QImageReader>

#include "ImageId.h"
#include "Dpi.h"
#include "Dpm.h"
#include <imageproc/Grayscale.h>
#include <QThreadPool>
#include <QThread>
#include <QRunnable>
#include <atomic>
#include <future>
#include <stdexcept>
#include <map>
#include <mutex>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#include "JpegReader.h"
#include "PsdReader.h"
#include "TiffReader.h"

QImage ImageLoader::load(const ImageId& imageId) {
  return load(imageId.filePath(), imageId.zeroBasedPage());
}

namespace {
struct DecodedImage {
  QImage image;
  qint64 size;
  QDateTime modified;
};
// Set while loadForProcessing decodes the raw file (1.0.89): that raw image is replaced by the
// processing image right away, so caching it would only push recently viewed pages out first.
thread_local bool rawForProcessing = false;
QMutex decodedMutex;
quint64 cacheGeneration = 0;
QCache<QString, DecodedImage> decodedImages(384 * 1024);  // KiB; adjusted to available memory, at most 1 GiB.
std::atomic<quint64> prefetchGeneration{0};
QThreadPool& prefetchPool() {
  // Constructed after the caches; shutdown waits for the single reader before cache teardown.
  struct ReaderPool : QThreadPool {
    ReaderPool() {
      setMaxThreadCount(1);
      setThreadPriority(QThread::LowPriority);
    }
  };
  static ReaderPool pool;
  return pool;
}
bool allowPrefetch() {
#ifdef Q_OS_WIN
  MEMORYSTATUSEX memory{};
  memory.dwLength = sizeof(memory);
  if (GlobalMemoryStatusEx(&memory))
    return memory.dwMemoryLoad < 80 && memory.ullAvailPhys > 1024ULL * 1024 * 1024;
#endif
  return true;
}
int decodedBudgetKiB() {
  int budget = 384 * 1024;
#ifdef Q_OS_WIN
  MEMORYSTATUSEX memory{};
  memory.dwLength = sizeof(memory);
  if (GlobalMemoryStatusEx(&memory)) {
    if (memory.dwMemoryLoad >= 80 || memory.ullAvailPhys < 1024ULL * 1024 * 1024)
      budget = 192 * 1024;
    else if (memory.ullTotalPhys >= 16ULL * 1024 * 1024 * 1024 && memory.ullAvailPhys >= 4ULL * 1024 * 1024 * 1024)
      budget = 1024 * 1024;
    else if (memory.ullTotalPhys >= 8ULL * 1024 * 1024 * 1024 && memory.ullAvailPhys >= 3ULL * 1024 * 1024 * 1024)
      budget = 768 * 1024;
  }
#endif
  return budget;
}
// Flights are separate from the bounded pixel cache: waiters share the result even
// when it is too large to retain. Never hold either mutex during I/O or waiting.
std::mutex flightMutex;
std::map<QString, std::shared_future<QImage>> flights;
std::atomic<quint64> physicalReads{0}, sharedWaits{0};
// Counted so tests can observe a prefetch ending without parsing a log.
std::atomic<quint64> prefetchFinished{0}, prefetchSkipped{0};
QImage shareImageRequest(const QString& key, const std::function<QImage()>& operation) {
  std::shared_future<QImage> future;
  std::shared_ptr<std::promise<QImage>> producer;
  {
    std::lock_guard<std::mutex> lock(flightMutex);
    auto found = flights.find(key);
    if (found != flights.end()) {
      future = found->second;
      ++sharedWaits;
    } else {
      producer = std::make_shared<std::promise<QImage>>();
      future = producer->get_future().share();
      flights.emplace(key, future);
    }
  }
  if (!producer) {
    PerformanceDiagnostics::Scope timing("image.shared_wait", key);
    auto image = future.get();
    timing.finish("reused");
    return image;
  }
  try {
    producer->set_value(operation());
  } catch (...) {
    producer->set_exception(std::current_exception());
  }
  {
    std::lock_guard<std::mutex> lock(flightMutex);
    flights.erase(key);
  }
  return future.get();
}
QString requestVersion(const QString& path, quint64 generation) {
  const QFileInfo info(path);
  return QString::number(generation) + "|" + QString::number(info.exists()) + "|" + QString::number(info.size()) + "|"
         + QString::number(info.lastModified().toMSecsSinceEpoch());
}
QString cachePath(const QString& path) {
  return QFileInfo(path).absoluteFilePath();
}
}  // namespace
quint64 ImageLoader::physicalReadCount() {
  return physicalReads.load();
}
quint64 ImageLoader::prefetchFinishedCount() {
  return prefetchFinished.load();
}
quint64 ImageLoader::prefetchSkippedCount() {
  return prefetchSkipped.load();
}
quint64 ImageLoader::sharedReadWaitCount() {
  return sharedWaits.load();
}
int ImageLoader::cacheBudgetMiB() {
  QMutexLocker lock(&decodedMutex);
  decodedImages.setMaxCost(decodedBudgetKiB());
  return decodedImages.maxCost() / 1024;
}
void ImageLoader::clearCache() {
  cancelPrefetch();
  QMutexLocker lock(&decodedMutex);
  ++cacheGeneration;
  decodedImages.clear();
}
void ImageLoader::invalidate(const QString& path) {
  QMutexLocker lock(&decodedMutex);
  ++cacheGeneration;
  const auto prefix = cachePath(path) + "|page=";
  for (const auto& key : decodedImages.keys())
    if (key.startsWith(prefix))
      decodedImages.remove(key);
}
void ImageLoader::cacheWrittenImage(const QString& filePath, const QImage& image) {
  if (image.isNull())
    return;
  const qint64 cost = (image.sizeInBytes() + 1023) / 1024;
  if (cost > decodedBudgetKiB())
    return;
  quint64 generation;
  {
    QMutexLocker lock(&decodedMutex);
    generation = cacheGeneration;
    decodedImages.setMaxCost(decodedBudgetKiB());
  }
  const QFileInfo info(filePath);
  if (!info.exists())
    return;
  const QString key = cachePath(filePath) + "|page=0";
  QMutexLocker lock(&decodedMutex);
  if (generation == cacheGeneration)
    decodedImages.insert(key, new DecodedImage{image, info.size(), info.lastModified()}, int(cost));
}
QImage ImageLoader::load(const QString& filePath, const int pageNum) {
  quint64 requestGeneration;
  {
    QMutexLocker lock(&decodedMutex);
    requestGeneration = cacheGeneration;
  }
  const QString flightKey
      = cachePath(filePath) + "|raw=" + QString::number(pageNum) + "|" + requestVersion(filePath, requestGeneration);
  return shareImageRequest(flightKey, [&]() -> QImage {
    quint64 generation;
    {
      QMutexLocker lock(&decodedMutex);
      generation = cacheGeneration;
      decodedImages.setMaxCost(decodedBudgetKiB());
    }
    const QFileInfo before(filePath);
    const QString key = cachePath(filePath) + "|page=" + QString::number(pageNum);
    {
      QMutexLocker lock(&decodedMutex);
      auto* cached = decodedImages.object(key);
      if (cached) {
        if (before.exists() && cached->size == before.size() && cached->modified == before.lastModified()) {
          PerformanceDiagnostics::event("image.cache", 0, "hit", filePath);
          return cached->image;
        }
        decodedImages.remove(key);
      }
    }
    PerformanceDiagnostics::Scope decode(
        filePath.contains("/fill-edit/") || filePath.contains("\\fill-edit\\") ? "editing_base.decode" : "image.decode",
        filePath);
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
      decode.finish("open_failed");
      return QImage();
    }
    ++physicalReads;
    QImage image = load(file, pageNum);
    file.close();
    decode.finish(image.isNull() ? "failed" : "complete", before.size());
    PerformanceDiagnostics::event("image.cache", 0, "miss", filePath);
    const QFileInfo after(filePath);
    if (!image.isNull() && after.exists() && before.size() == after.size()
        && before.lastModified() == after.lastModified()) {
      const qint64 cost = (image.sizeInBytes() + 1023) / 1024;
      if (cost <= decodedBudgetKiB() && !rawForProcessing) {
        QMutexLocker lock(&decodedMutex);
        if (generation == cacheGeneration)
          decodedImages.insert(key, new DecodedImage{image, after.size(), after.lastModified()}, int(cost));
      }
    }
    return image;
  });
}

// Reuse the supported pixel format and project DPI as well as decoded file pixels.
// All variants share one adaptive budget and file metadata validation.
QImage ImageLoader::loadForProcessing(const ImageId& id, const Dpi& dpi) {
  quint64 requestGeneration;
  {
    QMutexLocker lock(&decodedMutex);
    requestGeneration = cacheGeneration;
  }
  const QString flightKey = cachePath(id.filePath()) + "|prepared=" + QString::number(id.zeroBasedPage()) + ","
                            + QString::number(dpi.horizontal()) + "," + QString::number(dpi.vertical()) + "|"
                            + requestVersion(id.filePath(), requestGeneration);
  return shareImageRequest(flightKey, [&]() -> QImage {
    quint64 generation;
    {
      QMutexLocker lock(&decodedMutex);
      generation = cacheGeneration;
      decodedImages.setMaxCost(decodedBudgetKiB());
    }
    const QFileInfo before(id.filePath());
    const QString key = cachePath(id.filePath()) + "|page=" + QString::number(id.zeroBasedPage())
                        + "|processing=" + QString::number(dpi.horizontal()) + "," + QString::number(dpi.vertical());
    {
      QMutexLocker lock(&decodedMutex);
      if (auto* cached = decodedImages.object(key)) {
        if (before.exists() && cached->size == before.size() && cached->modified == before.lastModified()) {
          PerformanceDiagnostics::event("image.processing_cache", 0, "hit", id.filePath());
          return cached->image;
        }

        decodedImages.remove(key);
      }
    }
    PerformanceDiagnostics::Scope preparation("image.prepare", id.filePath());
    QImage image;
    {
      rawForProcessing = true;
      struct Reset {
        ~Reset() { rawForProcessing = false; }
      } reset;
      image = load(id);
    }
    if (image.isNull())
      return image;
    if (((image.format() == QImage::Format_Indexed8) && !image.isGrayscale()) || image.depth() > 8)
      image = image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    else
      image = imageproc::toGrayscale(image);
    const Dpm dpm(dpi);
    if (image.dotsPerMeterX() != dpm.horizontal())
      image.setDotsPerMeterX(dpm.horizontal());
    if (image.dotsPerMeterY() != dpm.vertical())
      image.setDotsPerMeterY(dpm.vertical());
    const QFileInfo after(id.filePath());
    const qint64 cost = (image.sizeInBytes() + 1023) / 1024;
    if (after.exists() && before.size() == after.size() && before.lastModified() == after.lastModified()
        && cost <= decodedBudgetKiB()) {
      QMutexLocker lock(&decodedMutex);
      if (generation == cacheGeneration) {
        // The processing image supersedes its raw-file entry. Keeping both often
        // charges the same pixels twice and evicts recently visited pages.
        decodedImages.remove(cachePath(id.filePath()) + "|page=" + QString::number(id.zeroBasedPage()));
        decodedImages.insert(key, new DecodedImage{image, after.size(), after.lastModified()}, int(cost));
      }
    }
    preparation.finish("complete");
    return image;
  });
}

void ImageLoader::cancelPrefetch() {
  ++prefetchGeneration;
  prefetchPool().clear();
}

namespace {
void recordPrefetchEnd(const QString& stage, std::atomic<quint64>& counter) {
  ++counter;
  PerformanceDiagnostics::event("prefetch.legacy", 0, "measured", stage);
}
}  // namespace

void ImageLoader::prefetch(const ImageId& id, const Dpi& dpi, const QString& outputPath) {
  cancelPrefetch();
  if (!allowPrefetch()) {
    recordPrefetchEnd("prefetch skipped: memory pressure", prefetchSkipped);
    return;
  }
  const auto generation = prefetchGeneration.load();
  prefetchPool().start(QRunnable::create([id, dpi, outputPath, generation] {
                         if (generation != prefetchGeneration.load() || !allowPrefetch()) {
                           PerformanceDiagnostics::event("prefetch", 0, "discarded", id.filePath());
                           return;
                         }
                         try {
                           loadForProcessing(id, dpi);
                           if (generation == prefetchGeneration.load() && allowPrefetch() && !outputPath.isEmpty())
                             load(outputPath);
                           if (generation == prefetchGeneration.load())
                             recordPrefetchEnd("prefetch finished " + id.filePath(), prefetchFinished);
                         } catch (const std::bad_alloc&) {
                           // Speculation must never prevent foreground work on a memory-constrained machine.
                         } catch (const std::exception&) {
                           recordPrefetchEnd("prefetch skipped: unreadable cache or image", prefetchSkipped);
                         }
                       }),
                       -1);
}

QImage ImageLoader::load(QIODevice& ioDev, const int pageNum) {
  if (PsdReader::canRead(ioDev)) {
    if (pageNum != 0)
      return QImage();
    try {
      return PsdReader::readImage(ioDev);
    } catch (const std::runtime_error&) {
      return QImage();
    }  // Match other decoders, including thumbnail workers.
  }
  if (TiffReader::canRead(ioDev)) {
    return TiffReader::readImage(ioDev, pageNum);
  }

  if (pageNum != 0) {
    // Qt can only load the first page of multi-page images.
    return QImage();
  }

  if (JpegReader::canRead(ioDev)) {
    // Same pixels as Qt's plugin, decoded with the SIMD libjpeg-turbo. Files it does not take (CMYK,
    // EXIF rotation, ICC profile, damaged data) come back null and go to QImageReader below.
    QImage fast = JpegReader::readImage(ioDev);
    if (!fast.isNull()) {
      return fast;
    }
  }

  QImage image;
  QImageReader reader(&ioDev);
  reader.setAutoTransform(true);  // Helps with orientation and some formats (issue #20).
  // Issue #98: on some builds Qt may not detect JPG format; force it for .jpg/.jpeg files.
  if (QFile* file = qobject_cast<QFile*>(&ioDev)) {
    const QString ext = QFileInfo(file->fileName()).suffix().toLower();
    if (ext == QStringLiteral("jpg") || ext == QStringLiteral("jpeg")) {
      reader.setFormat("jpeg");
    }
  }
  reader.read(&image);
  return image;
}
