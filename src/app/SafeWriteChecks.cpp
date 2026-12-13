// SPDX-License-Identifier: GPL-3.0-or-later
// Defaults profiles and comic export files are the user's work: a failed write must report the
// failure and leave the previous file as it was.
#include <QDir>
#include <QFile>
#include <QImage>
#include <QSettings>
#include <QTemporaryDir>
#include <atomic>
#include <iostream>
#include <stdexcept>

#include "Application.h"
#include "ComicBookExport.h"
#include "DefaultParams.h"
#include "DefaultParamsProfileManager.h"

#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#endif

static void require(bool ok, const char* why) {
  if (!ok)
    throw std::runtime_error(why);
}

static void writeBytes(const QString& path, const QByteArray& bytes) {
  QFile file(path);
  require(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), "cannot write a fixture file");
}

static QByteArray readBytes(const QString& path) {
  QFile file(path);
  require(file.open(QIODevice::ReadOnly), "cannot read a file");
  return file.readAll();
}

#ifdef Q_OS_WIN
// Holds a file open the way an image viewer may: others can read and write it, but not replace it.
class ReplaceBlocker {
 public:
  explicit ReplaceBlocker(const QString& path)
      : m_handle(CreateFileW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(path).utf16()),
                             GENERIC_READ,
                             FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr,
                             OPEN_EXISTING,
                             FILE_ATTRIBUTE_NORMAL,
                             nullptr)) {
    require(m_handle != INVALID_HANDLE_VALUE, "cannot hold the file open");
  }
  ~ReplaceBlocker() { CloseHandle(m_handle); }

 private:
  HANDLE m_handle;
};
#endif

static void profileChecks() {
  QTemporaryDir folder;
  require(folder.isValid(), "temporary folder failed");
  DefaultParamsProfileManager profiles(folder.path());
  const auto params = profiles.createDefaultProfile();
  require(profiles.writeProfile(*params, "mine"), "a profile could not be saved");
  DefaultParamsProfileManager::LoadStatus status;
  require(profiles.readProfile("mine", &status) && status == DefaultParamsProfileManager::SUCCESS,
          "a saved profile could not be read back");
  require(QDir(folder.path()).entryList(QDir::Files | QDir::Hidden).size() == 1, "a save left a temporary file");

  // The name makes the target a path in a folder that does not exist: the save must fail loudly.
  require(!profiles.writeProfile(*params, "no-such-folder/mine"), "a failed profile write claimed success");

#ifdef Q_OS_WIN
  const QString path = folder.path() + "/mine.stp";
  const QByteArray before = readBytes(path);
  {
    ReplaceBlocker blocker(path);
    require(!profiles.writeProfile(*params, "mine"), "a profile that could not be replaced claimed success");
  }
  require(readBytes(path) == before, "a failed profile save changed the previous profile");
  require(QDir(folder.path()).entryList(QDir::Files | QDir::Hidden).size() == 1, "a failed save left a temporary file");
#endif
}

static ComicExportJob jobWith(const QString& folder) {
  ComicExportJob job;
  job.makeArchive = false;
  job.jpgFolder = folder;
  return job;
}

static ComicExportJob::Entry entryFor(const QString& source, const QString& name, int slot, bool copyAsIs) {
  ComicExportJob::Entry entry;
  entry.source = source;
  entry.name = name;
  entry.slot = slot;
  entry.copyAsIs = copyAsIs;
  return entry;
}

static ComicExportResult runJob(const ComicExportJob& job) {
  const std::atomic<bool> notCancelled{false};
  return ComicBookExport::run(job, notCancelled, [](int, int, int, const QString&) {});
}

static void exportChecks() {
  QTemporaryDir work;
  require(work.isValid(), "temporary folder failed");
  const QString kept = work.path() + "/kept";
  QDir().mkpath(kept);

  // A cover that cannot be copied must not cost the cover kept from an earlier export.
  writeBytes(kept + "/cover.jpg", "old cover");
  ComicExportJob lostCover = jobWith(kept);
  lostCover.entries.push_back(entryFor(work.path() + "/no-such-cover.jpg", "cover.jpg", 0, true));
  const ComicExportResult lostResult = runJob(lostCover);
  require(!lostResult.ok && !lostResult.error.isEmpty(), "a cover that could not be copied was not reported");
  require(readBytes(kept + "/cover.jpg") == "old cover", "a failed cover copy removed the kept cover");

  // A page that cannot be encoded (libjpeg stops at 65500 pixels) must not cost the kept JPEG.
  QImage tooWide(70000, 1, QImage::Format_RGB32);
  tooWide.fill(Qt::blue);
  require(tooWide.save(work.path() + "/wide.png"), "cannot write the wide fixture image");
  writeBytes(kept + "/page.jpg", "old page");
  ComicExportJob lostPage = jobWith(kept);
  lostPage.entries.push_back(entryFor(work.path() + "/wide.png", "page.jpg", -1, false));
  const ComicExportResult pageResult = runJob(lostPage);
  require(!pageResult.ok && !pageResult.error.isEmpty(), "a page that could not be encoded was not reported");
  require(readBytes(kept + "/page.jpg") == "old page", "a failed JPEG write changed the kept JPEG");

  // The same job with good sources replaces both files.
  QImage fine(16, 16, QImage::Format_RGB32);
  fine.fill(Qt::green);
  require(fine.save(work.path() + "/fine.png") && fine.save(work.path() + "/cover-source.jpg"),
          "cannot write the fixture images");
  ComicExportJob good = jobWith(kept);
  good.entries.push_back(entryFor(work.path() + "/cover-source.jpg", "cover.jpg", 0, true));
  good.entries.push_back(entryFor(work.path() + "/fine.png", "page.jpg", -1, false));
  const ComicExportResult goodResult = runJob(good);
  require(goodResult.ok, "a good export failed");
  require(readBytes(kept + "/cover.jpg") == readBytes(work.path() + "/cover-source.jpg"),
          "the cover was not replaced by the new copy");
  require(QImage(kept + "/page.jpg").width() == 16, "the page JPEG was not replaced");
  require(QDir(kept).entryList(QDir::Files | QDir::Hidden).size() == 2, "an export left temporary files");
}

int main(int argc, char** argv) {
  Application app(argc, argv);
  QTemporaryDir settings;
  QCoreApplication::setOrganizationName("STA-Test");
  QCoreApplication::setApplicationName("safe-write-check");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
  try {
    profileChecks();
    exportChecks();
    std::cout << "Safe write checks passed\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "Safe write check failed: " << e.what() << "\n";
    return 1;
  }
}
