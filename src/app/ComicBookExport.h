#ifndef SCANTAILOR_APP_COMICBOOKEXPORT_H_
#define SCANTAILOR_APP_COMICBOOKEXPORT_H_

#include <QByteArray>
#include <QObject>
#include <QString>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

#include "JpegWriter.h"

// One run of Tools > Create comic book file (or Convert to JPG only).
struct ComicExportJob {
  struct Entry {
    QString source;         // a finished page (TIFF) or a cover (JPG, PSD, TIFF)
    QString name;           // its name inside the comic, "<project> 001 fc.jpg"
    int slot = -1;          // cover slot, -1 for a page
    bool copyAsIs = false;  // JPG covers are copied byte for byte
  };
  std::vector<Entry> entries;  // in reading order
  JpegOptions jpeg;
  bool makeArchive = true;
  bool cbz = false;
  QString archivePath;
  QString jpgFolder;     // where the JPG files stay (kept, or Convert to JPG only); empty: a temporary folder
  QByteArray comicInfo;  // ComicInfo.xml; empty: none
  int projectDpi = 0;    // for JpegOptions::toProjectDpi; 0: unknown
};

struct ComicExportResult {
  bool ok = false;
  bool cancelled = false;
  QString error;
  QString archivePath, jpgFolder;
  int files = 0, covers = 0, pages = 0;
  qint64 bytes = 0;
  double seconds = 0;
};

// Runs a job on background threads (pages are converted in parallel) and reports progress.
class ComicBookExport : public QObject {
  Q_OBJECT
 public:
  enum Step { CONVERT_COVERS = 0, COPY_COVERS = 1, CONVERT_PAGES = 2, ARCHIVE = 3 };

  explicit ComicBookExport(QObject* parent = nullptr);
  ~ComicBookExport() override;

  void start(const ComicExportJob& job);
  void cancel();
  bool running() const { return m_running; }

  // The same work, on the calling thread (checks and tests).
  static ComicExportResult run(
      const ComicExportJob& job,
      const std::atomic<bool>& cancelled,
      const std::function<void(int step, int done, int total, const QString& current)>& progress);

 signals:
  void progress(int step, int done, int total, const QString& current);
  void finished(const ComicExportResult& result);

 private:
  std::shared_ptr<std::atomic<bool>> m_cancel;
  bool m_running = false;
};

#endif  // SCANTAILOR_APP_COMICBOOKEXPORT_H_
