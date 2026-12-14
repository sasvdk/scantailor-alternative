// SPDX-License-Identifier: GPL-3.0-or-later
#include "ProjectSession.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <cassert>

#include "AbstractRelinker.h"
#include "AppLog.h"
#include "ApplicationSettings.h"
#include "FileNameDisambiguator.h"
#include "ImageInfo.h"
#include "LoadFileTask.h"
#include "PageSequence.h"
#include "ProjectFilePaths.h"
#include "ProjectPages.h"
#include "ProjectReader.h"
#include "ProjectWriter.h"
#include "StageSequence.h"
#include "ThumbnailPixmapCache.h"
#include "Utils.h"
#include "filters/deskew/CacheDrivenTask.h"
#include "filters/deskew/Task.h"
#include "filters/fix_orientation/CacheDrivenTask.h"
#include "filters/fix_orientation/Task.h"
#include "filters/output/CacheDrivenTask.h"
#include "filters/output/OutputCleanup.h"
#include "filters/output/OutputParams.h"
#include "filters/output/Settings.h"
#include "filters/output/Task.h"
#include "filters/page_layout/CacheDrivenTask.h"
#include "filters/page_layout/Task.h"
#include "filters/page_split/CacheDrivenTask.h"
#include "filters/page_split/Task.h"
#include "filters/select_content/CacheDrivenTask.h"
#include "filters/select_content/Task.h"

using namespace core;

namespace {
// How long after a page change the project is saved on its own.
constexpr int kAutoSaveDelayMs = 60000;
}  // namespace

ProjectSession::ProjectSession(const PageSelectionAccessor& pageSelectionAccessor, QObject* parent)
    : QObject(parent),
      m_pageSelectionAccessor(pageSelectionAccessor),
      m_pages(std::make_shared<ProjectPages>()),
      m_stages(std::make_shared<StageSequence>(m_pages, pageSelectionAccessor)) {
  m_autoSaveTimer.setSingleShot(true);
  connect(&m_autoSaveTimer, &QTimer::timeout, this, &ProjectSession::autoSaveTimedOut);
}

ProjectSession::~ProjectSession() = default;

void ProjectSession::autoSaveTimedOut() {
  if (m_projectFile.isEmpty()) {
    return;
  }
  if (!ApplicationSettings::getInstance().isAutoSaveProjectEnabled()) {
    return;
  }
  if (m_saveGuard.blocksAutosave(m_projectFile)) {
    // Saving would drop the records that could not be read; only the user may decide that.
    return;
  }
  emit autoSaveDue();
}

void ProjectSession::guardPartialProject(const QString& projectFile, const ProjectReader* reader) {
  const int skipped = reader ? reader->skippedRecords().total() : 0;
  m_saveGuard.protect(projectFile, skipped);
  if (skipped > 0) {
    AppLog::write(QStringLiteral("warning"), QStringLiteral("project opened with records left out (%1): %2")
                                                 .arg(reader->skippedRecords().logText(), projectFile));
  }
}

void ProjectSession::replace(const std::shared_ptr<ProjectPages>& pages,
                             const QString& outDir,
                             const QString& projectFile,
                             const ProjectReader* reader) {
  if (!outDir.isEmpty()) {
    Utils::maybeCreateCacheDir(outDir);
  }
  // A timer started for the project being replaced must not save the next one.
  m_autoSaveTimer.stop();
  m_pages = pages;
  m_projectFile = projectFile;
  m_knownUnsaved = false;
  m_problems.clear();
  guardPartialProject(projectFile, reader);
  if (reader) {
    m_created = reader->created();
    m_comicBook = reader->comicBook();
  } else {
    m_created = (pages && pages->numImages() > 0) ? QDateTime::currentDateTime() : QDateTime();
    m_comicBook = comic::Settings();
  }
  // A new project keeps the selected page of the one before; the first page change sets it.
  if (reader) {
    m_selectedPage = reader->selectedPage();
  }

  std::shared_ptr<FileNameDisambiguator> disambiguator;
  if (reader) {
    disambiguator = reader->namingDisambiguator();
  } else {
    disambiguator.reset(new FileNameDisambiguator);
  }
  m_fileNames = OutputFileNameGenerator(disambiguator, outDir, pages->layoutDirection());
  // These two need to go in this order.
  registerFiles(pages->toPageSequence(IMAGE_VIEW));

  // Recreate the stages and load their state.
  m_stages = std::make_shared<StageSequence>(pages, m_pageSelectionAccessor);
  if (reader) {
    reader->readFilterSettings(m_stages->filters());
  }

  // Thumbnails are stored relative to the output directory, so recreate the thumbnail cache.
  if (outDir.isEmpty()) {
    m_thumbnailCache.reset();
  } else {
    m_thumbnailCache = Utils::createThumbnailCache(m_fileNames.outDir());
  }
}

void ProjectSession::registerFiles(const PageSequence& pages) {
  for (const PageInfo& page : pages) {
    m_fileNames.disambiguator()->registerFile(page.imageId().filePath());
  }
}

bool ProjectSession::isLoaded() const {
  return !m_fileNames.outDir().isEmpty();
}

const std::shared_ptr<ProjectPages>& ProjectSession::pages() const {
  return m_pages;
}

const std::shared_ptr<StageSequence>& ProjectSession::stages() const {
  return m_stages;
}

const OutputFileNameGenerator& ProjectSession::fileNames() const {
  return m_fileNames;
}

const std::shared_ptr<ThumbnailPixmapCache>& ProjectSession::thumbnailCache() const {
  return m_thumbnailCache;
}

const QString& ProjectSession::projectFile() const {
  return m_projectFile;
}

void ProjectSession::setProjectFile(const QString& projectFile) {
  m_projectFile = projectFile;
}

const SelectedPage& ProjectSession::selectedPage() const {
  return m_selectedPage;
}

void ProjectSession::setSelectedPage(const PageId& page, const PageView view) {
  m_selectedPage.set(page, view);
}

const QDateTime& ProjectSession::created() const {
  return m_created;
}

void ProjectSession::setCreated(const QDateTime& created) {
  m_created = created;
}

const comic::Settings& ProjectSession::comicBook() const {
  return m_comicBook;
}

std::vector<RelinkablePath> ProjectSession::otherRelinkablePaths() const {
  return ::otherRelinkablePaths(*m_stages->outputFilter()->settings(), m_comicBook);
}

void ProjectSession::setComicBook(const comic::Settings& settings) {
  m_comicBook = settings;
}

BackgroundTaskPtr ProjectSession::createPageTask(const PageInfo& page,
                                                 const int lastFilterIdx,
                                                 const bool batch,
                                                 bool debug) const {
  std::shared_ptr<fix_orientation::Task> fixOrientationTask;
  std::shared_ptr<page_split::Task> pageSplitTask;
  std::shared_ptr<deskew::Task> deskewTask;
  std::shared_ptr<select_content::Task> selectContentTask;
  std::shared_ptr<page_layout::Task> pageLayoutTask;
  std::shared_ptr<output::Task> outputTask;

  if (batch) {
    debug = false;
  }

  if (lastFilterIdx >= m_stages->outputFilterIdx()) {
    outputTask = m_stages->outputFilter()->createTask(page.id(), m_thumbnailCache, m_fileNames, batch, debug);
    debug = false;
  }
  if (lastFilterIdx >= m_stages->pageLayoutFilterIdx()) {
    pageLayoutTask = m_stages->pageLayoutFilter()->createTask(page.id(), outputTask, batch, debug);
    debug = false;
  }
  if (lastFilterIdx >= m_stages->selectContentFilterIdx()) {
    selectContentTask = m_stages->selectContentFilter()->createTask(page.id(), pageLayoutTask, batch, debug);
    debug = false;
  }
  if (lastFilterIdx >= m_stages->deskewFilterIdx()) {
    deskewTask = m_stages->deskewFilter()->createTask(page.id(), selectContentTask, batch, debug);
    debug = false;
  }
  if (lastFilterIdx >= m_stages->pageSplitFilterIdx()) {
    pageSplitTask = m_stages->pageSplitFilter()->createTask(page, deskewTask, batch, debug);
    debug = false;
  }
  if (lastFilterIdx >= m_stages->fixOrientationFilterIdx()) {
    fixOrientationTask = m_stages->fixOrientationFilter()->createTask(page.id(), pageSplitTask, batch);
    debug = false;
  }
  assert(fixOrientationTask);
  auto task = std::make_shared<LoadFileTask>(batch ? BackgroundTask::BATCH : BackgroundTask::INTERACTIVE, page,
                                             m_thumbnailCache, m_pages, fixOrientationTask);
  task->setPageContext(page.id(), lastFilterIdx);
  return task;
}

void ProjectSession::noteResult(const PageId& page, const FilterResultPtr& result, const int lastStage) {
  if (page.isNull() || !result || !m_stages) {
    return;
  }
  const PageFailure failure = result->failure();
  if (!failure.failed()) {
    // A result of a filter says the page got through that stage.
    if (result->filter()) {
      m_problems.succeeded(page, m_stages->findFilter(result->filter()));
    }
    return;
  }
  // A result without a filter (a scan that did not load, an exception) does not say which stage it was in.
  int stage = lastStage;
  if (result->filter()) {
    stage = m_stages->findFilter(result->filter());
  } else if (failure.reason == PageFailureReason::ScanMissing) {
    stage = 0;
  } else if (failure.reason == PageFailureReason::WriteFailed) {
    stage = m_stages->outputFilterIdx();
  }
  m_problems.record(page, std::max(0, stage), failure, QDateTime::currentDateTime());
}

void ProjectSession::noteTaskResult(const BackgroundTask& task, const FilterResultPtr& result) {
  noteResult(task.processedPage(), result, task.lastStage());
}

std::shared_ptr<CompositeCacheDrivenTask> ProjectSession::createReadinessCheck(const int lastFilterIdx) const {
  std::shared_ptr<fix_orientation::CacheDrivenTask> fixOrientationTask;
  std::shared_ptr<page_split::CacheDrivenTask> pageSplitTask;
  std::shared_ptr<deskew::CacheDrivenTask> deskewTask;
  std::shared_ptr<select_content::CacheDrivenTask> selectContentTask;
  std::shared_ptr<page_layout::CacheDrivenTask> pageLayoutTask;
  std::shared_ptr<output::CacheDrivenTask> outputTask;

  if (lastFilterIdx >= m_stages->outputFilterIdx()) {
    outputTask = m_stages->outputFilter()->createCacheDrivenTask(m_fileNames);
  }
  if (lastFilterIdx >= m_stages->pageLayoutFilterIdx()) {
    pageLayoutTask = m_stages->pageLayoutFilter()->createCacheDrivenTask(outputTask);
  }
  if (lastFilterIdx >= m_stages->selectContentFilterIdx()) {
    selectContentTask = m_stages->selectContentFilter()->createCacheDrivenTask(pageLayoutTask);
  }
  if (lastFilterIdx >= m_stages->deskewFilterIdx()) {
    deskewTask = m_stages->deskewFilter()->createCacheDrivenTask(selectContentTask);
  }
  if (lastFilterIdx >= m_stages->pageSplitFilterIdx()) {
    pageSplitTask = m_stages->pageSplitFilter()->createCacheDrivenTask(deskewTask);
  }
  if (lastFilterIdx >= m_stages->fixOrientationFilterIdx()) {
    fixOrientationTask = m_stages->fixOrientationFilter()->createCacheDrivenTask(pageSplitTask);
  }

  assert(fixOrientationTask);
  return fixOrientationTask;
}

std::unique_ptr<ProjectWriter> ProjectSession::newWriter() const {
  auto writer = std::make_unique<ProjectWriter>(m_pages, m_selectedPage, m_fileNames);
  writer->setCreated(m_created);
  writer->setComicBook(m_comicBook);
  return writer;
}

bool ProjectSession::save(const QString& projectFile) const {
  if (!newWriter()->write(projectFile, m_stages->filters())) {
    AppLog::write(QStringLiteral("error"), QStringLiteral("could not save the project file ") + projectFile);
    return false;
  }
  return true;
}

bool ProjectSession::hasUnsavedChanges(const bool exact) {
  if (m_projectFile.isEmpty()) {
    return true;
  }
  const QDateTime lastSaved = QFileInfo(m_projectFile).lastModified();
  if (!exact && m_knownUnsaved && m_knownUnsavedFile == m_projectFile && m_knownUnsavedStamp == lastSaved) {
    // Changes stay unsaved until the project file is written again.
    return true;
  }
  // The same test as closing the project uses: would saving change the file?
  QFile saved(m_projectFile);
  const bool unsaved
      = !saved.open(QIODevice::ReadOnly) || saved.readAll() != newWriter()->toBytes(m_projectFile, m_stages->filters());
  m_knownUnsaved = unsaved;
  m_knownUnsavedFile = m_projectFile;
  m_knownUnsavedStamp = lastSaved;
  return unsaved;
}

QString ProjectSession::backupFilePath() const {
  const QFileInfo projectFile(m_projectFile);
  const QFileInfo backupFile(projectFile.absoluteDir(), QString::fromLatin1("Backup.") + projectFile.fileName());
  return backupFile.absoluteFilePath();
}

ProjectSession::CloseCheck ProjectSession::checkBeforeClose() {
  const QString backupPath = backupFilePath();
  if (!newWriter()->write(backupPath, m_stages->filters())) {
    QFile::remove(backupPath);
    return CloseCheck::BackupFailed;
  }
  if (sameFileContents(m_projectFile, backupPath)) {
    // The project hasn't really changed.
    QFile::remove(backupPath);
    return CloseCheck::Unchanged;
  }
  return CloseCheck::Changed;
}

bool ProjectSession::replaceProjectFileWithBackup() const {
  return Utils::overwritingRename(backupFilePath(), m_projectFile);
}

void ProjectSession::discardBackup() const {
  QFile::remove(backupFilePath());
}

bool ProjectSession::sameFileContents(const QString& path1, const QString& path2) {
  QFile file1(path1);
  QFile file2(path2);

  if (!file1.open(QIODevice::ReadOnly)) {
    return false;
  }
  if (!file2.open(QIODevice::ReadOnly)) {
    return false;
  }

  if (!file1.isSequential() && !file2.isSequential()) {
    if (file1.size() != file2.size()) {
      return false;
    }
  }

  const int chunkSize = 4096;
  while (true) {
    const QByteArray chunk1(file1.read(chunkSize));
    const QByteArray chunk2(file2.read(chunkSize));
    if (chunk1 != chunk2) {
      return false;
    } else if (chunk1.size() == 0) {
      return true;
    }
  }
}

std::vector<PageInfo> ProjectSession::insertImage(const ImageInfo& image,
                                                  const BeforeOrAfter beforeOrAfter,
                                                  const ImageId& existing,
                                                  const PageView view) {
  std::vector<PageInfo> pages(m_pages->insertImage(image, beforeOrAfter, existing, view));
  for (const PageInfo& page : pages) {
    m_fileNames.disambiguator()->registerFile(page.imageId().filePath());
  }
  return pages;
}

void ProjectSession::setLayoutDirection(const Qt::LayoutDirection direction) {
  m_pages->setLayoutDirection(direction);
  m_fileNames.setLayoutDirection(direction);
}

void ProjectSession::relink(const AbstractRelinker& relinker) {
  m_pages->performRelinking(relinker);
  m_stages->performRelinking(relinker);
  m_fileNames.performRelinking(relinker);
  comic::relinkPaths(m_comicBook, relinker);
  // The scans are found again, or have other paths now; the next processing reports what is still wrong.
  m_problems.clearReason(PageFailureReason::ScanMissing);
  // Same for a background that was missing: a page that failed on it is processed again, not shown as failed.
  m_problems.clearReason(PageFailureReason::PaperBackgroundMissing);

  // A moved project's output folder usually did not move along; the relink dialog shows it as "Will be created".
  Utils::maybeCreateOutputDir(m_fileNames.outDir());
  Utils::maybeCreateCacheDir(m_fileNames.outDir());

  m_thumbnailCache->setThumbDir(Utils::outputDirToThumbDir(m_fileNames.outDir()));
}

void ProjectSession::eraseOutputFiles(const std::set<PageId>& pages) const {
  std::vector<PageId::SubPage> eraseVariations;
  eraseVariations.reserve(3);

  for (const PageId& pageId : pages) {
    eraseVariations.clear();
    switch (pageId.subPage()) {
      case PageId::SINGLE_PAGE:
        eraseVariations.push_back(PageId::SINGLE_PAGE);
        eraseVariations.push_back(PageId::LEFT_PAGE);
        eraseVariations.push_back(PageId::RIGHT_PAGE);
        break;
      case PageId::LEFT_PAGE:
        eraseVariations.push_back(PageId::SINGLE_PAGE);
        eraseVariations.push_back(PageId::LEFT_PAGE);
        break;
      case PageId::RIGHT_PAGE:
        eraseVariations.push_back(PageId::SINGLE_PAGE);
        eraseVariations.push_back(PageId::RIGHT_PAGE);
        break;
    }

    for (PageId::SubPage subpage : eraseVariations) {
      // Only the file STA wrote for the page is deleted; a file changed since, or one STA has
      // no record of, stays (1.0.100).
      const PageId variation(pageId.imageId(), subpage);
      const QString filePath = m_fileNames.filePathFor(variation);
      const auto recorded = m_stages->outputFilter()->settings()->getOutputParams(variation);
      if (!output::cleanup::removeOwnOutputFile(filePath, recorded ? &recorded->outputFileParams() : nullptr)) {
        AppLog::write(QStringLiteral("warning"),
                      QStringLiteral("output file kept, it is not as STA wrote it: ") + filePath);
      }
    }
  }
}

void ProjectSession::clearEditingCache() const {
  // Only STA's own cache folders go; anything else in that place is left and noted in the log.
  const QStringList leftAlone = output::cleanup::clearEditingCache(m_fileNames.outDir());
  if (!leftAlone.isEmpty()) {
    AppLog::write(QStringLiteral("warning"),
                  QStringLiteral("clearing the editing cache left these folders in %1/cache: %2")
                      .arg(m_fileNames.outDir(), leftAlone.join(QStringLiteral(", "))));
  }
}

void ProjectSession::scheduleAutoSave() {
  if (m_autoSaveTimer.remainingTime() <= 0) {
    m_autoSaveTimer.start(kAutoSaveDelayMs);
  }
}
