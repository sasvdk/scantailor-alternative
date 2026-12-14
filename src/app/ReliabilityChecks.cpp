// SPDX-License-Identifier: GPL-3.0-or-later
// Reliability checks (1.0.99): project files and output TIFFs are replaced only after a
// complete write, a failed output write reaches the user as a processing error, and a
// project saved by a newer build asks before it opens. Inputs are made in a temporary folder.
// Since 1.0.100 also: the log file, and deleting only what STA itself made in the output folder.
#include <QAbstractButton>
#include <QBuffer>
#include <QDir>
#include <QDomDocument>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <cstring>
#include <functional>
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>

#include "AppLog.h"
#include "Application.h"
#include "ApplicationSettings.h"
#include "ColorSchemeManager.h"
#include "ComicBook.h"
#include "DarkColorScheme.h"
#include "DefaultParams.h"
#include "DefaultParamsProfileManager.h"
#include "FileNameDisambiguator.h"
#include "FilterUiInterface.h"
#include "ImageInfo.h"
#include "ImageLoader.h"
#include "LoadFileTask.h"
#include "OutputFileNameGenerator.h"
#include "PageSelectionAccessor.h"
#include "PageSelectionProvider.h"
#include "PartialProjectPrompt.h"
#include "ProjectOpeningContext.h"
#include "ProjectPages.h"
#include "ProjectReader.h"
#include "ProjectWriter.h"
#include "PropertySet.h"
#include "RecentProjects.h"
#include "SelectedPage.h"
#include "SerializableSpline.h"
#include "StageSequence.h"
#include "ThumbnailPixmapCache.h"
#include "TiffWriter.h"
#include "WorkerThreadPool.h"
#include "Zone.h"
#include "ZoneSet.h"
#include "filters/deskew/Task.h"
#include "filters/fix_orientation/Task.h"
#include "filters/output/FillColorProperty.h"
#include "filters/output/OutputCleanup.h"
#include "filters/output/OutputFileParams.h"
#include "filters/output/Settings.h"
#include "filters/output/Task.h"
#include "filters/page_layout/Task.h"
#include "filters/page_split/Task.h"
#include "filters/select_content/Task.h"
#include "version.h"

namespace {
void require(bool condition, const std::string& message) {
  if (!condition)
    throw std::runtime_error(message);
}

QByteArray readAll(const QString& path) {
  QFile file(path);
  require(file.open(QIODevice::ReadOnly), "Cannot read " + path.toStdString());
  return file.readAll();
}

// Every file in the folder (not in subfolders); a leftover temporary file shows up here.
QStringList filesIn(const QString& dir) {
  return QDir(dir).entryList(QDir::Files | QDir::Hidden | QDir::System, QDir::Name);
}

// Keeps the file open for reading, as STA's decoder or an image viewer does, for \p ms.
// Returns once the file is open.
std::thread holdOpen(const QString& path, int ms) {
  auto opened = std::make_shared<std::promise<void>>();
  auto ready = opened->get_future();
  std::thread holder([path, ms, opened] {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
      opened->set_value();
      return;
    }
    opened->set_value();
    QThread::msleep(ms);
  });
  ready.wait();
  return holder;
}

#ifdef Q_OS_WIN
void setReadOnly(const QString& path, bool readOnly) {
  QFile::setPermissions(path, readOnly ? QFileDevice::ReadOwner | QFileDevice::ReadUser
                                       : QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadUser
                                             | QFileDevice::WriteUser);
}
#endif

std::shared_ptr<ProjectPages> makePages(const QStringList& paths) {
  std::vector<ImageInfo> images;
  for (const QString& path : paths) {
    images.emplace_back(ImageId(path), ImageMetadata(QSize(800, 1000), Dpi(300, 300)), 1, false, false);
  }
  return std::make_shared<ProjectPages>(images, Qt::LeftToRight);
}

int projectSave() {
  QTemporaryDir tmp;
  require(tmp.isValid(), "No temporary folder");
  const QString path = tmp.filePath("book.ScanTailor");
  OutputFileNameGenerator names(std::make_shared<FileNameDisambiguator>(), tmp.filePath("out"), Qt::LeftToRight);
  ProjectWriter two(makePages({tmp.filePath("a.tif"), tmp.filePath("b.tif")}), SelectedPage(), names);
  ProjectWriter three(makePages({tmp.filePath("a.tif"), tmp.filePath("b.tif"), tmp.filePath("c.tif")}), SelectedPage(),
                      names);

  // A normal save writes exactly the project bytes, reads back, and leaves nothing else.
  require(two.write(path, {}), "Normal save failed");
  const QByteArray saved = readAll(path);
  require(saved == two.toBytes(path, {}), "Saved bytes differ from the project bytes");
  QDomDocument doc;
  require(bool(doc.setContent(saved)), "Saved project is not XML");
  ProjectReader reader(doc, path);
  require(reader.success() && reader.pages()->numImages() == 2, "Saved project does not read back");
  require(filesIn(tmp.path()) == QStringList{"book.ScanTailor"}, "Save left a temporary file");
  require(three.write(path, {}) && readAll(path) == three.toBytes(path, {}), "Second save did not replace the file");
  require(two.write(path, {}) && readAll(path) == saved, "Third save did not replace the file");
  std::cout << "normal saves replace the file and leave no temporary file" << std::endl;

#ifdef Q_OS_WIN
  // Windows only: a read-only file and a file held open cannot be replaced there. On macOS and Linux the rename
  // over such a file succeeds, and succeeding is right.
  // A read-only project file: the save fails, the file keeps its bytes.
  setReadOnly(path, true);
  const bool readOnlySaved = three.write(path, {});
  setReadOnly(path, false);
  require(!readOnlySaved, "Save over a read-only file reported success");
  require(readAll(path) == saved, "Failed save changed the read-only file");
  require(filesIn(tmp.path()) == QStringList{"book.ScanTailor"}, "Failed save left a temporary file");
  std::cout << "save over a read-only file fails and keeps the previous file" << std::endl;

  // Another program keeps the file open for longer than the retries wait: the complete
  // temporary file cannot replace it, so the save fails and the old file stays whole.
  {
    std::thread holder = holdOpen(path, 4000);
    const bool heldSaved = three.write(path, {});
    holder.join();
    require(!heldSaved, "Save over a file held open reported success");
  }
  require(readAll(path) == saved, "Failed save changed the file held open");
  require(filesIn(tmp.path()) == QStringList{"book.ScanTailor"}, "Failed replace left a temporary file");
  std::cout << "save while another program holds the file fails and keeps the previous file" << std::endl;
#endif

  // A short hold (a virus scanner, a reader) is waited out.
  {
    std::thread holder = holdOpen(path, 300);
    const bool briefSaved = three.write(path, {});
    holder.join();
    require(briefSaved, "Save did not wait for a brief hold to end");
  }
  require(readAll(path) == three.toBytes(path, {}), "Save after a brief hold wrote other bytes");
  require(filesIn(tmp.path()) == QStringList{"book.ScanTailor"}, "Save after a brief hold left a temporary file");
  std::cout << "save waits out a brief hold" << std::endl;

  // A folder where the file should be: nothing is written.
  QDir(tmp.path()).mkdir("folder.ScanTailor");
  require(!two.write(tmp.filePath("folder.ScanTailor"), {}), "Save over a folder reported success");
  require(filesIn(tmp.path()) == QStringList{"book.ScanTailor"}, "Save over a folder left a file");
  std::cout << "project save checks passed" << std::endl;
  return 0;
}

QImage pattern(int width, int height, int seed) {
  QImage image(width, height, QImage::Format_RGB32);
  for (int y = 0; y < height; ++y) {
    auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
    for (int x = 0; x < width; ++x) {
      line[x] = qRgb((x * 7 + seed) & 0xff, (y * 3 + seed * 5) & 0xff, ((x ^ y) + seed * 11) & 0xff);
    }
  }
  image.setDotsPerMeterX(11811);
  image.setDotsPerMeterY(11811);
  return image;
}

QByteArray encoded(const QImage& image) {
  QBuffer buffer;
  buffer.open(QIODevice::ReadWrite);
  require(TiffWriter::writeImage(buffer, image), "Encoding into memory failed");
  return buffer.data();
}

bool samePixels(const QImage& a, const QImage& b) {
  return !a.isNull() && !b.isNull()
         && a.convertToFormat(QImage::Format_ARGB32) == b.convertToFormat(QImage::Format_ARGB32);
}

int tiffWrite() {
  QTemporaryDir tmp;
  require(tmp.isValid(), "No temporary folder");
  const QString path = tmp.filePath("page.tif");
  const QStringList only{"page.tif"};

  // The file holds exactly the bytes of the TIFF encoder and decodes to the same pixels,
  // for color (in parallel strips), gray and black and white images.
  QImage gray
      = pattern(1500, 1200, 3).convertToFormat(QImage::Format_Grayscale8).convertToFormat(QImage::Format_Indexed8);
  QImage mono = pattern(1500, 1200, 4).convertToFormat(QImage::Format_Mono);
  const QImage color = pattern(1500, 1200, 1);
  for (const QImage& image : {color, gray, mono}) {
    require(TiffWriter::writeImage(path, image), "TIFF write failed");
    QByteArray bytes = encoded(image);
    require(readAll(path) == bytes, "TIFF file bytes differ from the encoder bytes");
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    require(samePixels(ImageLoader::load(path), ImageLoader::load(buffer, 0)), "TIFF file decodes to other pixels");
    require(filesIn(tmp.path()) == only, "TIFF write left a temporary file");
  }
  require(TiffWriter::writeImage(path, color) && samePixels(ImageLoader::load(path), color),
          "Color TIFF does not decode to the written pixels");
  std::cout << "TIFF writes keep the encoder bytes and pixels and leave no temporary file" << std::endl;

  // STA's decode cache read the file just before: the next write still replaces it, and
  // the cache returns the new pixels.
  const QImage first = pattern(1500, 1200, 5), second = pattern(1500, 1200, 6);
  require(TiffWriter::writeImage(path, first), "TIFF write failed");
  require(samePixels(ImageLoader::load(path), first) && samePixels(ImageLoader::load(path), first),
          "Cache read failed");
  require(TiffWriter::writeImage(path, second), "TIFF write after a cached read failed");
  require(samePixels(ImageLoader::load(path), second), "Cache returned the old pixels after a write");
  std::cout << "TIFF write after STA's cache read the file succeeds; cache shows the new pixels" << std::endl;

  // A reader that keeps the file open: a single replace fails on Windows (this is the risk),
  // and the write waits for the reader to finish.
  {
    std::thread holder = holdOpen(path, 400);
    QSaveFile single(path);
    single.open(QIODevice::WriteOnly);
    single.write("x");
    const bool replaced = single.commit();
    std::cout << "single replace while a reader has the file open: " << (replaced ? "succeeded" : "failed")
              << " (error " << int(single.error()) << ")" << std::endl;
    const QImage third = pattern(1500, 1200, 7);
    const bool written = TiffWriter::writeImage(path, third);
    holder.join();
    require(written, "TIFF write did not wait for a reader to close the file");
    require(samePixels(ImageLoader::load(path), third), "TIFF write after a reader wrote other pixels");
    require(filesIn(tmp.path()) == only, "TIFF write after a reader left a temporary file");
  }
  std::cout << "TIFF write waits out a reader that holds the file" << std::endl;

#ifdef Q_OS_WIN
  // Failed writes keep the previous file byte for byte and leave no temporary file. Windows only, as above.
  const QByteArray previous = readAll(path);
  {
    std::thread holder = holdOpen(path, 5000);
    const bool written = TiffWriter::writeImage(path, pattern(1500, 1200, 8));
    holder.join();
    require(!written, "TIFF write over a file held open reported success");
  }
  require(readAll(path) == previous, "Failed TIFF write changed the file held open");
  require(filesIn(tmp.path()) == only, "Failed TIFF replace left a temporary file");
  setReadOnly(path, true);
  const bool readOnlyWritten = TiffWriter::writeImage(path, pattern(1500, 1200, 9));
  setReadOnly(path, false);
  require(!readOnlyWritten, "TIFF write over a read-only file reported success");
  require(readAll(path) == previous, "Failed TIFF write changed the read-only file");
  require(filesIn(tmp.path()) == only, "Failed TIFF write left a temporary file");
#endif
  QDir(tmp.path()).mkdir("folder.tif");
  require(!TiffWriter::writeImage(tmp.filePath("folder.tif"), first), "TIFF write over a folder reported success");
  require(filesIn(tmp.path()) == only, "TIFF write over a folder left a file");
  std::cout << "TIFF write checks passed" << std::endl;
  return 0;
}

class AllPages : public PageSelectionProvider {
 public:
  PageSequence pages;
  PageSequence allPages() const override { return pages; }
  std::set<PageId> selectedPages() const override { return {}; }
  std::vector<PageRange> selectedRanges() const override { return {}; }
};

class Ui : public FilterUiInterface {
 public:
  std::unique_ptr<QWidget> image;
  void setOptionsWidget(FilterOptionsWidget*, Ownership) override {}
  void setImageWidget(QWidget* widget, Ownership, DebugImages*, bool) override { image.reset(widget); }
  void invalidateThumbnail(const PageId&) override {}
  void invalidateAllThumbnails() override {}
  std::shared_ptr<AbstractCommand<void>> relinkingDialogRequester() override { return {}; }
};

FilterResultPtr runTask(const BackgroundTaskPtr& task) {
  WorkerThreadPool workers;
  FilterResultPtr delivered;
  QObject::connect(&workers, &WorkerThreadPool::taskResult,
                   [&](const BackgroundTaskPtr&, const FilterResultPtr& result) { delivered = result; });
  workers.submitTask(task);
  QElapsedTimer timer;
  timer.start();
  while (!delivered && timer.elapsed() < 60000) {
    QCoreApplication::processEvents();
    QThread::msleep(2);
  }
  workers.shutdown();
  QCoreApplication::processEvents();
  require(bool(delivered), "No result from the worker within 60 seconds");
  return delivered;
}

QString panelText(const FilterResultPtr& result) {
  Ui ui;
  result->updateUI(&ui);
  QString text;
  if (ui.image) {
    for (auto* label : ui.image->findChildren<QLabel*>())
      text += label->text() + "\n";
  }
  return text;
}

QStringList panelButtons(const FilterResultPtr& result) {
  Ui ui;
  result->updateUI(&ui);
  QStringList texts;
  if (ui.image) {
    for (auto* button : ui.image->findChildren<QPushButton*>())
      texts << button->text();
  }
  texts.sort();
  return texts;
}

// A texture fill zone on a page whose color mode cannot take it throws a texture fill error: the page
// fails with the texture fill reason and offers the way back to solid fills (and only that: the zones
// cannot be edited in this mode, and no overlapping source is to blame).
void requireTextureFillFails(StageSequence& stages,
                             const PageId& page,
                             const std::function<BackgroundTaskPtr()>& makeTask) {
  const auto settings = stages.outputFilter()->settings();
  const auto original = settings->getParams(page);
  auto params = original;
  auto color = params.colorParams();
  color.setColorMode(output::PAPER_GRAYSCALE);
  params.setColorParams(color);
  settings->setParams(page, params);
  PropertySet props;
  props.locateOrCreate<output::FillColorProperty>()->setTextureEnabled(true);
  ZoneSet zones;
  zones.add(Zone(SerializableSpline(QPolygonF(QRectF(20, 20, 40, 40))), props));
  settings->setFillZones(page, zones);

  const FilterResultPtr result = runTask(makeTask());
  require(result->failed() && result->filter() == stages.outputFilter(), "A texture fill error was not reported");
  require(result->failure().reason == PageFailureReason::TextureFill, "A texture fill error has another reason");
  require(panelText(result).contains("Texture fill requires"), "The texture fill message changed");
  require(panelButtons(result) == QStringList({"Switch texture zones on this page back to solid fill"}),
          "The texture fill error offers other buttons: " + panelButtons(result).join(" | ").toStdString());
  settings->setFillZones(page, ZoneSet());
  settings->setParams(page, original);
  std::cout << "a texture fill error fails the page with its reason and offers solid fill" << std::endl;
}

// A required paper background that cannot be loaded fails the page, even though the Output stage
// reports it and an older output file is still on disk. The old file must stay untouched.
void requireMissingTextureFails(StageSequence& stages,
                                const PageId& page,
                                const QString& outPath,
                                const std::function<BackgroundTaskPtr()>& makeTask) {
  const auto settings = stages.outputFilter()->settings();
  const auto original = settings->getParams(page);
  const QByteArray before = readAll(outPath);
  require(!before.isEmpty(), "No earlier output to protect");

  auto params = original;
  auto color = params.colorParams();
  color.setColorMode(output::PAPER_GRAYSCALE);
  auto common = color.colorCommonOptions();
  auto restoration = common.paperRestoration();
  restoration.enabled = true;
  common.setPaperRestoration(restoration);
  auto texture = common.paperTexture();
  texture.enabled = true;
  texture.skip = false;
  texture.first = QDir::toNativeSeparators(QFileInfo(outPath).absolutePath() + "/missing-paper.png");
  common.setPaperTexture(texture);
  color.setColorCommonOptions(common);
  params.setColorParams(color);
  settings->setParams(page, params);
  const auto originalBackgrounds = settings->projectBackgrounds();
  settings->setProjectBackgrounds(texture);

  const FilterResultPtr result = runTask(makeTask());
  require(result->failed(), "A missing paper background was not reported as a failed page");
  require(result->filter() == stages.outputFilter(), "The paper background error is not the Output stage's");
  require(!reachedStage(result, stages.outputFilter()), "A missing paper background counted as an output");
  require(panelText(result).contains("missing-paper.png"), "The error panel does not name the paper background");
  require(result->failure().reason == PageFailureReason::PaperBackgroundMissing
              && result->failure().detail.contains("missing-paper.png"),
          "A missing paper background is not reported with its reason and file");
  require(readAll(outPath) == before, "A failed page changed the older output file");
  settings->setParams(page, original);
  settings->setProjectBackgrounds(originalBackgrounds);
  std::cout << "a missing paper background fails the page and keeps the older output" << std::endl;
}

int outputWriteError() {
  QTemporaryDir tmp;
  require(tmp.isValid(), "No temporary folder");
  const QString source = tmp.filePath("page.tif");
  QImage scan(800, 1000, QImage::Format_Grayscale8);
  scan.fill(235);
  for (int row = 0; row < 12; ++row) {
    for (int y = 120 + row * 60; y < 150 + row * 60; ++y) {
      std::memset(scan.scanLine(y) + 100, 20, 600);
    }
  }
  scan.setDotsPerMeterX(11811);
  scan.setDotsPerMeterY(11811);
  require(TiffWriter::writeImage(source, scan), "Source fixture");
  const QString outDir = tmp.filePath("out");
  QDir().mkpath(outDir + "/cache");

  auto pages = makePages({source});
  auto provider = std::make_shared<AllPages>();
  provider->pages = pages->toPageSequence(PAGE_VIEW);
  const PageInfo page = provider->pages.pageAt(0);
  StageSequence stages(pages, PageSelectionAccessor(provider));
  auto thumbs = std::make_shared<ThumbnailPixmapCache>(tmp.filePath("thumbs"), QSize(200, 200), 50, 50);
  OutputFileNameGenerator names(std::make_shared<FileNameDisambiguator>(), outDir, Qt::LeftToRight);
  const QString outPath = names.filePathFor(page.id());
  auto pageTask = [&] {
    auto output = stages.outputFilter()->createTask(page.id(), thumbs, names, true, false);
    auto layout = stages.pageLayoutFilter()->createTask(page.id(), output, true, false);
    auto content = stages.selectContentFilter()->createTask(page.id(), layout, true, false);
    auto deskew = stages.deskewFilter()->createTask(page.id(), content, true, false);
    auto split = stages.pageSplitFilter()->createTask(page, deskew, true, false);
    auto orientation = stages.fixOrientationFilter()->createTask(page.id(), split, true);
    return std::make_shared<LoadFileTask>(BackgroundTask::BATCH, page, thumbs, pages, orientation);
  };
  auto outputs = [&] { return filesIn(outDir); };
  const QStringList onlyOutput{QFileInfo(outPath).fileName()};

  // A first export, then an export over it while STA's cache holds the decoded output.
  auto result = runTask(pageTask());
  require(reachedStage(result, stages.outputFilter()) && QFileInfo(outPath).isFile(), "First export failed");
  const QImage exported = ImageLoader::load(outPath);
  require(!exported.isNull() && outputs() == onlyOutput, "First export left other files");
  stages.outputFilter()->settings()->removeOutputParams(page.id());
  result = runTask(pageTask());
  require(reachedStage(result, stages.outputFilter()), "Export over an existing output failed");
  require(samePixels(ImageLoader::load(outPath), exported), "Export over an existing output changed pixels");
  require(outputs() == onlyOutput, "Export over an existing output left a temporary file");
  std::cout << "export over an existing output with a warm cache succeeds, same pixels" << std::endl;
  require(!result->failed(), "A good export was reported as failed");
  requireMissingTextureFails(stages, page.id(), outPath, pageTask);
  requireTextureFillFails(stages, page.id(), pageTask);

  // The output cannot be written: a processing error that names the file. A result
  // without a filter also stops batch processing (MainWindow::pageResult).
  QFile::remove(outPath);
  require(QDir().mkdir(outPath), "Cannot block the output path");
  stages.outputFilter()->settings()->removeOutputParams(page.id());
  result = runTask(pageTask());
  require(!result->filter() && result->failed(), "Failed output write was not reported as a processing error");
  const QString text = panelText(result);
  std::cout << "error panel: " << text.toStdString() << std::endl;
  require(text.contains(QDir::toNativeSeparators(outPath)), "Error panel does not name the output file");
  require(!stages.outputFilter()->settings()->getOutputParams(page.id()), "Stored output params were kept");
  require(result->failure().reason == PageFailureReason::WriteFailed
              && QDir::fromNativeSeparators(result->failure().detail) == outPath,
          "A failed output write is not reported as a write failure naming the file");
  std::cout << "failed output write reported as a processing error naming the file" << std::endl;

  // Anything thrown that is not a std::exception is reported too; the process stays alive.
  class ThrowAnything : public BackgroundTask {
   public:
    ThrowAnything() : BackgroundTask(BATCH) {}
    FilterResultPtr operator()() override { throw 42; }
  };
  result = runTask(std::make_shared<ThrowAnything>());
  require(!result->filter() && result->failed() && panelText(result).contains("An unexpected error occurred."),
          "Non-standard exception not reported as a processing error");
  require(result->failure().reason == PageFailureReason::Unexpected, "An unexpected error has another reason");

  // A scan that cannot be loaded is a failed page as well.
  QFile::remove(source);
  result = runTask(pageTask());
  require(!result->filter() && result->failed(), "A missing scan was not reported as a failed page");
  require(result->failure().reason == PageFailureReason::ScanMissing
              && QDir::fromNativeSeparators(result->failure().detail) == source,
          "A missing scan is not reported with its reason and file");
  std::cout << "output write error checks passed" << std::endl;
  return 0;
}

struct Opening {
  bool opened = false;
  bool asked = false;
  QString question;
};

// Opens through ProjectOpeningContext, as every way of opening a project in MainWindow does,
// and answers a newer-version warning with \p answer.
Opening openProject(const QString& path, const QDomDocument& doc, QMessageBox::StandardButton answer) {
  Opening outcome;
  QTimer answering;
  answering.setInterval(5);
  QObject::connect(&answering, &QTimer::timeout, [&] {
    auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
    if (!box)
      return;
    outcome.asked = true;
    outcome.question = box->objectName() + ": " + box->text();
    if (QAbstractButton* button = box->button(answer)) {
      button->click();
    } else {
      box->reject();
    }
  });
  answering.start();
  auto* context = new ProjectOpeningContext(nullptr, path, doc);
  QObject::connect(context, &ProjectOpeningContext::done, [&](ProjectOpeningContext*) { outcome.opened = true; });
  context->proceed();
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  answering.stop();
  return outcome;
}

// Format version 3 (ScanTailor Advanced 1.0.x and 1.1.x) opens like version 4; other versions
// are refused with the message about the application version, and nothing opens.
void checkFormatVersions(const QString& path, const QByteArray& savedBytes) {
  const auto withVersion = [&](const QString& version) {
    QDomDocument doc;
    doc.setContent(savedBytes);
    QDomElement root = doc.documentElement();
    root.setAttribute("version", version);
    root.removeAttribute("staRevision");
    root.removeAttribute("staVersion");
    return doc;
  };
  Opening outcome = openProject(path, withVersion("3"), QMessageBox::Cancel);
  require(outcome.opened && !outcome.asked, "A version 3 project did not open quietly");
  for (const char* refused : {"2", "5", "abc"}) {
    outcome = openProject(path, withVersion(refused), QMessageBox::Ok);
    require(!outcome.opened && outcome.asked && outcome.question.contains("not compatible"),
            std::string("A project of version ") + refused + " was not refused as incompatible");
  }
  std::cout << "format version 3 opens; versions 2, 5 and text are refused" << std::endl;
}

// A saved Default Params profile of format version 3 loads; the dialog offers to remove a
// profile it calls incompatible, so a wrong refusal costs the user the profile.
void checkProfileVersions(const QString& folder) {
  const DefaultParamsProfileManager profiles(folder);
  require(profiles.writeProfile(DefaultParams(), "old"), "Profile fixture");
  const QString profilePath = QDir(folder).filePath("old.stp");
  const QByteArray written = readAll(profilePath);
  require(written.contains("version=\"4\""), "A profile is no longer written as version 4");
  const auto statusWithVersion = [&](const QByteArray& version) {
    QByteArray changed = written;
    changed.replace("version=\"4\"", "version=\"" + version + "\"");
    QFile file(profilePath);
    require(file.open(QIODevice::WriteOnly) && file.write(changed) == changed.size(), "Profile fixture rewrite");
    file.close();
    DefaultParamsProfileManager::LoadStatus status = DefaultParamsProfileManager::IO_ERROR;
    const bool loaded = profiles.readProfile("old", &status) != nullptr;
    require(loaded == (status == DefaultParamsProfileManager::SUCCESS), "Profile status and result disagree");
    return status;
  };
  require(statusWithVersion("3") == DefaultParamsProfileManager::SUCCESS, "A version 3 profile did not load");
  require(statusWithVersion("4") == DefaultParamsProfileManager::SUCCESS, "A version 4 profile did not load");
  for (const char* refused : {"2", "5", "abc"}) {
    require(statusWithVersion(refused) == DefaultParamsProfileManager::INCOMPATIBLE_VERSION_ERROR,
            std::string("A profile of version ") + refused + " was not refused as incompatible");
  }
  std::cout << "profiles: version 3 and 4 load; versions 2, 5 and text are refused" << std::endl;
}

int projectRevision() {
  QTemporaryDir tmp;
  require(tmp.isValid(), "No temporary folder");
  const QString path = tmp.filePath("book.ScanTailor");
  OutputFileNameGenerator names(std::make_shared<FileNameDisambiguator>(), tmp.filePath("out"), Qt::LeftToRight);
  ProjectWriter writer(makePages({tmp.filePath("a.tif"), tmp.filePath("b.tif")}), SelectedPage(), names);
  require(writer.write(path, {}), "Project fixture");
  const QByteArray bytes = readAll(path);
  QDomDocument saved;
  require(bool(saved.setContent(bytes)), "Project fixture is not XML");
  const QDomElement root = saved.documentElement();
  require(root.attribute("version") == QString::number(PROJECT_VERSION), "Project version changed");
  require(root.attribute("staRevision") == QString::number(STA_PROJECT_REVISION), "Revision not saved");
  require(root.attribute("staVersion") == QStringLiteral(VERSION), "Saving version not saved");
  ProjectReader current(saved, path);
  require(current.success() && current.staRevision() == STA_PROJECT_REVISION
              && current.savedByVersion() == QStringLiteral(VERSION) && !current.savedByNewerBuild(),
          "Revision does not read back");
  std::cout << "saved project carries revision " << STA_PROJECT_REVISION << " and version " << VERSION << std::endl;

  auto withRoot = [&](const std::function<void(QDomElement&)>& change) {
    QDomDocument doc;
    doc.setContent(bytes);
    QDomElement el = doc.documentElement();
    change(el);
    return doc;
  };
  const QDomDocument older = withRoot([](QDomElement& el) {
    el.removeAttribute("staRevision");
    el.removeAttribute("staVersion");
  });
  ProjectReader olderReader(older, path);
  require(olderReader.success() && olderReader.staRevision() == 0 && olderReader.savedByVersion().isEmpty()
              && !olderReader.savedByNewerBuild(),
          "A project without a revision does not read as revision 0");

  Opening outcome = openProject(path, older, QMessageBox::Cancel);
  require(outcome.opened && !outcome.asked, "Project without a revision did not open quietly");
  outcome = openProject(path, saved, QMessageBox::Cancel);
  require(outcome.opened && !outcome.asked, "Project of the same revision did not open quietly");
  std::cout << "revision 0 and the same revision open without a question" << std::endl;
  checkFormatVersions(path, bytes);
  checkProfileVersions(tmp.filePath("profiles"));

  const QDomDocument newer = withRoot([](QDomElement& el) {
    el.setAttribute("staRevision", STA_PROJECT_REVISION + 1);
    el.setAttribute("staVersion", "9.9.9");
  });
  ProjectReader newerReader(newer, path);
  require(newerReader.success() && newerReader.savedByNewerBuild(), "Higher revision not detected");
  outcome = openProject(path, newer, QMessageBox::Cancel);
  std::cout << "question: " << outcome.question.toStdString() << std::endl;
  require(outcome.asked && !outcome.opened, "Cancel on the newer-version warning still opened the project");
  require(outcome.question.startsWith("newerProjectWarning") && outcome.question.contains("9.9.9")
              && outcome.question.contains(QStringLiteral(VERSION)),
          "Warning does not name both versions");
  require(readAll(path) == bytes, "Cancel changed the project file");
  outcome = openProject(path, newer, QMessageBox::Open);
  require(outcome.asked && outcome.opened, "Open anyway on the newer-version warning did not open the project");

  const QDomDocument newerUnnamed = withRoot([](QDomElement& el) {
    el.setAttribute("staRevision", STA_PROJECT_REVISION + 5);
    el.removeAttribute("staVersion");
  });
  outcome = openProject(path, newerUnnamed, QMessageBox::Cancel);
  require(outcome.asked && !outcome.opened && outcome.question.contains(QStringLiteral(VERSION))
              && !outcome.question.contains("9.9.9"),
          "Warning for a newer project without a version is wrong");
  std::cout << "project revision checks passed" << std::endl;
  return 0;
}
// Answers the next question box (timer-driven) by the role of the button, and returns what ask() decided.
PartialProjectPrompt::Choice askAndAnswer(QMessageBox::ButtonRole role, QString* question) {
  QTimer answering;
  answering.setInterval(5);
  QObject::connect(&answering, &QTimer::timeout, [&] {
    auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
    if (!box)
      return;
    *question = box->objectName() + ": " + box->text();
    for (QAbstractButton* button : box->buttons()) {
      if (box->buttonRole(button) == role) {
        button->click();
        return;
      }
    }
    box->reject();
  });
  answering.start();
  return PartialProjectPrompt::ask(nullptr, 3);
}

// A project that is opened with records left out says so, and asks before the same file is saved over.
int skippedRecords() {
  QTemporaryDir tmp;
  require(tmp.isValid(), "No temporary folder");
  const QString path = tmp.filePath("book.ScanTailor");
  OutputFileNameGenerator names(std::make_shared<FileNameDisambiguator>(), tmp.filePath("out"), Qt::LeftToRight);
  ProjectWriter writer(makePages({tmp.filePath("a.tif"), tmp.filePath("b.tif")}), SelectedPage(), names);
  require(writer.write(path, {}), "Project fixture");
  QDomDocument complete;
  require(bool(complete.setContent(readAll(path))), "Project fixture is not XML");
  QDomDocument damaged;
  damaged.setContent(readAll(path));
  QDomElement badPage = damaged.createElement("page");
  badPage.setAttribute("id", 9999);
  badPage.setAttribute("imageId", 8888);
  badPage.setAttribute("subPage", "single");
  damaged.documentElement().namedItem("pages").appendChild(badPage);

  Opening outcome = openProject(path, complete, QMessageBox::Cancel);
  require(outcome.opened && !outcome.asked, "A complete project did not open quietly");
  outcome = openProject(path, damaged, QMessageBox::Cancel);
  std::cout << "question: " << outcome.question.toStdString() << std::endl;
  require(outcome.asked && !outcome.opened, "Cancel on the skipped-records warning still opened the project");
  require(outcome.question.startsWith("skippedRecordsWarning") && outcome.question.contains("1 record"),
          "The warning does not say how many records were left out");
  outcome = openProject(path, damaged, QMessageBox::Open);
  require(outcome.asked && outcome.opened, "Open anyway on the skipped-records warning did not open the project");

  QString question;
  require(askAndAnswer(QMessageBox::DestructiveRole, &question) == PartialProjectPrompt::Choice::Overwrite,
          "The Overwrite button did not mean Overwrite");
  require(question.startsWith("partialProjectOverwrite") && question.contains("3 record"),
          "The save question does not say how many records were left out");
  require(askAndAnswer(QMessageBox::AcceptRole, &question) == PartialProjectPrompt::Choice::SaveAs,
          "The Save As button did not mean Save As");
  require(askAndAnswer(QMessageBox::RejectRole, &question) == PartialProjectPrompt::Choice::Cancel,
          "The Cancel button did not mean Cancel");
  std::cout << "skipped records checks passed" << std::endl;
  return 0;
}

// The log file (1.0.100): one line per entry, Qt warnings included, safe from several threads,
// never more than two files, and never a failure when it cannot be written.
int appLog() {
  QTemporaryDir temp;
  require(temp.isValid(), "No temporary folder");
  AppLog::write("info", "dropped: the log is not started yet");
  require(AppLog::filePath().isEmpty(), "The log has a path before it is started");

  const QString folder = temp.path() + "/config/sub";
  AppLog::start(folder);
  const QString path = AppLog::filePath();
  require(QFileInfo(path).absolutePath() == QDir(folder).absolutePath(), "The log is not in the given folder");
  AppLog::write("info", "first line");
  AppLog::write("error", "two\nlines");
  qWarning("a Qt warning %d", 7);
  qDebug("a debug message");
  const QString text = QString::fromUtf8(readAll(path));
  require(text.contains(" info: first line\n"), "The info line is missing");
  require(text.contains(" error: two | lines\n"), "A line break inside an entry is not flattened");
  require(text.contains(" warning: Qt: a Qt warning 7\n"), "The Qt warning is missing");
  require(!text.contains("a debug message"), "Debug messages must not be logged");
  require(text.count('\n') == 3, "Each entry must be exactly one line");

  std::vector<std::thread> writers;
  for (int t = 0; t < 8; ++t) {
    writers.emplace_back([t] {
      for (int i = 0; i < 50; ++i) {
        AppLog::write("info", QString("thread %1 entry %2").arg(t).arg(i));
      }
    });
  }
  for (std::thread& writer : writers) {
    writer.join();
  }
  const QStringList lines = QString::fromUtf8(readAll(path)).split('\n', Qt::SkipEmptyParts);
  require(lines.size() == 3 + 8 * 50, "Entries were lost or torn when several threads wrote");
  for (const QString& line : lines) {
    require(line.size() > 24 && line[4] == '-' && line[10] == ' ' && line[13] == ':',
            "An entry does not start with its time: " + line.toStdString());
  }

  AppLog::setMaxBytes(2000);
  for (int i = 0; i < 200; ++i) {
    AppLog::write("info", QString("filling the log, entry %1 with some more text to make it longer").arg(i));
  }
  require(QFileInfo::exists(folder + "/ScanTailor-Alternative.1.log"), "The full log was not put aside");
  require(QFileInfo(path).size() < 2000 + 300, "The current log grew past its limit");
  require(filesIn(folder).size() == 2, "There must never be more than two log files");

  // A folder that cannot exist: logging does nothing, and does not fail.
  const QString blocker = temp.path() + "/a-file";
  QFile file(blocker);
  require(file.open(QIODevice::WriteOnly) && file.write("x") == 1, "Cannot write the blocking file");
  file.close();
  AppLog::start(blocker + "/under-a-file");
  AppLog::write("error", "nowhere to go");
  require(readAll(blocker) == "x", "The blocking file was changed");

  std::cout << "app log checks passed" << std::endl;
  return 0;
}

// Deleting in the output folder (1.0.100): only STA's own cache folders and only the output
// file STA wrote; everything else stays.
int outputCleanup() {
  QTemporaryDir temp;
  require(temp.isValid(), "No temporary folder");
  const QString out = temp.path() + "/out";
  const auto makeFile = [](const QString& path) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    require(file.open(QIODevice::WriteOnly) && file.write("x") == 1, "Cannot write " + path.toStdString());
  };
  makeFile(out + "/cache/thumbs/a.png");
  makeFile(out + "/cache/fill-edit/a.tif");
  makeFile(out + "/cache/paper-base/b.tif");
  makeFile(out + "/cache/tone-base-v2/c.tif");
  makeFile(out + "/cache/speckles/d.tif");
  makeFile(out + "/cache/my-documents/letter.txt");   // not a folder STA makes
  makeFile(out + "/cache/automask/nested/deep.txt");  // STA's name, but it holds a folder
  makeFile(out + "/page-000.tif");

  QStringList left = output::cleanup::clearEditingCache(out);
  left.sort();
  require(left == QStringList({"automask", "my-documents"}), "Wrong folders reported as left alone");
  for (const char* gone : {"fill-edit", "paper-base", "tone-base-v2", "speckles"}) {
    require(!QFileInfo::exists(out + "/cache/" + gone), std::string("Cache folder not removed: ") + gone);
  }
  for (const char* kept :
       {"/cache/thumbs/a.png", "/cache/my-documents/letter.txt", "/cache/automask/nested/deep.txt", "/page-000.tif"}) {
    require(QFileInfo::exists(out + kept), std::string("Deleted, but it had to stay: ") + kept);
  }
  require(output::cleanup::clearEditingCache(temp.path() + "/missing").isEmpty(), "A missing folder must be no error");

  const QString page = out + "/page-001.tif";
  makeFile(page);
  require(!output::cleanup::removeOwnOutputFile(page, nullptr) && QFileInfo::exists(page),
          "A file STA has no record of was deleted");
  const output::OutputFileParams asWritten{QFileInfo(page)};
  {
    QFile file(page);
    require(file.open(QIODevice::Append) && file.write("changed") == 7, "Cannot change the output file");
  }
  require(!output::cleanup::removeOwnOutputFile(page, &asWritten) && QFileInfo::exists(page),
          "A file changed after STA wrote it was deleted");
  const output::OutputFileParams current{QFileInfo(page)};
  require(output::cleanup::removeOwnOutputFile(page, &current) && !QFileInfo::exists(page),
          "The file STA wrote was not deleted");
  require(output::cleanup::removeOwnOutputFile(out + "/absent.tif", nullptr), "A missing file must count as gone");
  const QString folderPath = out + "/folder.tif";
  QDir().mkpath(folderPath);
  const output::OutputFileParams folderRecord{QFileInfo(folderPath)};
  require(!output::cleanup::removeOwnOutputFile(folderPath, &folderRecord) && QFileInfo::exists(folderPath),
          "A folder at the output path was deleted");

  std::cout << "output cleanup checks passed" << std::endl;
  return 0;
}

// The settings keys (1.0.101): every preference lives behind ApplicationSettings, and the key names stay the ones
// earlier builds wrote, so a user's settings file keeps working. Each accessor is checked in both directions: typed
// write then raw read of the legacy key, and raw write then typed read.
void requireRaw(QSettings& raw, const QString& key, const QString& expected) {
  require(raw.contains(key), "The legacy key is missing: " + key.toStdString());
  const QString actual = raw.value(key).toString();
  require(actual == expected, "Key " + key.toStdString() + " holds '" + actual.toStdString() + "', expected '"
                                  + expected.toStdString() + "'");
}

void requireAbsent(QSettings& raw, const QString& key) {
  require(!raw.contains(key), "The key should not exist: " + key.toStdString());
}

void checkWindowKeys(ApplicationSettings& settings, QSettings& raw) {
  // A first run has no stored value: the window starts maximized.
  require(!settings.wasMainWindowNormal(), "A missing mainWindow/maximized must not count as normal");
  settings.setMainWindowMaximized(false);
  requireRaw(raw, "mainWindow/maximized", "false");
  require(settings.wasMainWindowNormal(), "maximized=false must count as normal");
  settings.setMainWindowMaximized(true);
  requireRaw(raw, "mainWindow/maximized", "true");
  require(!settings.wasMainWindowNormal(), "maximized=true must not count as normal");
  raw.setValue("mainWindow/maximized", false);
  require(settings.wasMainWindowNormal(), "A raw maximized=false is not read back");

  const QByteArray geometry("geometry-bytes");
  settings.setMainWindowNonMaximizedGeometry(geometry);
  require(raw.value("mainWindow/nonMaximizedGeometry").toByteArray() == geometry, "Geometry key not written");
  raw.setValue("mainWindow/nonMaximizedGeometry", QByteArray("other"));
  require(settings.getMainWindowNonMaximizedGeometry() == QByteArray("other"), "Geometry not read back");

  require(settings.getFiltersPanelWidth() == 0 && settings.getThumbnailsPanelWidth() == 0, "Panel width default");
  settings.setFiltersPanelWidth(301);
  settings.setThumbnailsPanelWidth(202);
  requireRaw(raw, "mainWindow/filtersPanelWidth", "301");
  requireRaw(raw, "mainWindow/thumbnailsPanelWidth", "202");
  raw.setValue("mainWindow/filtersPanelWidth", 411);
  raw.setValue("mainWindow/thumbnailsPanelWidth", 212);
  require(settings.getFiltersPanelWidth() == 411 && settings.getThumbnailsPanelWidth() == 212,
          "Panel widths not read back");

  require(settings.getStagePanelWidth("en_US/1.0.101") == 0, "Stage panel width default");
  settings.setStagePanelWidth("en_US/1.0.101", 333);
  requireRaw(raw, "mainWindow/stagePanelWidth/en_US/1.0.101", "333");
  raw.setValue("mainWindow/stagePanelWidth/nl_NL/1.0.101", 444);
  require(settings.getStagePanelWidth("nl_NL/1.0.101") == 444, "Stage panel width not read back");
}

void checkFolderAndCommandKeys(ApplicationSettings& settings, QSettings& raw) {
  require(settings.getExternalAlarmCommand("beep-default") == "beep-default", "Alarm command default");
  raw.setValue("main_window/external_alarm_cmd", "play x.wav");
  require(settings.getExternalAlarmCommand("beep-default") == "play x.wav", "Alarm command not read back");

  require(settings.getLastProjectDir().isEmpty(), "Last project folder default");
  settings.setLastProjectDir("C:/Scans/a");
  requireRaw(raw, "project/lastDir", "C:/Scans/a");
  raw.setValue("project/lastDir", "C:/Scans/b");
  require(settings.getLastProjectDir() == "C:/Scans/b", "Last project folder not read back");

  require(settings.getPdfImportDir() == QDir::homePath(), "PDF folder default must be the home folder");
  settings.setPdfImportDir("C:/Pdf/a");
  requireRaw(raw, "pdfImport/lastDir", "C:/Pdf/a");
  raw.setValue("pdfImport/lastDir", "C:/Pdf/b");
  require(settings.getPdfImportDir() == "C:/Pdf/b", "PDF folder not read back");

  require(settings.getLastInputDir().isEmpty(), "Last input folder default");
  settings.setLastInputDir("C:/In/a");
  requireRaw(raw, "lastInputDir", "C:/In/a");
  raw.setValue("lastInputDir", "C:/In/b");
  require(settings.getLastInputDir() == "C:/In/b", "Last input folder not read back");

  require(settings.getBatchProcessingThreads(7) == 7, "Thread count default is what the caller passes");
  settings.setBatchProcessingThreads(3);
  requireRaw(raw, "settings/batch_processing_threads", "3");
  raw.setValue("settings/batch_processing_threads", 5);
  require(settings.getBatchProcessingThreads(7) == 5, "Thread count not read back");
  settings.resetBatchProcessingThreads();
  requireAbsent(raw, "settings/batch_processing_threads");
  require(settings.getBatchProcessingThreads(7) == 7, "Thread count not back to the default after a reset");
}

void checkSectionAndFlagKeys(ApplicationSettings& settings, QSettings& raw) {
  require(settings.getSectionChecked("box").isNull() && settings.getSectionCollapsed("box").isNull(),
          "A section with no stored state must read as null");
  settings.setSectionChecked("box", true);
  settings.setSectionCollapsed("box", false);
  requireRaw(raw, "CollapsibleGroupBox/box/checked", "true");
  requireRaw(raw, "CollapsibleGroupBox/box/collapsed", "false");
  raw.setValue("CollapsibleGroupBox/other/checked", false);
  raw.setValue("CollapsibleGroupBox/other/collapsed", true);
  require(!settings.getSectionChecked("other").isNull() && !settings.getSectionChecked("other").toBool(),
          "Section checked not read back");
  require(settings.getSectionCollapsed("other").toBool(), "Section collapsed not read back");
  settings.removeSectionState("box");
  requireAbsent(raw, "CollapsibleGroupBox/box/checked");
  requireAbsent(raw, "CollapsibleGroupBox/box/collapsed");

  require(!settings.isOutputSectionsCollapsedByDefaultApplied(), "Output sections migration default");
  settings.setOutputSectionsCollapsedByDefaultApplied(true);
  requireRaw(raw, "outputSections/collapsedByDefault1", "true");
  raw.setValue("outputSections/collapsedByDefault1", false);
  require(!settings.isOutputSectionsCollapsedByDefaultApplied(), "Output sections flag not read back");

  require(settings.isMarginsLeftRightLinked() && settings.isMarginsTopBottomLinked(), "Margins link default is on");
  settings.setMarginsLeftRightLinked(false);
  settings.setMarginsTopBottomLinked(false);
  requireRaw(raw, "margins/leftRightLinked", "false");
  requireRaw(raw, "margins/topBottomLinked", "false");
  raw.setValue("margins/leftRightLinked", true);
  require(settings.isMarginsLeftRightLinked() && !settings.isMarginsTopBottomLinked(), "Margins link not read back");

  require(settings.isTexturedNewZonesEnabled(), "Textured new zones default is on");
  settings.setTexturedNewZonesEnabled(false);
  requireRaw(raw, "fillZones/texturedNewZones", "false");
  raw.setValue("fillZones/texturedNewZones", true);
  require(settings.isTexturedNewZonesEnabled(), "Textured new zones not read back");
}

comic::Settings changedComicDefaults() {
  comic::Settings defaults;
  defaults.pattern = "{project} p{n}";
  defaults.filePattern = "{series}";
  defaults.labels = {"front", "inside front", "inside back", "back"};
  defaults.digits = 4;
  defaults.spaces = 2;
  defaults.cbz = true;
  defaults.keepJpg = true;
  defaults.comicInfo = true;
  defaults.publisher = "Some Press";
  defaults.profile = "Archive";
  defaults.jpeg.quality = 91;
  defaults.jpeg.noSubsampling = true;
  defaults.jpeg.progressive = true;
  defaults.jpeg.grayscaleAsGray = false;
  defaults.jpeg.keepDpi = false;
  defaults.jpeg.maxHeight = 2000;
  defaults.jpeg.toProjectDpi = true;
  return defaults;
}

void checkComicDefaultsKeys(ApplicationSettings& settings, QSettings& raw) {
  require(settings.getComicDefaults() == comic::Settings(), "Nothing saved must give the original defaults");
  const comic::Settings changed = changedComicDefaults();
  settings.setComicDefaults(changed);
  const QString group = "comicBook/defaults/";
  requireRaw(raw, group + "saved", "true");
  requireRaw(raw, group + "pattern", "{project} p{n}");
  requireRaw(raw, group + "filePattern", "{series}");
  require(raw.value(group + "labels").toStringList() == QStringList({"front", "inside front", "inside back", "back"}),
          "Comic labels not written");
  requireRaw(raw, group + "digits", "4");
  requireRaw(raw, group + "spaces", "2");
  requireRaw(raw, group + "cbz", "true");
  requireRaw(raw, group + "keepJpg", "true");
  requireRaw(raw, group + "comicInfo", "true");
  requireRaw(raw, group + "publisher", "Some Press");
  requireRaw(raw, group + "profile", "Archive");
  requireRaw(raw, group + "quality", "91");
  requireRaw(raw, group + "noSubsampling", "true");
  requireRaw(raw, group + "progressive", "true");
  requireRaw(raw, group + "grayscale", "false");
  requireRaw(raw, group + "dpi", "false");
  requireRaw(raw, group + "maxHeight", "2000");
  requireRaw(raw, group + "projectDpi", "true");
  require(settings.getComicDefaults() == changed, "The comic defaults do not round-trip");
  require(settings.getComicDefaults().publisher == "Some Press", "The publisher is not read back");

  raw.setValue(group + "digits", 99);
  raw.setValue(group + "spaces", -4);
  raw.setValue(group + "quality", 55);
  const comic::Settings clamped = settings.getComicDefaults();
  require(clamped.digits == 6 && clamped.spaces == 0 && clamped.jpeg.quality == 55, "Raw comic values not read back");
  raw.remove("comicBook/defaults");
  require(settings.getComicDefaults() == comic::Settings(), "Removing the group must restore the defaults");
}

comic::Profile makeProfile(const QString& name, int quality, bool flag) {
  comic::Profile profile;
  profile.name = name;
  profile.options.quality = quality;
  profile.options.noSubsampling = flag;
  profile.options.progressive = flag;
  profile.options.grayscaleAsGray = !flag;
  profile.options.keepDpi = !flag;
  profile.options.maxHeight = flag ? 1500 : 0;
  profile.options.toProjectDpi = flag;
  return profile;
}

void checkComicProfileKeys(ApplicationSettings& settings, QSettings& raw) {
  require(settings.getComicProfiles().empty(), "No stored profiles must read as an empty list");
  settings.setComicProfiles({makeProfile("Reading", 80, false), makeProfile("Archive", 92, true)});
  const int count = raw.beginReadArray("comicBook/jpegProfiles");
  require(count == 2, "Two profiles must be stored as an array of two");
  raw.setArrayIndex(1);
  require(raw.value("name").toString() == "Archive" && raw.value("quality").toInt() == 92, "Profile name or quality");
  require(raw.value("noSubsampling").toBool() && raw.value("progressive").toBool(), "Profile flags");
  require(!raw.value("grayscale").toBool() && !raw.value("dpi").toBool(), "Profile grayscale and dpi keys");
  require(raw.value("maxHeight").toInt() == 1500 && raw.value("projectDpi").toBool(), "Profile height and DPI keys");
  raw.endArray();
  const std::vector<comic::Profile> back = settings.getComicProfiles();
  require(back.size() == 2 && back[1].name == "Archive" && back[1].options == makeProfile("", 92, true).options,
          "The profiles do not round-trip");

  raw.remove("comicBook/jpegProfiles");
  raw.beginWriteArray("comicBook/jpegProfiles");
  raw.setArrayIndex(0);
  raw.setValue("name", "Raw");
  raw.setValue("quality", 61);
  raw.setArrayIndex(1);
  raw.setValue("quality", 70);  // no name: skipped
  raw.endArray();
  const std::vector<comic::Profile> fromRaw = settings.getComicProfiles();
  require(fromRaw.size() == 1 && fromRaw[0].name == "Raw" && fromRaw[0].options.quality == 61,
          "A raw profile array is not read back");
  require(fromRaw[0].options.grayscaleAsGray && fromRaw[0].options.keepDpi, "A missing profile key lost its default");
}

void checkRecentProjectKeys(ApplicationSettings& settings, QSettings& raw) {
  require(settings.getRecentProjectPaths().isEmpty(), "No stored recent projects must read as an empty list");
  settings.setRecentProjectPaths({"C:/a.ScanTailor", "C:/b.ScanTailor"});
  const int count = raw.beginReadArray("project/recent");
  require(count == 2, "Two recent projects must be stored as an array of two");
  raw.setArrayIndex(1);
  require(raw.value("path").toString() == "C:/b.ScanTailor", "Recent project path key");
  raw.endArray();
  settings.setRecentProjectPaths({"C:/c.ScanTailor"});
  require(raw.beginReadArray("project/recent") == 1, "A shorter list left old entries behind");
  raw.endArray();

  raw.remove("project/recent");
  raw.beginWriteArray("project/recent");
  raw.setArrayIndex(0);
  raw.setValue("path", "C:/raw1.ScanTailor");
  raw.setArrayIndex(1);
  raw.setValue("path", "C:/raw2.ScanTailor");
  raw.endArray();
  require(settings.getRecentProjectPaths() == QStringList({"C:/raw1.ScanTailor", "C:/raw2.ScanTailor"}),
          "A raw recent project array is not read back");

  RecentProjects recent;
  recent.read();
  recent.setMostRecent("C:/raw2.ScanTailor");
  recent.write(1);
  require(settings.getRecentProjectPaths().size() == 1, "RecentProjects::write ignores the item limit");
  RecentProjects reread;
  reread.read();
  require(!reread.isEmpty(), "RecentProjects::read lost the list");
}

// The thumbnail layout (facing pages): nothing stored means the grid, the old on/off key counts until the new key
// exists, and the new key wins.
void checkThumbnailLayoutKeys(ApplicationSettings& settings, QSettings& raw) {
  require(settings.thumbnailLayout() == ThumbnailLayout::Grid, "Thumbnail layout default is the grid");
  raw.setValue("settings/single_column_thumbnail_display", true);
  require(settings.thumbnailLayout() == ThumbnailLayout::OneColumn, "The old single column key is not carried over");
  raw.setValue("settings/single_column_thumbnail_display", false);
  require(settings.thumbnailLayout() == ThumbnailLayout::Grid, "The old grid key is not carried over");
  settings.setThumbnailLayout(ThumbnailLayout::FacingPages);
  requireRaw(raw, "settings/thumbnail_layout", "facing_pages");
  raw.setValue("settings/single_column_thumbnail_display", true);
  require(settings.thumbnailLayout() == ThumbnailLayout::FacingPages, "The old key overrides the new one");
  settings.setThumbnailLayout(ThumbnailLayout::OneColumn);
  requireRaw(raw, "settings/thumbnail_layout", "one_column");
  raw.setValue("settings/thumbnail_layout", "grid");
  require(settings.thumbnailLayout() == ThumbnailLayout::Grid, "A raw grid value is not read back");
  raw.setValue("settings/thumbnail_layout", "nonsense");
  require(settings.thumbnailLayout() == ThumbnailLayout::Grid, "An unknown value must read as the grid");
  raw.remove("settings/thumbnail_layout");
  raw.remove("settings/single_column_thumbnail_display");
}

int settingsKeys() {
  // main() points QSettings at a temporary folder before anything creates the ApplicationSettings singleton, so its
  // QSettings member uses that folder too; the file name proves it.
  ApplicationSettings& settings = ApplicationSettings::getInstance();
  QSettings raw;
  require(!settings.settingsFilePath().isEmpty() && settings.settingsFilePath() == raw.fileName(),
          "ApplicationSettings does not use the default settings file");
  require(QDir::fromNativeSeparators(raw.fileName()).contains("/STA-Test/reliability-checks"),
          "The settings file is not the temporary one");

  checkWindowKeys(settings, raw);
  checkFolderAndCommandKeys(settings, raw);
  checkSectionAndFlagKeys(settings, raw);
  checkThumbnailLayoutKeys(settings, raw);
  checkComicDefaultsKeys(settings, raw);
  checkComicProfileKeys(settings, raw);
  checkRecentProjectKeys(settings, raw);

  raw.sync();
  const QString text = QString::fromUtf8(readAll(raw.fileName()));
  require(text.contains("lastDir=") && text.contains("[mainWindow]") && text.contains("[CollapsibleGroupBox]"),
          "The settings file does not hold the legacy sections");
  std::cout << "settings key checks passed" << std::endl;
  return 0;
}
}  // namespace

int main(int argc, char** argv) {
  Application app(argc, argv);
  QTemporaryDir config;
  QCoreApplication::setOrganizationName("STA-Test");
  QCoreApplication::setApplicationName("reliability-checks");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, config.path());
  ColorSchemeManager::instance().setColorScheme(DarkColorScheme());
  const QStringList args = QCoreApplication::arguments();
  const QString mode = args.size() == 2 ? args[1] : QString();
  try {
    if (mode == "--project-save")
      return projectSave();
    if (mode == "--tiff-write")
      return tiffWrite();
    if (mode == "--output-write-error")
      return outputWriteError();
    if (mode == "--project-revision")
      return projectRevision();
    if (mode == "--skipped-records")
      return skippedRecords();
    if (mode == "--app-log")
      return appLog();
    if (mode == "--output-cleanup")
      return outputCleanup();
    if (mode == "--settings-keys")
      return settingsKeys();
    std::cerr << "Usage: reliability_checks --project-save | --tiff-write | --output-write-error | --project-revision"
                 " | --skipped-records | --app-log | --output-cleanup | --settings-keys"
              << std::endl;
    return 2;
  } catch (const std::exception& e) {
    std::cerr << "FAILED: " << e.what() << std::endl;
    return 1;
  }
}
