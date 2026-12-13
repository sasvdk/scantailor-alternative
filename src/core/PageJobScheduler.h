// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_PAGEJOBSCHEDULER_H_
#define SCANTAILOR_CORE_PAGEJOBSCHEDULER_H_

#include <QObject>
#include <array>
#include <cstdint>
#include <memory>
#include <set>

#include "BackgroundTask.h"
#include "BatchMemoryGate.h"
#include "FilterResult.h"
#include "NonCopyable.h"
#include "PageId.h"
#include "PageInfo.h"

class ProcessingTaskQueue;
class WorkerThreadPool;

// Runs the page tasks of the main window on WorkerThreadPool and tells their results apart: the
// page on screen (interactive), batch processing, and four kinds of single background jobs.
class PageJobScheduler : public QObject {
  Q_OBJECT
  DECLARE_NON_COPYABLE(PageJobScheduler)

 public:
  // At most one job of each kind runs at a time, outside the interactive and batch queues.
  enum class SingleJob { RenderAhead, FillExport, ComicPage, PreviewRender };

  explicit PageJobScheduler(QObject* parent = nullptr);
  ~PageJobScheduler() override;

  // The page on screen. Cancels any interactive job, queues this one and submits it.
  void submitInteractive(const PageInfo& page, const BackgroundTaskPtr& task);
  void cancelInteractive();
  bool interactiveIdle() const;

  // Batch processing: beginBatch, addBatchJob for each page, then startBatch.
  // bytesPerPage is the estimated peak memory of one page; with it the batch starts a page only while the
  // process stays within the memory budget. 0 means no estimate, so no memory limit. fixedBytes is what the
  // batch adds once, whatever the number of pages.
  void beginBatch(uint64_t bytesPerPage = 0, uint64_t fixedBytes = 0);
  void addBatchJob(const PageInfo& page, const BackgroundTaskPtr& task);
  // Submits jobs while the pool has room. False: the queue was empty, nothing was submitted.
  bool startBatch();
  // Cancels the batch jobs; the batch stays open until stopBatch().
  void cancelBatchJobs();
  void stopBatch();
  bool batchRunning() const;
  PageInfo batchSelectedPage() const;

  // Single jobs. submitSingle requires that no job of that kind runs.
  void submitSingle(SingleJob kind, const PageId& page, const BackgroundTaskPtr& task);
  void cancelSingle(SingleJob kind);
  bool singleRunning(SingleJob kind) const;
  PageId singlePage(SingleJob kind) const;

  // Pages that leave the project: their interactive and batch jobs are cancelled and removed.
  void cancelPages(const std::set<PageId>& pages);

  // Window closing: cancels the interactive and batch jobs and waits for every running job.
  void shutdown();

 signals:
  // First for every result that arrives, cancelled or not.
  void resultArrived(bool cancelled);
  // An interactive or batch result (not cancelled).
  void pageResult(const BackgroundTaskPtr& task, const FilterResultPtr& result);
  void renderAheadFinished(const PageId& page, const FilterResultPtr& result);
  void fillExportFinished(const PageId& page, const FilterResultPtr& result);
  void comicPageFinished(const PageId& page, const FilterResultPtr& result);
  void previewRenderFinished(const PageId& page, const FilterResultPtr& result);
  // A cancelled task ended; it may have stored part of its work.
  void taskDropped(const BackgroundTaskPtr& task);
  // After a batch top-up: the page to select.
  void batchPageSelected(const PageId& page);
  // Every batch job is done. The receiver ends the batch with stopBatch().
  void batchCompleted();

 private:
  struct Single {
    BackgroundTaskPtr task;
    PageId page;
  };

  void onPoolResult(const BackgroundTaskPtr& task, const FilterResultPtr& result);
  void onPoolDropped(const BackgroundTaskPtr& task);
  bool finishSingle(const BackgroundTaskPtr& task, const FilterResultPtr& result);
  void continueBatch();
  void submitBatchTask(const BackgroundTaskPtr& task);
  // Batch pages submitted and not yet finished. Counted here, not by the pool: the pool still counts a page for
  // a moment after its result was posted, which would make the batch stall with a limit of one.
  int batchPagesInFlight();
  bool mayStartBatchPage();
  void logBatchMemory();
  // The one place where tasks enter the pool; priorities go here later.
  void submitToPool(const BackgroundTaskPtr& task);
  Single& single(SingleJob kind);
  const Single& single(SingleJob kind) const;

  std::unique_ptr<WorkerThreadPool> m_pool;
  std::unique_ptr<ProcessingTaskQueue> m_interactiveQueue;
  std::unique_ptr<ProcessingTaskQueue> m_batchQueue;  // null: no batch
  std::set<BackgroundTaskPtr> m_batchInFlight;
  BatchMemoryGate m_batchGate;
  bool m_batchLogged = false;
  bool m_batchHoldLogged = false;
  std::array<Single, 4> m_singles;
};

#endif  // SCANTAILOR_CORE_PAGEJOBSCHEDULER_H_
