#include "ProjectWriter.h"
#include <opencv2/core/utility.hpp>
#include "SelectedPage.h"
// SPDX-License-Identifier: GPL-3.0-or-later
// Read-only project diagnostic: outputs are redirected to the caller's scratch folder.
#include "Application.h"
#include "ProjectReader.h"
#include "ProjectPages.h"
#include "PageSelectionProvider.h"
#include "PageSelectionAccessor.h"
#include "StageSequence.h"
#include "LoadFileTask.h"
#include "ThumbnailPixmapCache.h"
#include "OutputFileNameGenerator.h"
#include "ColorSchemeManager.h"
#include "DarkColorScheme.h"
#include "WorkerThreadPool.h"
#include "FilterUiInterface.h"
#include <QLabel>
#include <QElapsedTimer>
#include "filters/fix_orientation/Task.h"
#include "filters/page_split/Task.h"
#include "filters/deskew/Task.h"
#include "filters/select_content/Task.h"
#include "filters/page_layout/Task.h"
#include "filters/output/Task.h"
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QRunnable>
#include <QThread>
#include <atomic>
#include <iostream>
#include <mutex>
#ifdef Q_OS_WIN
#include <windows.h>
#include <crtdbg.h>
#endif
#include <algorithm>
#include <cstdint>

#include "BatchMemoryGate.h"
#include "ImageAllocationLimit.h"
#include "PageInfo.h"
#include "SystemMemory.h"
#include "filters/output/BatchMemoryEstimate.h"
#include "filters/output/restoration/MatBufferCache.h"
class ProbePages : public PageSelectionProvider {
 public:
  PageSequence pages;
  PageSequence allPages() const override { return pages; }
  std::set<PageId> selectedPages() const override { return {}; }
  std::vector<PageRange> selectedRanges() const override { return {}; }
};
// The probe starts pages the way the main window does: only while the memory gate allows it, so measurements
// match the real program. STA_PROBE_NO_MEMORY_LIMIT=1 turns the gate off for baseline runs.
class ProbeDispatcher {
 public:
  ProbeDispatcher(const PageSequence& pages, StageSequence& stages, int workers, int first, int last)
      : m_workers(std::max(1, workers)), m_gateEnabled(!qEnvironmentVariableIsSet("STA_PROBE_NO_MEMORY_LIMIT")) {
    const output::BatchMemoryEstimate estimate = output::estimateBatchMemory(
        pages, *stages.outputFilter()->settings(), size_t(std::max(0, first)), size_t(std::max(0, last)));
    const SystemMemory memory = SystemMemory::read();
    m_gate = BatchMemoryGate(memory, estimate.pageBytes, estimate.fixedBytes);
    constexpr uint64_t kMiB = uint64_t(1) << 20;
    std::cout << "batch-memory: budget_mb=" << m_gate.budget(memory) / kMiB
              << " page_estimate_mb=" << estimate.pageBytes / kMiB << " fixed_mb=" << estimate.fixedBytes / kMiB
              << " total_mb=" << memory.totalBytes / kMiB << " available_mb=" << memory.availableBytes / kMiB
              << " process_mb=" << memory.processBytes / kMiB << " workers=" << m_workers << std::endl;
  }

  int workers() const { return m_workers; }

  // Blocks, keeping the window alive, until one more page may start; then counts it as in flight.
  void waitAndBegin() {
    bool heldBack = false;
    while (!mayStart(heldBack)) {
      QApplication::processEvents();
      QThread::msleep(10);
    }
    if (heldBack) {
      ++m_heldBack;
    }
    const int now = ++m_inFlight;
    int seen = m_maxInFlight.load();
    while (now > seen && !m_maxInFlight.compare_exchange_weak(seen, now)) {
    }
  }

  // Called by a page job when it ends, however it ends.
  void end() { --m_inFlight; }

  void printSummary() const {
    std::cout << "batch-memory: max_in_flight=" << m_maxInFlight.load() << " held_back=" << m_heldBack << std::endl;
  }

 private:
  bool mayStart(bool& heldBack) const {
    const int running = m_inFlight.load();
    if (running >= m_workers) {
      return false;
    }
    if (m_gateEnabled && !m_gate.mayStart(running, SystemMemory::read())) {
      heldBack = true;
      return false;
    }
    return true;
  }

  int m_workers;
  bool m_gateEnabled;
  BatchMemoryGate m_gate;
  std::atomic<int> m_inFlight{0};
  std::atomic<int> m_maxInFlight{0};
  int m_heldBack = 0;
};
// Ends the page in the dispatcher's count when the page job returns or throws.
class ProbePageEnd {
 public:
  explicit ProbePageEnd(ProbeDispatcher& dispatcher) : m_dispatcher(dispatcher) {}
  ~ProbePageEnd() { m_dispatcher.end(); }

 private:
  ProbeDispatcher& m_dispatcher;
};
int main(int argc, char** argv) {
#ifdef Q_OS_WIN
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
  std::set_terminate([] {
    try {
      if (auto e = std::current_exception())
        std::rethrow_exception(e);
    } catch (const std::exception& e) {
      std::cerr << "TERMINATE: " << e.what() << std::endl;
    }
    std::_Exit(91);
  });
  Application app(argc, argv);
  output::matcache::install();
  // As the application does at startup, so the probe reads the same scans.
  core::raiseImageAllocationLimit();
  QTemporaryDir config;
  // Measurement switch: OpenCV threads per process (cv::setNumThreads); unset = OpenCV default.
  if (qEnvironmentVariableIsSet("STA_CV_THREADS"))
    cv::setNumThreads(qEnvironmentVariableIntValue("STA_CV_THREADS"));
  QCoreApplication::setOrganizationName("STA-Test");
  QCoreApplication::setApplicationName("project-output-probe");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, config.path());
  ColorSchemeManager::instance().setColorScheme(DarkColorScheme());
  if (argc == 2 && QString::fromLocal8Bit(argv[1]) == "--worker-error-check") {
    class ThrowTask : public BackgroundTask {
     public:
      explicit ThrowTask(bool logic) : BackgroundTask(BATCH), m_logic(logic) {}
      FilterResultPtr operator()() override {
        if (m_logic)
          throw std::invalid_argument("test geometry error");
        throw std::runtime_error("test processing error");
      }

     private:
      bool m_logic;
    };
    class Ui : public FilterUiInterface {
     public:
      std::unique_ptr<QWidget> image;
      void setOptionsWidget(FilterOptionsWidget*, Ownership) override {}
      void setImageWidget(QWidget* w, Ownership, DebugImages*, bool) override { image.reset(w); }
      void invalidateThumbnail(const PageId&) override {}
      void invalidateAllThumbnails() override {}
      std::shared_ptr<AbstractCommand<void>> relinkingDialogRequester() override { return {}; }
    };
    for (bool logic : {false, true}) {
      WorkerThreadPool workers;
      FilterResultPtr delivered;
      QObject::connect(&workers, &WorkerThreadPool::taskResult, &app,
                       [&](const BackgroundTaskPtr&, const FilterResultPtr& result) { delivered = result; });
      workers.submitTask(std::make_shared<ThrowTask>(logic));
      QElapsedTimer timer;
      timer.start();
      while (!delivered && timer.elapsed() < 3000) {
        QApplication::processEvents();
        QThread::msleep(2);
      }
      workers.shutdown();
      if (!delivered || delivered->filter() || !delivered->failed())
        return 10;
      Ui ui;
      delivered->updateUI(&ui);
      bool found = false;
      for (auto* label : ui.image->findChildren<QLabel*>())
        if (label->text().contains(logic ? "test geometry error" : "test processing error"))
          found = true;
      if (!found)
        return 11;
    }
    std::cout << "Worker runtime/geometry exceptions delivered as readable error panels; process remains alive"
              << std::endl;
    return 0;
  }
  if (argc < 3)
    return 2;
  QFile input(QString::fromLocal8Bit(argv[1]));
  if (!input.open(QIODevice::ReadOnly))
    return 3;
  QDomDocument doc;
  if (!doc.setContent(&input))
    return 4;
  const QString scratch = QFileInfo(QString::fromLocal8Bit(argv[2])).absoluteFilePath();
  if (QFileInfo(input.fileName()).absolutePath() == scratch)
    return 5;
  QDir().mkpath(scratch);
  doc.documentElement().setAttribute("outputDirectory", scratch);
  ProjectReader reader(doc, input.fileName());
  if (!reader.success())
    return 6;
  auto provider = std::make_shared<ProbePages>();
  provider->pages = reader.pages()->toPageSequence(PAGE_VIEW);
  StageSequence stages(reader.pages(), PageSelectionAccessor(provider));
  reader.readFilterSettings(stages.filters());
  auto thumbs = std::make_shared<ThumbnailPixmapCache>(scratch + "/thumbs", QSize(200, 200), 50, 50);
  OutputFileNameGenerator names(reader.namingDisambiguator(), scratch, Qt::LeftToRight);
  const int workers = argc > 3 ? atoi(argv[3]) : 1, first = argc > 4 ? atoi(argv[4]) : 0,
            last = argc > 5 ? atoi(argv[5]) : int(provider->pages.numPages());
  const bool contentOnly = qEnvironmentVariableIsSet("STA_PROBE_CONTENT_ONLY");
  QThreadPool pool;
  ProbeDispatcher dispatcher(provider->pages, stages, workers, first, last);
  pool.setMaxThreadCount(dispatcher.workers());
  std::atomic<int> done{0}, failed{0};
  std::mutex log;
  for (int n = first; n < last && n < int(provider->pages.numPages()); ++n) {
    auto page = provider->pages.pageAt(size_t(n));
    auto output = contentOnly ? nullptr : stages.outputFilter()->createTask(page.id(), thumbs, names, true, false);
    auto layout = contentOnly ? nullptr : stages.pageLayoutFilter()->createTask(page.id(), output, true, false);
    auto content = stages.selectContentFilter()->createTask(page.id(), layout, true, false);
    auto deskew = stages.deskewFilter()->createTask(page.id(), content, true, false);
    auto split = stages.pageSplitFilter()->createTask(page, deskew, true, false);
    auto orientation = stages.fixOrientationFilter()->createTask(page.id(), split, true);
    auto task = std::make_shared<LoadFileTask>(BackgroundTask::BATCH, page, thumbs, reader.pages(), orientation);
    dispatcher.waitAndBegin();
    pool.start(QRunnable::create([&, task, page, n] {
      const ProbePageEnd pageEnd(dispatcher);
      {
        std::lock_guard<std::mutex> lock(log);
        std::cout << "START " << n << " " << QFileInfo(page.imageId().filePath()).fileName().toStdString() << std::endl;
      }
      try {
        auto result = (*task)();
        if (contentOnly) {
          if (!reachedStage(result, stages.selectContentFilter())) {
            throw std::runtime_error("No successful Select Content result");
          }
        } else if (!reachedStage(result, stages.outputFilter()) || !QFileInfo::exists(names.filePathFor(page.id())))
          throw std::runtime_error("No successful Output result");
        int complete = ++done;
        std::lock_guard<std::mutex> lock(log);
        std::cout << "DONE " << n << " total=" << complete << std::endl;
      } catch (const std::exception& e) {
        ++failed;
        std::lock_guard<std::mutex> lock(log);
        std::cerr << "ERROR " << n << " " << e.what() << std::endl;
      }
    }));
  }
  while (!pool.waitForDone(20))
    QApplication::processEvents();
  QApplication::processEvents();
  std::cout << "FINISHED success=" << done << " failed=" << failed << std::endl;
  dispatcher.printSummary();
  std::cout << output::matcache::summary() << std::endl;
  if (!failed && qEnvironmentVariableIsSet("STA_PROBE_SAVE_STATE")) {
    ProjectWriter writer(reader.pages(), SelectedPage(), names);
    if (!writer.write(scratch + "/benchmark-state.ScanTailor", stages.filters()))
      return 7;
  }
  return failed ? 1 : 0;
}
