// SPDX-License-Identifier: GPL-3.0-or-later
// Checks for the page job scheduler (which result goes where, in which order, and what a cancel
// does) and for the batch-end sound command. No window and no files from outside the repository.
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QDomDocument>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QRegularExpression>
#include <QSettings>
#include <QTemporaryDir>
#include <QThread>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>

#include "AbstractRelinker.h"
#include "Application.h"
#include "ApplicationSettings.h"
#include "BackgroundTask.h"
#include "BatchEndAlarm.h"
#include "ColorSchemeManager.h"
#include "ComicBook.h"
#include "ComicBookExporter.h"
#include "CompositeCacheDrivenTask.h"
#include "DarkColorScheme.h"
#include "ImageId.h"
#include "ImageInfo.h"
#include "ImageMetadata.h"
#include "PageId.h"
#include "PageInfo.h"
#include "PageJobScheduler.h"
#include "PageRange.h"
#include "PageSelectionAccessor.h"
#include "PageSelectionProvider.h"
#include "PageSequence.h"
#include "ProjectPages.h"
#include "ProjectReader.h"
#include "ProjectSession.h"
#include "ProjectSessionTestAccess.h"
#include "RelinkablePath.h"
#include "StageSequence.h"
#include "TiffWriter.h"
#include "WorkerThreadPool.h"
#include "filters/output/CacheDrivenTask.h"
#include "filters/output/OutputParams.h"
#include "filters/output/Settings.h"
#include "filters/output/Utils.h"
#include "filters/output/restoration/MatBufferCache.h"

namespace {
using SingleJob = PageJobScheduler::SingleJob;

void require(bool condition, const std::string& message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

// Set when a check ends, so no fake task can keep the thread pool from finishing.
std::atomic<bool> g_releaseAll{false};
std::atomic<int> g_running{0};
std::atomic<int> g_maxRunning{0};

class FakeResult : public FilterResult {
 public:
  void updateUI(FilterUiInterface*) override {}
  std::shared_ptr<AbstractFilter> filter() override { return nullptr; }
};

// Waits on its gate (or, with ignoreCancel, for a fixed time), then returns a trivial result.
// A cancelled task that waits ends with CancelledException, as a real one does.
class FakeTask : public BackgroundTask {
 public:
  FakeTask(Type type, bool gated, bool ignoreCancel) : BackgroundTask(type), m_ignoreCancel(ignoreCancel) {
    gateOpen = !gated;
  }

  FilterResultPtr operator()() override {
    started = true;
    const int running = ++g_running;
    int maxRunning = g_maxRunning;
    while (running > maxRunning && !g_maxRunning.compare_exchange_weak(maxRunning, running)) {
    }
    if (m_ignoreCancel) {
      QThread::msleep(150);
    } else {
      while (!gateOpen && !g_releaseAll && !isCancelled()) {
        QThread::msleep(1);
      }
    }
    --g_running;
    if (!m_ignoreCancel) {
      throwIfCancelled();
    }
    done = true;
    return std::make_shared<FakeResult>();
  }

  std::atomic<bool> gateOpen{false};
  std::atomic<bool> started{false};
  std::atomic<bool> done{false};

 private:
  bool m_ignoreCancel;
};

using FakeTaskPtr = std::shared_ptr<FakeTask>;

bool pumpUntil(const std::function<bool()>& condition, int timeoutMs = 10000) {
  QElapsedTimer timer;
  timer.start();
  while (!condition()) {
    if (timer.elapsed() > timeoutMs) {
      return false;
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    QThread::msleep(1);
  }
  return true;
}

void pumpFor(int milliseconds) {
  QElapsedTimer timer;
  timer.start();
  while (timer.elapsed() < milliseconds) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    QThread::msleep(1);
  }
}

PageInfo makePage(int number) {
  return PageInfo(PageId(ImageId(QString("p%1.tif").arg(number))), ImageMetadata(), 1, false, false);
}

const char* singleName(SingleJob kind) {
  switch (kind) {
    case SingleJob::RenderAhead:
      return "renderAhead";
    case SingleJob::FillExport:
      return "fillExport";
    case SingleJob::ComicPage:
      return "comicPage";
    case SingleJob::PreviewRender:
      return "previewRender";
  }
  return "";
}

// A scheduler with every signal written to a log, one entry per emission.
class Harness {
 public:
  Harness() {
    g_releaseAll = false;
    g_running = 0;
    g_maxRunning = 0;
    connectLog();
  }

  ~Harness() { g_releaseAll = true; }

  FakeTaskPtr make(const QString& name,
                   BackgroundTask::Type type = BackgroundTask::INTERACTIVE,
                   bool gated = true,
                   bool ignoreCancel = false) {
    const auto task = std::make_shared<FakeTask>(type, gated, ignoreCancel);
    names[task.get()] = name;
    return task;
  }

  int count(const QString& prefix) const {
    return int(std::count_if(log.begin(), log.end(), [&](const QString& entry) { return entry.startsWith(prefix); }));
  }

  PageJobScheduler scheduler;
  QStringList log;
  std::map<const BackgroundTask*, QString> names;
  std::function<void(SingleJob, const PageId&)> onSingle;
  std::function<void()> onBatchCompleted;
  std::function<void(const BackgroundTaskPtr&)> onPageResult;

 private:
  void connectLog() {
    connect(&PageJobScheduler::resultArrived,
            [this](bool cancelled) { log << QString("arrived:%1").arg(int(cancelled)); });
    connect(&PageJobScheduler::pageResult, [this](const BackgroundTaskPtr& task, const FilterResultPtr&) {
      log << "page:" + names[task.get()];
      if (onPageResult) {
        onPageResult(task);
      }
    });
    connect(&PageJobScheduler::taskDropped,
            [this](const BackgroundTaskPtr& task) { log << "dropped:" + names[task.get()]; });
    connect(&PageJobScheduler::batchPageSelected,
            [this](const PageId& page) { log << "selected:" + page.imageId().filePath(); });
    connect(&PageJobScheduler::batchCompleted, [this] { onBatchCompletedSlot(); });
    connectSingles();
  }

  void connectSingles() {
    connect(&PageJobScheduler::renderAheadFinished,
            [this](const PageId& page, const FilterResultPtr&) { single(SingleJob::RenderAhead, page); });
    connect(&PageJobScheduler::fillExportFinished,
            [this](const PageId& page, const FilterResultPtr&) { single(SingleJob::FillExport, page); });
    connect(&PageJobScheduler::comicPageFinished,
            [this](const PageId& page, const FilterResultPtr&) { single(SingleJob::ComicPage, page); });
    connect(&PageJobScheduler::previewRenderFinished,
            [this](const PageId& page, const FilterResultPtr&) { single(SingleJob::PreviewRender, page); });
  }

  template <typename Signal, typename Slot>
  void connect(Signal signal, Slot slot) {
    QObject::connect(&scheduler, signal, &scheduler, slot);
  }

  void single(SingleJob kind, const PageId& page) {
    log << QString::fromLatin1(singleName(kind)) + ":" + page.imageId().filePath();
    if (onSingle) {
      onSingle(kind, page);
    }
  }

  void onBatchCompletedSlot() {
    log << "completed";
    if (onBatchCompleted) {
      onBatchCompleted();
    }
  }
};

void checkInteractive() {
  Harness h;
  const FakeTaskPtr first = h.make("t1");
  const FakeTaskPtr second = h.make("t2");
  h.scheduler.submitInteractive(makePage(1), first);
  require(pumpUntil([&] { return first->started.load(); }), "first interactive task never started");
  h.scheduler.submitInteractive(makePage(2), second);
  require(pumpUntil([&] { return h.log.contains("dropped:t1"); }), "cancelled interactive task did not end");
  require(!h.scheduler.interactiveIdle(), "interactive idle while a job runs");
  second->gateOpen = true;
  require(pumpUntil([&] { return h.log.contains("page:t2"); }), "second interactive result missing");
  require(h.log == (QStringList{"dropped:t1", "arrived:0", "page:t2"}),
          "interactive order: " + h.log.join(",").toStdString());
  require(h.scheduler.interactiveIdle(), "interactive not idle after its result");
}

void checkCancelAfterResult() {
  Harness h;
  const FakeTaskPtr task = h.make("t", BackgroundTask::INTERACTIVE, false);
  h.scheduler.submitInteractive(makePage(1), task);
  while (!task->done) {
    QThread::msleep(1);
  }
  h.scheduler.cancelInteractive();
  require(pumpUntil([&] { return h.log.contains("dropped:t"); }), "late cancel did not give taskDropped");
  require(h.log == (QStringList{"arrived:1", "dropped:t"}), "late cancel order: " + h.log.join(",").toStdString());
}

void checkCancelFromResultArrived() {
  Harness h;
  QObject::connect(&h.scheduler, &PageJobScheduler::resultArrived, &h.scheduler,
                   [&h] { h.scheduler.cancelInteractive(); });
  const FakeTaskPtr task = h.make("t", BackgroundTask::INTERACTIVE, false);
  h.scheduler.submitInteractive(makePage(1), task);
  require(pumpUntil([&] { return h.log.contains("dropped:t"); }), "cancel inside resultArrived was ignored");
  require(h.count("page:") == 0, "a result was delivered after the receiver cancelled it");
  require(h.log == (QStringList{"arrived:0", "dropped:t"}),
          "cancel inside resultArrived: " + h.log.join(",").toStdString());
}

void checkOneSingleKind(SingleJob kind) {
  Harness h;
  const QString name = QString::fromLatin1(singleName(kind));
  bool runningInSlot = true;
  bool resubmitted = false;
  const FakeTaskPtr second = h.make("second", BackgroundTask::BATCH, false);
  h.onSingle = [&](SingleJob finished, const PageId&) {
    runningInSlot = h.scheduler.singleRunning(finished);
    if (!resubmitted) {
      resubmitted = true;
      h.scheduler.submitSingle(finished, makePage(11).id(), second);
    }
  };
  h.scheduler.submitSingle(kind, makePage(10).id(), h.make("first", BackgroundTask::BATCH, false));
  require(h.scheduler.singleRunning(kind) && h.scheduler.singlePage(kind) == makePage(10).id(), "single not recorded");
  require(pumpUntil([&] { return h.count(name + ":") == 2; }), name.toStdString() + ": results missing");
  require(!runningInSlot, name.toStdString() + ": still running inside its slot");
  require(h.count("page:") == 0, name.toStdString() + ": a page result was emitted");
  require(h.log.filter(":p1").size() == 2 && h.log.filter(name + ":").size() == 2,
          name.toStdString() + ": wrong signal");
  require(!h.scheduler.singleRunning(kind), name.toStdString() + ": still running after both results");
  h.onSingle = nullptr;
  h.log.clear();
  const FakeTaskPtr late = h.make("late", BackgroundTask::BATCH, false);
  h.scheduler.submitSingle(kind, makePage(12).id(), late);
  while (!late->done) {
    QThread::msleep(1);
  }
  h.scheduler.cancelSingle(kind);
  require(!h.scheduler.singleRunning(kind) && h.scheduler.singlePage(kind).isNull(),
          name.toStdString() + ": slot kept");
  require(pumpUntil([&] { return h.log.contains("dropped:late"); }), name.toStdString() + ": no taskDropped");
  require(h.log == (QStringList{"arrived:1", "dropped:late"}),
          name.toStdString() + ": late: " + h.log.join(",").toStdString());
}

void checkSingles() {
  for (const SingleJob kind :
       {SingleJob::RenderAhead, SingleJob::FillExport, SingleJob::ComicPage, SingleJob::PreviewRender}) {
    checkOneSingleKind(kind);
  }
}

std::vector<FakeTaskPtr> addBatchJobs(Harness& h, int count) {
  std::vector<FakeTaskPtr> tasks;
  for (int index = 0; index < count; ++index) {
    tasks.push_back(h.make(QString("b%1").arg(index), BackgroundTask::BATCH));
    h.scheduler.addBatchJob(makePage(20 + index), tasks.back());
  }
  return tasks;
}

void openGates(const std::vector<FakeTaskPtr>& tasks) {
  for (const FakeTaskPtr& task : tasks) {
    task->gateOpen = true;
  }
}

void checkBatch() {
  ApplicationSettings::getInstance().setBatchProcessingThreads(2);
  Harness h;
  h.scheduler.beginBatch();
  const std::vector<FakeTaskPtr> tasks = addBatchJobs(h, 5);
  h.onBatchCompleted = [&h] { h.scheduler.stopBatch(); };
  require(h.scheduler.startBatch(), "startBatch found no jobs");
  pumpFor(100);
  require(g_running <= 2, "more than two batch jobs run at once");
  openGates(tasks);
  require(pumpUntil([&] { return h.log.contains("completed"); }), "batch never completed");
  require(h.count("page:") == 5, "batch results: " + h.log.join(",").toStdString());
  require(h.count("completed") == 1, "batchCompleted more than once");
  require(h.log.lastIndexOf("completed") > h.log.lastIndexOf(QRegularExpression("^page:")),
          "completed before the last result");
  require(g_maxRunning <= 2, "more than two batch jobs ran at once");
  require(h.count("selected:") >= 1, "no page selected after a top-up");
  require(!h.scheduler.batchRunning(), "batch still open after batchCompleted");
}

void checkEmptyBatch() {
  Harness h;
  h.scheduler.beginBatch();
  require(h.scheduler.batchRunning(), "batch not open");
  require(!h.scheduler.startBatch(), "startBatch with no jobs returned true");
  h.scheduler.stopBatch();
  require(!h.scheduler.batchRunning(), "batch open after stopBatch");
}

void checkStopBatchFromResult() {
  ApplicationSettings::getInstance().setBatchProcessingThreads(2);
  Harness h;
  h.scheduler.beginBatch();
  const std::vector<FakeTaskPtr> tasks = addBatchJobs(h, 5);
  BackgroundTaskPtr firstResult;
  h.onPageResult = [&](const BackgroundTaskPtr& task) {
    if (!firstResult) {
      firstResult = task;
      h.scheduler.stopBatch();
    }
  };
  require(h.scheduler.startBatch(), "startBatch found no jobs");
  openGates(tasks);
  require(pumpUntil([&] { return h.count("page:") >= 1; }), "no batch result");
  pumpFor(300);
  require(h.count("completed") == 0, "batchCompleted after stopBatch");
  require(!h.scheduler.batchRunning(), "batch open after stopBatch");
  int started = 0;
  for (const FakeTaskPtr& task : tasks) {
    started += task->started ? 1 : 0;
    require(task.get() == firstResult.get() || !task->started || task->isCancelled(),
            "a running job was not cancelled");
  }
  require(started <= 2, "jobs were submitted after stopBatch");
}

void checkCancelPages() {
  ApplicationSettings::getInstance().setBatchProcessingThreads(2);
  Harness h;
  const FakeTaskPtr interactive = h.make("i");
  h.scheduler.submitInteractive(makePage(1), interactive);
  h.scheduler.beginBatch();
  const std::vector<FakeTaskPtr> tasks = addBatchJobs(h, 3);
  require(h.scheduler.startBatch(), "startBatch found no jobs");
  require(h.scheduler.batchSelectedPage().id() == makePage(20).id(), "first batch page not selected");
  h.scheduler.cancelPages({makePage(1).id(), makePage(20).id(), makePage(22).id()});
  require(interactive->isCancelled(), "interactive job of a removed page not cancelled");
  require(tasks[0]->isCancelled(), "batch job of a removed page not cancelled");
  require(h.scheduler.batchSelectedPage().id() != makePage(20).id(), "removed page still selected");
  openGates(tasks);
  interactive->gateOpen = true;
  pumpFor(300);
  require(!tasks[2]->started, "a removed queued job was still submitted");
  h.scheduler.stopBatch();
}

void checkShutdown() {
  Harness h;
  const FakeTaskPtr interactive = h.make("i", BackgroundTask::INTERACTIVE, true, true);
  const FakeTaskPtr batch = h.make("b", BackgroundTask::BATCH, true, true);
  h.scheduler.submitInteractive(makePage(1), interactive);
  h.scheduler.beginBatch();
  h.scheduler.addBatchJob(makePage(2), batch);
  require(h.scheduler.startBatch(), "startBatch found no jobs");
  require(pumpUntil([&] { return interactive->started.load() && batch->started.load(); }), "tasks did not start");
  h.scheduler.shutdown();
  require(interactive->done && batch->done, "shutdown returned before the running tasks ended");
}

// Mirrors LoadFileTask: the cancellation is caught inside the task, which then returns no result.
class SwallowingTask : public BackgroundTask {
 public:
  explicit SwallowingTask(Type type) : BackgroundTask(type) {}

  FilterResultPtr operator()() override {
    started = true;
    try {
      while (!isCancelled() && !g_releaseAll) {
        QThread::msleep(1);
      }
      throwIfCancelled();
      return std::make_shared<FakeResult>();
    } catch (const CancelledException&) {
      return nullptr;
    }
  }

  std::atomic<bool> started{false};
};

// A task that ends its own cancellation without a result still reports back once, as "dropped".
void checkSwallowedCancel() {
  Harness h;
  const auto interactive = std::make_shared<SwallowingTask>(BackgroundTask::INTERACTIVE);
  h.names[interactive.get()] = "i";
  h.scheduler.submitInteractive(makePage(1), interactive);
  require(pumpUntil([&] { return interactive->started.load(); }), "swallowing task did not start");
  h.scheduler.cancelInteractive();
  require(pumpUntil([&] { return h.count("dropped:i") > 0; }), "a swallowed cancel was never reported");
  pumpFor(200);
  require(h.log == (QStringList{"dropped:i"}), "swallowed cancel: " + h.log.join(",").toStdString());
  require(h.scheduler.interactiveIdle(), "interactive not idle after a swallowed cancel");

  h.log.clear();
  const auto single = std::make_shared<SwallowingTask>(BackgroundTask::BATCH);
  h.names[single.get()] = "s";
  h.scheduler.submitSingle(SingleJob::RenderAhead, makePage(2).id(), single);
  require(pumpUntil([&] { return single->started.load(); }), "swallowing single did not start");
  h.scheduler.cancelSingle(SingleJob::RenderAhead);
  require(pumpUntil([&] { return h.count("dropped:s") > 0; }), "a swallowed single cancel was never reported");
  pumpFor(200);
  require(h.log == (QStringList{"dropped:s"}), "swallowed single cancel: " + h.log.join(",").toStdString());
  require(!h.scheduler.singleRunning(SingleJob::RenderAhead), "single slot kept after a swallowed cancel");
}

// A task cancelled before a worker picks it up is reported too, exactly once, and never runs.
void checkCancelledBeforeStart() {
  WorkerThreadPool pool;
  int dropped = 0;
  int results = 0;
  QObject::connect(&pool, &WorkerThreadPool::taskDropped, &pool, [&](const BackgroundTaskPtr&) { ++dropped; });
  QObject::connect(&pool, &WorkerThreadPool::taskResult, &pool,
                   [&](const BackgroundTaskPtr&, const FilterResultPtr&) { ++results; });
  const FakeTaskPtr task = std::make_shared<FakeTask>(BackgroundTask::BATCH, false, false);
  task->cancel();
  pool.submitTask(task);
  require(pumpUntil([&] { return dropped > 0; }), "a task cancelled before it started was never reported");
  pumpFor(200);
  require(dropped == 1 && results == 0,
          "cancelled before start: dropped " + std::to_string(dropped) + ", results " + std::to_string(results));
  require(!task->started, "a task cancelled before it started ran");
  pool.shutdown();
}

// A task that returns no result without being cancelled is one drop, no page result, and leaves the scheduler idle
// (queue entry, single slot and batch all released).
class NullTask : public BackgroundTask {
 public:
  explicit NullTask(Type type) : BackgroundTask(type) {}
  FilterResultPtr operator()() override { return nullptr; }
};

void checkNullResult() {
  Harness h;
  const auto interactive = std::make_shared<NullTask>(BackgroundTask::INTERACTIVE);
  h.names[interactive.get()] = "i";
  h.scheduler.submitInteractive(makePage(1), interactive);
  require(pumpUntil([&] { return h.count("dropped:i") > 0; }), "a null result was not reported as a drop");
  pumpFor(200);
  require(h.log == (QStringList{"dropped:i"}), "null result: " + h.log.join(",").toStdString());
  require(h.scheduler.interactiveIdle(), "interactive not idle after a null result");

  h.log.clear();
  const auto single = std::make_shared<NullTask>(BackgroundTask::BATCH);
  h.names[single.get()] = "s";
  h.scheduler.submitSingle(SingleJob::PreviewRender, makePage(2).id(), single);
  require(pumpUntil([&] { return h.count("dropped:s") > 0; }), "a null single result was not reported as a drop");
  pumpFor(200);
  require(h.log == (QStringList{"dropped:s"}), "null single result: " + h.log.join(",").toStdString());
  require(!h.scheduler.singleRunning(SingleJob::PreviewRender), "single slot kept after a null result");

  h.log.clear();
  h.scheduler.beginBatch();
  const auto first = std::make_shared<NullTask>(BackgroundTask::BATCH);
  const FakeTaskPtr second = h.make("second", BackgroundTask::BATCH, false);
  h.names[first.get()] = "first";
  h.scheduler.addBatchJob(makePage(30), first);
  h.scheduler.addBatchJob(makePage(31), second);
  require(h.scheduler.startBatch(), "startBatch found no jobs");
  require(pumpUntil([&] { return h.count("completed") > 0; }), "a null batch result stalled the batch");
  require(h.count("dropped:first") == 1 && h.count("page:second") == 1, "null batch: " + h.log.join(",").toStdString());
  h.scheduler.stopBatch();
}

int schedulerChecks() {
  checkInteractive();
  checkCancelAfterResult();
  checkCancelFromResultArrived();
  checkSingles();
  checkBatch();
  checkEmptyBatch();
  checkStopBatchFromResult();
  checkCancelPages();
  checkSwallowedCancel();
  checkCancelledBeforeStart();
  checkNullResult();
  checkShutdown();
  std::cout << "page job scheduler checks passed" << std::endl;
  return 0;
}

void requireCommand(const QString& line, const QString& program, const QStringList& arguments) {
  const batch_end_alarm::Command command = batch_end_alarm::parse(line);
  require(command.program == program && command.arguments == arguments, "parse: " + line.toStdString());
}

int batchEndAlarmChecks() {
  requireCommand("play /usr/share/sounds/freedesktop/stereo/bell.oga", "play",
                 {"/usr/share/sounds/freedesktop/stereo/bell.oga"});
  requireCommand("\"C:/Program Files/Player/play.exe\" \"a b.wav\"", "C:/Program Files/Player/play.exe", {"a b.wav"});
  // No shell: these characters are ordinary words.
  requireCommand("beep; rm -rf x", "beep;", {"rm", "-rf", "x"});
  requireCommand("a | b && c > d", "a", {"|", "b", "&&", "c", ">", "d"});
  requireCommand("", QString(), {});
  requireCommand("   ", QString(), {});
  std::cout << "batch end alarm checks passed" << std::endl;
  return 0;
}
// A provider that lists the pages of the session under test.
class SessionPages : public PageSelectionProvider {
 public:
  ProjectSession* session = nullptr;
  PageSequence allPages() const override {
    return session ? session->pages()->toPageSequence(PAGE_VIEW) : PageSequence();
  }
  std::set<PageId> selectedPages() const override { return {}; }
  std::vector<PageRange> selectedRanges() const override { return {}; }
};

// A session that owns its provider, as the main window owns its page selection accessor.
struct SessionFixture {
  SessionFixture() : provider(std::make_shared<SessionPages>()), session(PageSelectionAccessor(provider)) {
    provider->session = &session;
  }

  std::shared_ptr<SessionPages> provider;
  ProjectSession session;
};

QByteArray readFile(const QString& path) {
  QFile file(path);
  require(file.open(QIODevice::ReadOnly), "cannot read " + path.toStdString());
  return file.readAll();
}

QStringList filesIn(const QString& folder) {
  return QDir(folder).entryList(QDir::Files | QDir::Hidden | QDir::System, QDir::Name);
}

void writeScan(const QString& path) {
  QDir().mkpath(QFileInfo(path).absolutePath());
  QImage scan(800, 1000, QImage::Format_Grayscale8);
  scan.fill(235);
  for (int row = 0; row < 12; ++row) {
    for (int y = 120 + row * 60; y < 150 + row * 60; ++y) {
      std::memset(scan.scanLine(y) + 100, 20, 600);
    }
  }
  scan.setDotsPerMeterX(11811);
  scan.setDotsPerMeterY(11811);
  require(TiffWriter::writeImage(path, scan), "scan fixture");
}

ImageInfo scanInfo(const QString& path) {
  return ImageInfo(ImageId(path), ImageMetadata(QSize(800, 1000), Dpi(300, 300)), 1, false, false);
}

std::shared_ptr<ProjectPages> makePages(const QStringList& paths) {
  std::vector<ImageInfo> images;
  for (const QString& path : paths) {
    images.push_back(scanInfo(path));
  }
  return std::make_shared<ProjectPages>(images, Qt::LeftToRight);
}

// Three scans: page.tif in two folders (same file name) and c.tif.
struct Scans {
  explicit Scans(const QString& root)
      : first(root + "/a/page.tif"), sameName(root + "/b/page.tif"), other(root + "/c.tif") {
    for (const QString& path : {first, sameName, other}) {
      writeScan(path);
    }
  }

  QString first;
  QString sameName;
  QString other;
};

void checkSessionFresh(const Scans& scans, const QString& root) {
  SessionFixture fixture;
  ProjectSession& session = fixture.session;
  require(!session.isLoaded() && !session.thumbnailCache(), "a fresh session is loaded");
  require(session.pages()->numImages() == 0 && session.stages(), "a fresh session has pages or no stages");

  const QString outDir = root + "/out";
  session.replace(makePages({scans.first, scans.other}), outDir, QString(), nullptr);
  require(session.isLoaded() && QDir(outDir + "/cache").exists(), "replace did not load the project");
  require(session.thumbnailCache() && session.created().isValid() && session.comicBook().isDefault(),
          "replace left the thumbnail cache, the creation time or the comic settings out");
  require(session.projectFile().isEmpty(), "a new project has a file");
  session.replace(std::make_shared<ProjectPages>(), QString(), QString(), nullptr);
  require(!session.isLoaded() && !session.thumbnailCache(), "an empty replace left a project");
}

// Saves the session with a cover and a selected page, and opens it again in a new session.
void reopen(const QString& projectPath, SessionFixture& reopened) {
  QDomDocument doc;
  require(bool(doc.setContent(readFile(projectPath))), "the project file is not XML");
  ProjectReader reader(doc, projectPath);
  require(reader.success(), "the project file does not read back");
  reopened.session.replace(reader.pages(), reader.outputDirectory(), projectPath, &reader);
}

void checkSessionSave(const Scans& scans, const QString& root) {
  SessionFixture fixture;
  ProjectSession& session = fixture.session;
  session.replace(makePages({scans.first, scans.other}), root + "/out", QString(), nullptr);
  const QDateTime created = QDateTime::fromSecsSinceEpoch(1700000000);
  session.setCreated(created);
  comic::Settings book;
  book.covers[comic::FC] = scans.other;
  session.setComicBook(book);
  const PageId chosen = session.pages()->toPageSequence(PAGE_VIEW).pageAt(1).id();
  session.setSelectedPage(chosen, PAGE_VIEW);

  const QString projectPath = root + "/book.ScanTailor";
  require(session.save(projectPath), "save failed");
  require(filesIn(root) == QStringList({"book.ScanTailor", "c.tif"}), "save left a temporary file");

  SessionFixture reopened;
  reopen(projectPath, reopened);
  ProjectSession& again = reopened.session;
  require(again.created() == created && again.comicBook() == book, "the creation time or the covers did not survive");
  // The reader names a file next to the project "./c.tif"; the same file all the same.
  const PageId selected = again.selectedPage().get(PAGE_VIEW);
  require(QDir::cleanPath(selected.imageId().filePath()) == chosen.imageId().filePath()
              && selected.subPage() == chosen.subPage(),
          "the selected page did not survive");
  require(again.projectFile() == projectPath, "the project file name did not survive");

  // Unsaved changes: exact tests, then the cached answer that holds until the file changes.
  require(!again.hasUnsavedChanges(true), "a reopened project has unsaved changes");
  comic::Settings changed = book;
  changed.covers[comic::BC] = scans.first;
  again.setComicBook(changed);
  require(again.hasUnsavedChanges(true), "a changed cover is not an unsaved change");
  again.setComicBook(book);
  require(again.hasUnsavedChanges(false), "the cached answer was not reused");
  require(!again.hasUnsavedChanges(true), "the exact test kept the cached answer");
  again.setComicBook(changed);
  require(again.hasUnsavedChanges(true), "the exact test missed a change");
  again.setComicBook(book);
  QFile projectFile(projectPath);
  require(projectFile.open(QIODevice::ReadWrite), "cannot touch the project file");
  require(projectFile.setFileTime(QDateTime::currentDateTime().addSecs(10), QFileDevice::FileModificationTime),
          "cannot set the project file time");
  projectFile.close();
  require(!again.hasUnsavedChanges(false), "the cached answer outlived a change of the project file");
}

void checkSessionClose(const Scans& scans, const QString& root) {
  SessionFixture fixture;
  ProjectSession& session = fixture.session;
  session.replace(makePages({scans.first, scans.other}), root + "/out", QString(), nullptr);
  const QString projectPath = root + "/book.ScanTailor";
  session.setProjectFile(projectPath);
  require(session.save(projectPath), "save failed");

  require(session.checkBeforeClose() == ProjectSession::CloseCheck::Unchanged, "a saved project is changed");
  require(filesIn(root).filter("Backup.").isEmpty(), "an unchanged project left a backup");

  comic::Settings changed;
  changed.covers[comic::FC] = scans.other;
  session.setComicBook(changed);
  require(session.checkBeforeClose() == ProjectSession::CloseCheck::Changed, "a changed project is unchanged");
  require(filesIn(root).contains("Backup.book.ScanTailor"), "a changed project left no backup");
  require(session.replaceProjectFileWithBackup(), "the backup did not replace the project file");
  const QString fresh = root + "/fresh.ScanTailor";
  require(session.save(fresh), "save failed");
  require(readFile(projectPath) == readFile(fresh), "the replaced project file differs from a fresh save");
  require(filesIn(root).filter("Backup.").isEmpty(), "the replace left a backup");

  changed.covers[comic::BC] = scans.first;
  session.setComicBook(changed);
  require(session.checkBeforeClose() == ProjectSession::CloseCheck::Changed, "a second change is unchanged");
  session.discardBackup();
  require(filesIn(root).filter("Backup.").isEmpty(), "discardBackup left the backup");
}

class MovingRelinker : public AbstractRelinker {
 public:
  MovingRelinker(const QString& from, const QString& to) : m_from(from), m_to(to) {}

  QString substitutionPathFor(const RelinkablePath& path) const override {
    return path.normalizedPath() == m_from ? m_to : path.normalizedPath();
  }

 private:
  QString m_from;
  QString m_to;
};

void checkSessionEdits(const Scans& scans, const QString& root) {
  SessionFixture fixture;
  ProjectSession& session = fixture.session;
  const QString outDir = root + "/out";
  session.replace(makePages({scans.first, scans.other}), outDir, QString(), nullptr);

  const PageId firstPage = session.pages()->toPageSequence(PAGE_VIEW).pageAt(0).id();
  const std::vector<PageInfo> inserted
      = session.insertImage(scanInfo(scans.sameName), AFTER, firstPage.imageId(), PAGE_VIEW);
  require(inserted.size() == 1, "insertImage did not return the page");
  require(session.fileNames().filePathFor(inserted.front().id()) != session.fileNames().filePathFor(firstPage),
          "two scans with one file name share an output file");

  session.setLayoutDirection(Qt::RightToLeft);
  require(
      session.pages()->layoutDirection() == Qt::RightToLeft && session.fileNames().layoutDirection() == Qt::RightToLeft,
      "the layout directions disagree");

  const QString moved = RelinkablePath::normalize(root + "/moved");
  QDir().mkpath(moved);
  session.relink(MovingRelinker(RelinkablePath::normalize(outDir), moved));
  require(session.fileNames().outDir() == moved && QDir(moved + "/cache").exists(),
          "relinking did not move the output folder");
}

void checkSessionTasks(const Scans& scans, const QString& root) {
  SessionFixture fixture;
  ProjectSession& session = fixture.session;
  const QString outDir = root + "/out";
  session.replace(makePages({scans.first, scans.other}), outDir, QString(), nullptr);

  const PageSequence pages = session.pages()->toPageSequence(PAGE_VIEW);
  const PageInfo page = pages.pageAt(0);
  const PageInfo untouched = pages.pageAt(1);
  const int outputIdx = session.stages()->outputFilterIdx();
  const QString outputPath = session.fileNames().filePathFor(page.id());
  require(!QFileInfo::exists(outputPath), "the output exists before processing");

  const BackgroundTaskPtr task = session.createPageTask(page, outputIdx, true, false);
  const FilterResultPtr result = (*task)();
  require(reachedStage(result, session.stages()->outputFilter()), "the page task did not reach Output");
  require(QFileInfo::exists(outputPath), "the page task wrote no output file");

  output::OutputReadinessCollector ready;
  session.createReadinessCheck(outputIdx)->process(page, &ready);
  require(ready.current, "the processed page is not current");
  output::OutputReadinessCollector notReady;
  session.createReadinessCheck(outputIdx)->process(untouched, &notReady);
  require(!notReady.current, "an unprocessed page is current");

  const QString plantedPath = session.fileNames().filePathFor(untouched.id());
  QFile planted(plantedPath);
  require(planted.open(QIODevice::WriteOnly) && planted.write("not STA's file") > 0, "cannot plant a file");
  planted.close();
  session.eraseOutputFiles({page.id()});
  require(!QFileInfo::exists(outputPath), "eraseOutputFiles kept the output STA wrote");
  require(QFileInfo::exists(plantedPath), "eraseOutputFiles deleted a file STA did not write");
}

void plantFile(const QString& path, const QByteArray& bytes) {
  QDir().mkpath(QFileInfo(path).absolutePath());
  QFile file(path);
  require(file.open(QIODevice::WriteOnly) && file.write(bytes) > 0, "cannot plant " + path.toStdString());
}

// The record STA keeps for a page, with the given files in the slots of the layers and the main file.
output::OutputParams recordWith(const output::OutputParams& base,
                                const QString& mainFile,
                                const QString& foreground,
                                const QString& background) {
  using output::OutputFileParams;
  const auto recordOf
      = [](const QString& path) { return path.isEmpty() ? OutputFileParams() : OutputFileParams(QFileInfo(path)); };
  return output::OutputParams(base.outputImageParams(), base.sourceFileParams(), recordOf(mainFile),
                              recordOf(foreground), recordOf(background), OutputFileParams(), OutputFileParams(),
                              OutputFileParams(), base.pictureZones(), base.fillZones());
}

// A render deletes the layer files and the other split variants only when STA wrote them: a planted file
// without a record stays, a planted file with a matching record goes.
void checkOutputDeletesOnlyOwnFiles(const Scans& scans, const QString& root) {
  SessionFixture fixture;
  ProjectSession& session = fixture.session;
  session.replace(makePages({scans.first}), root + "/out", QString(), nullptr);
  const PageInfo page = session.pages()->toPageSequence(PAGE_VIEW).pageAt(0);
  require(page.id().subPage() == PageId::SINGLE_PAGE, "the fixture page is not a single page");
  const int outputIdx = session.stages()->outputFilterIdx();
  auto& settings = *session.stages()->outputFilter()->settings();
  const QString outputPath = session.fileNames().filePathFor(page.id());
  const auto render = [&] { (*session.createPageTask(page, outputIdx, true, false))(); };
  render();
  const std::unique_ptr<output::OutputParams> rendered = settings.getOutputParams(page.id());
  require(rendered != nullptr, "the first render stored no record");

  const QString fileName = QFileInfo(outputPath).fileName();
  const QString outDir = session.fileNames().outDir();
  const QString foreground = output::Utils::foregroundDir(outDir) + "/" + fileName;
  const QString background = output::Utils::backgroundDir(outDir) + "/" + fileName;
  const QString originalBackground = output::Utils::originalBackgroundDir(outDir) + "/" + fileName;
  const PageId leftId(page.id().imageId(), PageId::LEFT_PAGE);
  const PageId rightId(page.id().imageId(), PageId::RIGHT_PAGE);
  const QString left = session.fileNames().filePathFor(leftId);
  const QString right = session.fileNames().filePathFor(rightId);
  for (const QString& path : {foreground, originalBackground, left, background, right}) {
    plantFile(path, "planted " + path.toUtf8());
  }
  // Only the background layer and the right-page file were written by STA.
  settings.setOutputParams(page.id(), recordWith(*rendered, outputPath, QString(), background));
  settings.setOutputParams(rightId, recordWith(*rendered, right, QString(), QString()));

  // A failed main write keeps even the layers STA wrote: they go only after the main file is written.
  QFile::remove(outputPath);
  require(QDir().mkdir(outputPath), "cannot block the output path");
  try {
    render();
  } catch (const std::exception&) {
  }
  require(QFileInfo::exists(background), "a failed main write removed an old layer file");
  require(QDir().rmdir(outputPath), "cannot unblock the output path");

  // The failed write dropped the page's record (as it always has), so STA's claim on the layer is put back.
  settings.setOutputParams(page.id(), recordWith(*rendered, outputPath, QString(), background));
  render();
  require(QFileInfo::exists(foreground) && QFileInfo::exists(originalBackground),
          "a layer file STA did not write was deleted");
  require(QFileInfo::exists(left), "a split-page file STA did not write was deleted");
  require(!QFileInfo::exists(background), "a layer file STA wrote was kept");
  require(!QFileInfo::exists(right), "a split-page file STA wrote was kept");

  // Project info tells the user which files were left alone, and only those.
  const QStringList kept = settings.keptFiles();
  for (const QString& path : {foreground, originalBackground, left}) {
    require(kept.contains(QDir::toNativeSeparators(path)),
            "a file that was kept is not in the list: " + path.toStdString());
  }
  require(!kept.contains(QDir::toNativeSeparators(background)) && !kept.contains(QDir::toNativeSeparators(right)),
          "a file STA deleted is listed as kept");
}

// The autosave timer belongs to the project that started it: replacing the project stops it.
void checkSessionAutoSave(const Scans& scans, const QString& root) {
  SessionFixture fixture;
  ProjectSession& session = fixture.session;
  session.replace(makePages({scans.first}), root + "/out", QString(), nullptr);
  session.scheduleAutoSave();
  require(ProjectSession::TestAccess::autoSaveTimerActive(session), "scheduleAutoSave did not start the timer");
  session.replace(makePages({scans.other}), root + "/out", QString(), nullptr);
  require(!ProjectSession::TestAccess::autoSaveTimerActive(session), "replace left the autosave timer running");
}

// Moves a folder and everything under it, as the relinking dialog does with a replaced path prefix.
class PrefixRelinker : public AbstractRelinker {
 public:
  PrefixRelinker(const QString& from, const QString& to) : m_from(from), m_to(to) {}

  QString substitutionPathFor(const RelinkablePath& path) const override {
    const QString& normalized = path.normalizedPath();
    if (normalized == m_from || normalized.startsWith(m_from + QLatin1Char('/'))) {
      return m_to + normalized.mid(m_from.size());
    }
    return normalized;
  }

 private:
  QString m_from;
  QString m_to;
};

// Opens the saved project again after adding a page record that points to no image.
void reopenWithDamagedPageRecord(const QString& projectPath, SessionFixture& reopened) {
  QDomDocument doc;
  require(bool(doc.setContent(readFile(projectPath))), "the project file is not XML");
  QDomElement pages = doc.documentElement().namedItem("pages").toElement();
  QDomElement damaged = doc.createElement("page");
  damaged.setAttribute("id", 9999);
  damaged.setAttribute("imageId", 8888);
  damaged.setAttribute("subPage", "single");
  pages.appendChild(damaged);
  ProjectReader reader(doc, projectPath);
  require(reader.success() && reader.skippedRecords().total() == 1, "the damaged page record was not counted");
  reopened.session.replace(reader.pages(), reader.outputDirectory(), projectPath, &reader);
}

int autoSavesSeen(ProjectSession& session) {
  int seen = 0;
  const QMetaObject::Connection counting = QObject::connect(&session, &ProjectSession::autoSaveDue, [&] { ++seen; });
  ProjectSession::TestAccess::runAutoSaveTimeout(session);
  QObject::disconnect(counting);
  return seen;
}

// A project opened with records left out must not be overwritten by autosave; the first Save to the
// same file asks (the guard says so), and a Save As to another file does not.
void checkPartialProjectGuard(const Scans& scans, const QString& root) {
  SessionFixture fixture;
  fixture.session.replace(makePages({scans.first, scans.other}), root + "/out", QString(), nullptr);
  const QString projectPath = root + "/book.ScanTailor";
  require(fixture.session.save(projectPath), "save failed");

  ApplicationSettings::getInstance().setAutoSaveProjectEnabled(true);
  SessionFixture clean;
  reopen(projectPath, clean);
  require(!clean.session.saveGuard().active(), "a complete project is guarded");
  require(autoSavesSeen(clean.session) == 1, "autosave did not run for a complete project");

  SessionFixture partial;
  reopenWithDamagedPageRecord(projectPath, partial);
  PartialProjectGuard& guard = partial.session.saveGuard();
  require(guard.active() && guard.skippedRecords() == 1, "a project with a skipped record is not guarded");
  require(autoSavesSeen(partial.session) == 0, "autosave ran over a project opened with records left out");
  require(guard.needsOverwriteConfirmation(projectPath), "the first save to the same file would not ask");
  require(!guard.needsOverwriteConfirmation(root + "/copy.ScanTailor"), "a save to another file would ask");

  // Save As to another file: the project follows the new file, and autosave may write there.
  partial.session.setProjectFile(root + "/copy.ScanTailor");
  require(autoSavesSeen(partial.session) == 1, "autosave stayed off after a Save As to another file");
  partial.session.setProjectFile(projectPath);
  require(autoSavesSeen(partial.session) == 0, "the original file lost its protection");

  guard.release();  // The user chose Overwrite.
  require(autoSavesSeen(partial.session) == 1, "autosave stayed off after the overwrite was confirmed");
  ApplicationSettings::getInstance().setAutoSaveProjectEnabled(false);
}

// Cover files and the comic folder move with the project when its files are relinked.
void checkComicPathsRelink(const Scans& scans, const QString& root) {
  SessionFixture fixture;
  ProjectSession& session = fixture.session;
  session.replace(makePages({scans.first}), root + "/out", QString(), nullptr);
  const QString oldFolder = RelinkablePath::normalize(root + "/covers");
  const QString newFolder = RelinkablePath::normalize(root + "/moved-covers");
  comic::Settings book;
  book.covers[comic::FC] = oldFolder + "/front.jpg";
  book.covers[comic::BC] = scans.other;
  book.folder = oldFolder;
  session.setComicBook(book);

  session.relink(PrefixRelinker(oldFolder, newFolder));
  require(session.comicBook().covers[comic::FC] == newFolder + "/front.jpg",
          "the front cover did not follow the relink");
  require(session.comicBook().covers[comic::BC] == scans.other, "a cover outside the moved folder changed");
  require(session.comicBook().folder == newFolder, "the comic folder did not follow the relink");
}

int projectSessionChecks() {
  QTemporaryDir tmp;
  require(tmp.isValid(), "no temporary folder");
  const QString root = tmp.path();
  const Scans scans(root);
  const std::vector<std::pair<const char*, std::function<void(const Scans&, const QString&)>>> steps{
      {"fresh session and replace", checkSessionFresh},
      {"save, reopen, unsaved changes", checkSessionSave},
      {"close check and backup", checkSessionClose},
      {"insert, layout direction, relink", checkSessionEdits},
      {"page task, readiness check, erase", checkSessionTasks},
      {"render deletes only STA's own files", checkOutputDeletesOnlyOwnFiles},
      {"autosave timer stops on replace", checkSessionAutoSave},
      {"a partly read project is protected", checkPartialProjectGuard},
      {"comic paths follow a relink", checkComicPathsRelink},
  };
  for (const auto& step : steps) {
    // Every step starts with the scans only, so one cannot depend on another's files.
    QDir(root + "/out").removeRecursively();
    QDir(root + "/moved").removeRecursively();
    // The project's output folder exists before it is opened; the session only adds "cache" to it.
    QDir().mkpath(root + "/out");
    for (const QString& name : {"fresh.ScanTailor", "book.ScanTailor", "Backup.book.ScanTailor"}) {
      QFile::remove(root + "/" + name);
    }
    step.second(scans, root);
    std::cout << step.first << ": ok" << std::endl;
  }
  std::cout << "project session checks passed" << std::endl;
  return 0;
}
// A session with three scans, a scheduler and an exporter whose hooks record what the window would do.
class ExporterFixture {
 public:
  ExporterFixture(const Scans& scans, const QString& root) {
    QDir().mkpath(root + "/out");
    m_session.session.replace(makePages({scans.first, scans.sameName, scans.other}), root + "/out", QString(), nullptr);
    ComicBookExporter::Hooks hooks;
    hooks.invalidateThumbnail = [this](const PageId& page) { invalidated.push_back(page); };
    hooks.projectInfoChanged = [this] { ++infoChanged; };
    hooks.removePage = [this](const PageId& page) { removed.push_back(page); };
    exporter = std::make_unique<ComicBookExporter>(m_session.session, scheduler, nullptr, hooks);
    QObject::connect(exporter.get(), &ComicBookExporter::processingProgress, exporter.get(),
                     [this](int done, int total) { onProgress(done, total); });
    QObject::connect(exporter.get(), &ComicBookExporter::processingFinished, exporter.get(),
                     [this](bool stopped) { finished.push_back(stopped); });
  }

  ~ExporterFixture() {
    exporter.reset();
    scheduler.shutdown();
  }

  ProjectSession& session() { return m_session.session; }

  // Output that is no longer recorded: the pages are not up to date again.
  void makeStale() {
    for (const PageInfo& page : session().pages()->toPageSequence(PAGE_VIEW)) {
      session().stages()->outputFilter()->settings()->removeOutputParams(page.id());
    }
  }

  void forgetLog() {
    progress.clear();
    finished.clear();
    invalidated.clear();
    onStep = nullptr;
  }

  PageJobScheduler scheduler;
  std::unique_ptr<ComicBookExporter> exporter;
  std::vector<std::pair<int, int>> progress;
  std::vector<bool> finished;
  std::vector<PageId> invalidated;
  std::vector<PageId> removed;
  int infoChanged = 0;
  std::function<void(int done)> onStep;  // called with the pages done, at every progress report

 private:
  void onProgress(int done, int total) {
    progress.emplace_back(done, total);
    // The finished page's slot is free before the report, so the next one may be submitted.
    require(!scheduler.singleRunning(SingleJob::ComicPage), "a comic page job ran during its own report");
    if (onStep) {
      onStep(done);
    }
  }

  SessionFixture m_session;
};

void checkComicAll(ExporterFixture& fixture) {
  ComicBookExporter& exporter = *fixture.exporter;
  require(exporter.countPagesNotCurrent() == 3, "the project did not start with three stale pages");
  exporter.startProcessing();
  require(fixture.scheduler.singleRunning(SingleJob::ComicPage), "the first page was not submitted");
  require(pumpUntil([&] { return !fixture.finished.empty(); }, 120000), "processing did not finish");
  const std::vector<std::pair<int, int>> expected{{0, 3}, {1, 3}, {2, 3}, {3, 3}};
  require(fixture.progress == expected, "the progress reports are not 0/3 to 3/3");
  require(fixture.finished == std::vector<bool>{false}, "processing did not end as finished");
  require(exporter.pagesDone() == 3 && exporter.countPagesNotCurrent() == 0, "pages are still not current");
  for (const QString& file : exporter.finishedPageFiles()) {
    require(QFileInfo::exists(file), "a page has no output file: " + file.toStdString());
  }
  require(fixture.invalidated.size() == 3, "a thumbnail was not refreshed for every page");
  require(fixture.infoChanged >= 1, "the project info was not refreshed at the end");
}

void checkComicStop(ExporterFixture& fixture) {
  ComicBookExporter& exporter = *fixture.exporter;
  fixture.makeStale();
  fixture.forgetLog();
  require(exporter.countPagesNotCurrent() == 3, "the pages are not stale again");
  fixture.onStep = [&](int done) {
    if (done == 1) {
      exporter.stopProcessing();
    }
  };
  exporter.startProcessing();
  require(pumpUntil([&] { return !fixture.finished.empty(); }, 120000), "a stopped run did not finish");
  require(fixture.finished == std::vector<bool>{true}, "a stopped run did not end as stopped");
  require(exporter.pagesDone() == 1 && exporter.countPagesNotCurrent() == 2, "the stop did not leave one page done");
}

void checkComicBatch(ExporterFixture& fixture) {
  ComicBookExporter& exporter = *fixture.exporter;
  fixture.forgetLog();
  fixture.scheduler.beginBatch();
  exporter.startProcessing();
  require(fixture.finished == std::vector<bool>{true}, "a run during a batch did not end at once");
  require(!fixture.scheduler.singleRunning(SingleJob::ComicPage), "a run during a batch submitted a job");
  require(exporter.countPagesNotCurrent() == -1, "the count is known during a batch");
  fixture.scheduler.stopBatch();
}

void checkComicProjectReplaced(ExporterFixture& fixture) {
  ComicBookExporter& exporter = *fixture.exporter;
  fixture.makeStale();
  fixture.forgetLog();
  exporter.startProcessing();
  require(fixture.scheduler.singleRunning(SingleJob::ComicPage), "no page is running");
  exporter.projectReplaced();
  require(!fixture.scheduler.singleRunning(SingleJob::ComicPage), "the running page was not cancelled");
  require(fixture.finished == std::vector<bool>{true}, "the run did not end as stopped");
  // The cancelled page ends, and nothing follows it: no next page of the old project.
  pumpFor(1500);
  require(!fixture.scheduler.singleRunning(SingleJob::ComicPage), "a page was submitted after the project changed");
  require(fixture.progress.size() == 1 && fixture.invalidated.empty(),
          "the old run reported after the project changed");
}

int comicProcessingChecks() {
  QTemporaryDir tmp;
  require(tmp.isValid(), "no temporary folder");
  const Scans scans(tmp.path());
  ExporterFixture fixture(scans, tmp.path());
  checkComicAll(fixture);
  std::cout << "all pages processed one at a time: ok" << std::endl;
  checkComicStop(fixture);
  std::cout << "stop after the first page: ok" << std::endl;
  checkComicBatch(fixture);
  std::cout << "refused during a batch: ok" << std::endl;
  checkComicProjectReplaced(fixture);
  std::cout << "project replaced while a page runs: ok" << std::endl;
  std::cout << "comic processing checks passed" << std::endl;
  return 0;
}
}  // namespace

int main(int argc, char** argv) {
  Application app(argc, argv);
  output::matcache::install();
  QTemporaryDir config;
  QCoreApplication::setOrganizationName("STA-Test");
  QCoreApplication::setApplicationName("page-job-checks");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, config.path());
  // The stages build their option panels, which read the color scheme.
  ColorSchemeManager::instance().setColorScheme(DarkColorScheme());
  const QStringList args = QCoreApplication::arguments();
  const QString mode = args.size() == 2 ? args[1] : QString();
  try {
    if (mode == "--page-job-scheduler") {
      return schedulerChecks();
    }
    if (mode == "--batch-end-alarm") {
      return batchEndAlarmChecks();
    }
    if (mode == "--project-session") {
      return projectSessionChecks();
    }
    if (mode == "--comic-processing") {
      return comicProcessingChecks();
    }
    std::cerr << "Usage: page_job_checks --page-job-scheduler | --batch-end-alarm | --project-session"
                 " | --comic-processing"
              << std::endl;
    return 2;
  } catch (const std::exception& e) {
    std::cerr << "FAILED: " << e.what() << std::endl;
    return 1;
  }
}
