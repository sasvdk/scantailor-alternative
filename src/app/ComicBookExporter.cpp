// SPDX-License-Identifier: GPL-3.0-or-later
#include "ComicBookExporter.h"

#include <QFileInfo>
#include <QMap>
#include <utility>

#include "CompositeCacheDrivenTask.h"
#include "PageJobScheduler.h"
#include "PageSequence.h"
#include "ProjectPages.h"
#include "ProjectSession.h"
#include "StageSequence.h"
#include "ThumbnailDragDrop.h"
#include "filters/output/CacheDrivenTask.h"
#include "filters/output/Params.h"
#include "filters/output/Settings.h"

ComicBookExporter::ComicBookExporter(ProjectSession& session,
                                     PageJobScheduler& scheduler,
                                     QWidget* dialogParent,
                                     Hooks hooks)
    : m_session(session), m_scheduler(scheduler), m_dialogParent(dialogParent), m_hooks(std::move(hooks)) {
  connect(&m_scheduler, &PageJobScheduler::comicPageFinished, this, &ComicBookExporter::pageProcessed);
}

ComicBookExporter::~ComicBookExporter() = default;

ComicBookDialog* ComicBookExporter::dialog() const {
  return m_dialog.data();
}

int ComicBookExporter::pagesDone() const {
  return m_done;
}

void ComicBookExporter::showDialog() {
  if (!m_session.isLoaded()) {
    return;
  }
  if (!m_dialog) {
    m_dialog = new ComicBookDialog(m_dialogParent, dialogContext());
    m_dialog->setAttribute(Qt::WA_DeleteOnClose, false);
    connect(this, &ComicBookExporter::processingProgress, m_dialog.data(), &ComicBookDialog::processingProgress);
    connect(this, &ComicBookExporter::processingFinished, m_dialog.data(), &ComicBookDialog::processingFinished);
  }
  m_dialog->show();
  m_dialog->raise();
  m_dialog->activateWindow();
}

ComicBookDialog::Context ComicBookExporter::dialogContext() {
  ComicBookDialog::Context context;
  context.projectName = [this] {
    return m_session.projectFile().isEmpty() ? tr("Untitled") : QFileInfo(m_session.projectFile()).completeBaseName();
  };
  context.projectFolder = [this] {
    return m_session.projectFile().isEmpty() ? QFileInfo(m_session.fileNames().outDir()).absolutePath()
                                             : QFileInfo(m_session.projectFile()).absolutePath();
  };
  context.pageFiles = [this] { return finishedPageFiles(); };
  context.pagesNotCurrent = [this] { return countPagesNotCurrent(); };
  context.projectDpi = [this] { return projectDpi(); };
  context.settings = [this] { return m_session.comicBook(); };
  context.setSettings = [this](const comic::Settings& settings) {
    if (settings == m_session.comicBook()) {
      return;
    }
    m_session.setComicBook(settings);
    m_hooks.projectInfoChanged();
  };
  context.processPages = [this] { startProcessing(); };
  context.pageToCover = [this](const QByteArray& data, QString* error) { return pageToCover(data, error); };
  context.stopProcessing = [this] { stopProcessing(); };
  return context;
}

void ComicBookExporter::scheduleRefresh() {
  if (m_dialog && m_dialog->isVisible()) {
    m_dialog->scheduleRefresh();  // its "not up to date" count (1.0.82)
  }
}

void ComicBookExporter::projectReplaced() {
  if (m_dialog) {
    // Its settings and pages belong to the project being closed; an export still running stops.
    m_dialog->hide();
    m_dialog->deleteLater();
  }
  // The page that is being processed belongs to the old project too: it must not go on with the
  // next one, which would pair the old project's pages with the new project's stages.
  const bool jobRunning = m_scheduler.singleRunning(PageJobScheduler::SingleJob::ComicPage);
  m_scheduler.cancelSingle(PageJobScheduler::SingleJob::ComicPage);
  m_queue.clear();
  m_stop = false;
  if (jobRunning) {
    emit processingFinished(true);
  }
}

QStringList ComicBookExporter::finishedPageFiles() const {
  // Every page in project order (not the thumbnail sort order), as the Output stage names its file.
  QStringList files;
  if (!m_session.pages()) {
    return files;
  }
  for (const PageInfo& page : m_session.pages()->toPageSequence(PAGE_VIEW)) {
    files << m_session.fileNames().filePathFor(page.id());
  }
  return files;
}

std::vector<PageInfo> ComicBookExporter::pagesNotCurrent() const {
  std::vector<PageInfo> stale;
  // The batch's own read-only check of whether a page's output is up to date.
  const std::shared_ptr<CompositeCacheDrivenTask> outputCheck
      = m_session.createReadinessCheck(m_session.stages()->outputFilterIdx());
  if (!outputCheck) {
    return stale;
  }
  for (const PageInfo& page : m_session.pages()->toPageSequence(PAGE_VIEW)) {
    output::OutputReadinessCollector ready;
    outputCheck->process(page, &ready);
    if (!ready.current) {
      stale.push_back(page);
    }
  }
  return stale;
}

int ComicBookExporter::countPagesNotCurrent() const {
  if (!m_session.isLoaded() || !m_session.stages() || m_scheduler.batchRunning()) {
    return -1;
  }
  return int(pagesNotCurrent().size());
}

void ComicBookExporter::startProcessing() {
  const bool comicPageRunning = m_scheduler.singleRunning(PageJobScheduler::SingleJob::ComicPage);
  if (comicPageRunning || !m_session.isLoaded() || m_scheduler.batchRunning()) {
    if (!comicPageRunning) {
      emit processingFinished(true);
    }
    return;
  }
  // The same read-only check as the warning: only pages whose output is not up to date.
  m_queue = pagesNotCurrent();
  m_done = 0;
  m_total = int(m_queue.size());
  m_stop = false;
  emit processingProgress(0, m_total);
  nextPage();
}

void ComicBookExporter::stopProcessing() {
  m_stop = true;
}

void ComicBookExporter::nextPage() {
  if (m_stop || m_queue.empty() || !m_session.isLoaded()) {
    finish(m_stop && !m_queue.empty());
    return;
  }
  const PageInfo page = m_queue.front();
  m_queue.erase(m_queue.begin());
  m_scheduler.submitSingle(PageJobScheduler::SingleJob::ComicPage, page.id(),
                           m_session.createPageTask(page, m_session.stages()->outputFilterIdx(), true, false));
}

void ComicBookExporter::finish(const bool stopped) {
  m_queue.clear();
  m_stop = false;
  m_hooks.projectInfoChanged();
  emit processingFinished(stopped);
}

void ComicBookExporter::pageProcessed(const PageId& page, const FilterResultPtr& result) {
  m_hooks.invalidateThumbnail(page);
  m_session.noteResult(page, result, m_session.stages()->outputFilterIdx());
  // A failed page is neither refreshed nor counted: it stays "not up to date", so the dialog's own
  // recheck after the run keeps warning about it, and the next page still gets its turn.
  if (reachedStage(result, m_session.stages()->outputFilter())) {
    m_session.stages()->outputFilter()->markOutputRefreshed(page);
    ++m_done;
  }
  emit processingProgress(m_done, m_total);
  nextPage();
}

int ComicBookExporter::projectDpi() const {
  // The output DPI most pages use.
  if (!m_session.stages() || !m_session.pages()) {
    return 0;
  }
  QMap<int, int> count;
  const auto output = m_session.stages()->outputFilter()->settings();
  for (const PageInfo& page : m_session.pages()->toPageSequence(PAGE_VIEW)) {
    ++count[output->getParams(page.id()).outputDpi().horizontal()];
  }
  int best = 0;
  int most = 0;
  for (auto it = count.cbegin(); it != count.cend(); ++it) {
    if (it.value() > most) {
      most = it.value();
      best = it.key();
    }
  }
  return best;
}

QString ComicBookExporter::pageToCover(const QByteArray& data, QString* error) {
  // A page dragged onto a cover (1.0.82): its scan file becomes the cover, the page leaves the
  // project (its output files stay on disk).
  auto fail = [&](const QString& why) {
    if (error) {
      *error = why;
    }
    return QString();
  };
  if (!m_session.isLoaded() || m_scheduler.batchRunning()) {
    return fail(tr("Pages can't be moved while batch processing runs."));
  }
  const PageId wanted = ThumbnailDragDrop::pageFromMimeData(data);
  int halves = 0;
  PageInfo found;
  for (const PageInfo& page : m_session.pages()->toPageSequence(PAGE_VIEW)) {
    if (page.imageId() == wanted.imageId()) {
      ++halves;
    }
    if (page.id() == wanted) {
      found = page;
    }
  }
  if (found.isNull()) {
    return fail(tr("This page is no longer in the project."));
  }
  if (halves > 1) {
    return fail(tr("This page is half of a split scan. Only a whole scan can become a cover."));
  }
  if (found.imageId().isMultiPageFile()) {
    return fail(tr("This page is part of a multi-page file and can't become a cover."));
  }
  const QString file = found.imageId().filePath();
  const QString suffix = QFileInfo(file).suffix().toLower();
  if (!comic::isCoverExtension(suffix)) {
    return fail(tr("A cover must be a JPG, PSD or TIFF file; this scan is %1.").arg(suffix.toUpper()));
  }
  if (!QFileInfo::exists(file)) {
    return fail(tr("The scan file of this page was not found."));
  }
  m_hooks.removePage(found.id());
  m_hooks.projectInfoChanged();
  return file;
}
