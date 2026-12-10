#include "ComicBookExport.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QPointer>
#include <QTemporaryDir>
#include <QThread>
#include <QThreadPool>

#include "ComicArchive.h"
#include "ComicBook.h"
#include "ImageLoader.h"
#include "ImageMetadata.h"
#include "ImageMetadataLoader.h"

namespace {
QImage loadImage(const QString& path) {
  // Read straight from the file: the page cache is for editing, not for a one-off export.
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return QImage();
  return ImageLoader::load(file, 0);
}

// Whether the file itself states its resolution. Without it the loaded image carries Qt's 96 dpi
// default, which must not end up in the JPG as if it were the scan's resolution.
bool statesDpi(const QString& path) {
  bool known = false;
  ImageMetadataLoader::load(path, [&](const ImageMetadata& metadata) {
    if (!metadata.dpi().isNull()) known = true;
  });
  return known;
}
}  // namespace

ComicBookExport::ComicBookExport(QObject* parent) : QObject(parent) {}

ComicBookExport::~ComicBookExport() {
  if (m_cancel) *m_cancel = true;
}

void ComicBookExport::cancel() {
  if (m_cancel) *m_cancel = true;
}

void ComicBookExport::start(const ComicExportJob& job) {
  if (m_running) return;
  m_running = true;
  m_cancel = std::make_shared<std::atomic<bool>>(false);
  auto cancelled = m_cancel;
  QPointer<ComicBookExport> self(this);
  QThread* thread = QThread::create([job, cancelled, self] {
    auto report = [self](int step, int done, int total, const QString& current) {
      QMetaObject::invokeMethod(qApp, [self, step, done, total, current] {
        if (self) emit self->progress(step, done, total, current);
      }, Qt::QueuedConnection);
    };
    const ComicExportResult result = run(job, *cancelled, report);
    QMetaObject::invokeMethod(qApp, [self, result] {
      if (!self) return;
      self->m_running = false;
      emit self->finished(result);
    }, Qt::QueuedConnection);
  });
  connect(thread, &QThread::finished, thread, &QObject::deleteLater);
  thread->start();
}

ComicExportResult ComicBookExport::run(const ComicExportJob& job, const std::atomic<bool>& cancelled,
                                       const std::function<void(int, int, int, const QString&)>& progress) {
  ComicExportResult result;
  QElapsedTimer clock;
  clock.start();
  if (job.entries.empty()) {
    result.error = QObject::tr("There is nothing to put in the comic book file.");
    return result;
  }

  // Where the JPG files go: a kept folder, or a temporary one next to the comic file.
  std::unique_ptr<QTemporaryDir> temporary;
  QString folder = job.jpgFolder;
  if (folder.isEmpty()) {
    const QString base = QFileInfo(job.archivePath).absolutePath();
    QDir().mkpath(base);
    temporary = std::make_unique<QTemporaryDir>(base + QStringLiteral("/.sta-comic-XXXXXX"));
    if (!temporary->isValid()) {
      result.error = QObject::tr("Could not create a temporary folder in %1.").arg(QDir::toNativeSeparators(base));
      return result;
    }
    folder = temporary->path();
  } else if (!QDir().mkpath(folder)) {
    result.error = QObject::tr("Could not create the folder %1.").arg(QDir::toNativeSeparators(folder));
    return result;
  }

  std::vector<size_t> convertCovers, copyCovers, pages;
  for (size_t i = 0; i < job.entries.size(); ++i) {
    const auto& e = job.entries[i];
    if (e.slot < 0) pages.push_back(i);
    else if (e.copyAsIs) copyCovers.push_back(i);
    else convertCovers.push_back(i);
  }
  result.covers = int(convertCovers.size() + copyCovers.size());
  result.pages = int(pages.size());

  auto target = [&](size_t i) { return folder + QLatin1Char('/') + job.entries[i].name; };
  QString error;
  QMutex errorLock;
  auto fail = [&](const QString& message) {
    QMutexLocker lock(&errorLock);
    if (error.isEmpty()) error = message;
  };
  auto convert = [&](size_t i) {
    const auto& e = job.entries[i];
    const QImage image = loadImage(e.source);
    if (image.isNull()) {
      fail(QObject::tr("Could not read %1.").arg(QDir::toNativeSeparators(e.source)));
      return;
    }
    JpegOptions options = job.jpeg;
    const int stated = comic::statedDpi(e.source);
    if (options.keepDpi && stated <= 0) options.keepDpi = false;  // JFIF "no unit, 1:1"
    if (options.toProjectDpi && job.projectDpi > 0 && stated > 0) options.targetDpi = job.projectDpi;
    QString writeError;
    if (!writeJpegFile(image, target(i), options, &writeError)) fail(writeError);
  };

  // 1. Covers in PSD or TIFF.
  progress(CONVERT_COVERS, 0, int(convertCovers.size()), QString());
  for (size_t k = 0; k < convertCovers.size() && error.isEmpty() && !cancelled; ++k) {
    convert(convertCovers[k]);
    progress(CONVERT_COVERS, int(k + 1), int(convertCovers.size()), QFileInfo(job.entries[convertCovers[k]].source).fileName());
  }
  // 2. Covers in JPG: copied byte for byte.
  progress(COPY_COVERS, 0, int(copyCovers.size()), QString());
  for (size_t k = 0; k < copyCovers.size() && error.isEmpty() && !cancelled; ++k) {
    const size_t i = copyCovers[k];
    QFile::remove(target(i));
    if (!QFile::copy(job.entries[i].source, target(i))) {
      fail(QObject::tr("Could not copy %1.").arg(QDir::toNativeSeparators(job.entries[i].source)));
    }
    progress(COPY_COVERS, int(k + 1), int(copyCovers.size()), QFileInfo(job.entries[i].source).fileName());
  }
  // 3. Pages, in parallel.
  progress(CONVERT_PAGES, 0, int(pages.size()), QString());
  if (error.isEmpty() && !cancelled) {
    QThreadPool pool;
    pool.setMaxThreadCount(std::max(1, QThread::idealThreadCount()));
    std::atomic<int> done{0};
    for (const size_t i : pages) {
      pool.start([&, i] {
        if (cancelled) return;
        {
          QMutexLocker lock(&errorLock);
          if (!error.isEmpty()) return;
        }
        convert(i);
        progress(CONVERT_PAGES, ++done, int(pages.size()), QFileInfo(job.entries[i].source).fileName());
      });
    }
    pool.waitForDone();
  }

  if (cancelled || !error.isEmpty()) {
    result.cancelled = cancelled && error.isEmpty();
    result.error = error;
    result.seconds = clock.elapsed() / 1000.0;
    return result;
  }

  result.jpgFolder = temporary ? QString() : folder;
  result.files = int(job.entries.size());
  if (!job.makeArchive) {
    for (size_t i = 0; i < job.entries.size(); ++i) result.bytes += QFileInfo(target(i)).size();
    result.ok = true;
    result.seconds = clock.elapsed() / 1000.0;
    return result;
  }

  // 4. The archive.
  QDir().mkpath(QFileInfo(job.archivePath).absolutePath());
  ComicArchiveWriter archive(job.cbz ? ComicArchiveWriter::ZIP : ComicArchiveWriter::RAR4, job.archivePath);
  const int total = int(job.entries.size()) + (job.comicInfo.isEmpty() ? 0 : 1);
  progress(ARCHIVE, 0, total, QString());
  if (!archive.open(&error)) {
    result.error = error;
    return result;
  }
  for (size_t i = 0; i < job.entries.size(); ++i) {
    if (cancelled) {
      archive.abort();
      result.cancelled = true;
      result.seconds = clock.elapsed() / 1000.0;
      return result;
    }
    if (!archive.addFile(job.entries[i].name, target(i), &error)) {
      archive.abort();
      result.error = error;
      return result;
    }
    progress(ARCHIVE, int(i + 1), total, job.entries[i].name);
  }
  if (!job.comicInfo.isEmpty() && !archive.addData(QStringLiteral("ComicInfo.xml"), job.comicInfo, QDateTime::currentDateTime(), &error)) {
    archive.abort();
    result.error = error;
    return result;
  }
  if (!archive.finish(&error)) {
    result.error = error;
    return result;
  }
  progress(ARCHIVE, total, total, QString());
  result.ok = true;
  result.archivePath = job.archivePath;
  result.files = total;
  result.bytes = QFileInfo(job.archivePath).size();
  result.seconds = clock.elapsed() / 1000.0;
  return result;
}
