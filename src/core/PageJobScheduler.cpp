// SPDX-License-Identifier: GPL-3.0-or-later
#include "PageJobScheduler.h"

#include <cassert>
#include <iterator>

#include "AppLog.h"
#include "ProcessingTaskQueue.h"
#include "SystemMemory.h"
#include "WorkerThreadPool.h"

namespace {
constexpr uint64_t kMiB = uint64_t(1) << 20;
}  // namespace

PageJobScheduler::PageJobScheduler(QObject* parent)
    : QObject(parent),
      m_pool(std::make_unique<WorkerThreadPool>()),
      m_interactiveQueue(std::make_unique<ProcessingTaskQueue>()) {
  // Default connections: the pool emits on the GUI thread, so every receiver runs directly. A queued
  // connection would let continueBatch run before the window has handled the result.
  connect(m_pool.get(), &WorkerThreadPool::taskResult, this, &PageJobScheduler::onPoolResult);
  connect(m_pool.get(), &WorkerThreadPool::taskDropped, this, &PageJobScheduler::onPoolDropped);
}

PageJobScheduler::~PageJobScheduler() = default;

void PageJobScheduler::submitInteractive(const PageInfo& page, const BackgroundTaskPtr& task) {
  m_interactiveQueue->cancelAndClear();
  m_interactiveQueue->addProcessingTask(page, task);
  submitToPool(m_interactiveQueue->takeForProcessing());
}

void PageJobScheduler::cancelInteractive() {
  m_interactiveQueue->cancelAndClear();
}

bool PageJobScheduler::interactiveIdle() const {
  return m_interactiveQueue->allProcessed();
}

void PageJobScheduler::beginBatch(uint64_t bytesPerPage, uint64_t fixedBytes) {
  assert(!m_batchQueue);
  m_batchQueue = std::make_unique<ProcessingTaskQueue>();
  m_batchInFlight.clear();
  m_batchGate = BatchMemoryGate(SystemMemory::read(), bytesPerPage, fixedBytes);
  m_batchLogged = false;
  m_batchHoldLogged = false;
}

void PageJobScheduler::addBatchJob(const PageInfo& page, const BackgroundTaskPtr& task) {
  assert(m_batchQueue);
  m_batchQueue->addProcessingTask(page, task);
}

bool PageJobScheduler::startBatch() {
  assert(m_batchQueue);
  BackgroundTaskPtr task(m_batchQueue->takeForProcessing());
  if (!task) {
    return false;
  }
  logBatchMemory();
  // The first page always starts, so the batch progresses even on a PC with little memory.
  do {
    submitBatchTask(task);
  } while (mayStartBatchPage() && (task = m_batchQueue->takeForProcessing()));
  return true;
}

void PageJobScheduler::logBatchMemory() {
  if (m_batchLogged) {
    return;
  }
  m_batchLogged = true;
  const SystemMemory memory = SystemMemory::read();
  AppLog::write(QStringLiteral("batch"),
                QStringLiteral("batch memory: budget %1 MB, page estimate %2 MB, fixed %3 MB, workers up to %4")
                    .arg(m_batchGate.budget(memory) / kMiB)
                    .arg(m_batchGate.pageEstimate() / kMiB)
                    .arg(m_batchGate.fixedEstimate() / kMiB)
                    .arg(m_pool->maxThreads()));
}

void PageJobScheduler::submitBatchTask(const BackgroundTaskPtr& task) {
  m_batchInFlight.insert(task);
  submitToPool(task);
}

int PageJobScheduler::batchPagesInFlight() {
  // A cancelled page may never report back, so it no longer counts.
  for (auto it = m_batchInFlight.begin(); it != m_batchInFlight.end();) {
    it = (*it)->isCancelled() ? m_batchInFlight.erase(it) : std::next(it);
  }
  return int(m_batchInFlight.size());
}

bool PageJobScheduler::mayStartBatchPage() {
  // The pool is not asked: it still counts a finished page for a moment.
  const int running = batchPagesInFlight();
  if (running >= m_pool->maxThreads()) {
    return false;
  }
  if (m_batchGate.mayStart(running, SystemMemory::read())) {
    return true;
  }
  if (!m_batchHoldLogged) {
    m_batchHoldLogged = true;
    AppLog::write(
        QStringLiteral("batch"),
        QStringLiteral("batch memory: holding pages back, %1 running, to stay within the budget").arg(running));
  }
  return false;
}

void PageJobScheduler::cancelBatchJobs() {
  // The batch stays open with an empty queue, as the main window has always left it here.
  if (m_batchQueue) {
    m_batchQueue->cancelAndClear();
    m_batchInFlight.clear();
  }
}

void PageJobScheduler::stopBatch() {
  if (!m_batchQueue) {
    return;
  }
  m_batchQueue->cancelAndClear();
  m_batchInFlight.clear();
  m_batchQueue.reset();
}

bool PageJobScheduler::batchRunning() const {
  return m_batchQueue != nullptr;
}

PageInfo PageJobScheduler::batchSelectedPage() const {
  return m_batchQueue ? m_batchQueue->selectedPage() : PageInfo();
}

void PageJobScheduler::submitSingle(SingleJob kind, const PageId& page, const BackgroundTaskPtr& task) {
  Single& slot = single(kind);
  assert(!slot.task);
  slot.task = task;
  slot.page = page;
  submitToPool(task);
}

void PageJobScheduler::cancelSingle(SingleJob kind) {
  Single& slot = single(kind);
  if (slot.task) {
    slot.task->cancel();
  }
  slot = Single();
}

bool PageJobScheduler::singleRunning(SingleJob kind) const {
  return single(kind).task != nullptr;
}

PageId PageJobScheduler::singlePage(SingleJob kind) const {
  return single(kind).page;
}

void PageJobScheduler::cancelPages(const std::set<PageId>& pages) {
  m_interactiveQueue->cancelAndRemove(pages);
  if (m_batchQueue) {
    m_batchQueue->cancelAndRemove(pages);
  }
}

void PageJobScheduler::shutdown() {
  m_interactiveQueue->cancelAndClear();
  if (m_batchQueue) {
    m_batchQueue->cancelAndClear();
  }
  m_pool->shutdown();
}

void PageJobScheduler::onPoolResult(const BackgroundTaskPtr& task, const FilterResultPtr& result) {
  emit resultArrived(task->isCancelled());
  // Cancelled or not, it is finished.
  m_interactiveQueue->processingFinished(task);
  if (m_batchQueue) {
    m_batchQueue->processingFinished(task);
    m_batchInFlight.erase(task);
  }
  // Read again: a receiver of resultArrived may have started a new page load, which cancels it. A null result
  // is dropped too: the receivers of pageResult and of the single jobs dereference the result.
  if (task->isCancelled() || !result) {
    emit taskDropped(task);
    return;
  }
  if (finishSingle(task, result)) {
    return;
  }
  emit pageResult(task, result);
  continueBatch();
}

// A task that ends without a result. A cancelled one was already removed by whoever cancelled it. One that
// was not cancelled must not keep its queue entry or single slot, or the scheduler would never go idle
// and a batch would wait for a result that does not come.
void PageJobScheduler::onPoolDropped(const BackgroundTaskPtr& task) {
  const bool cancelled = task->isCancelled();
  m_interactiveQueue->processingFinished(task);
  if (m_batchQueue) {
    m_batchQueue->processingFinished(task);
    m_batchInFlight.erase(task);
  }
  if (!cancelled) {
    for (Single& slot : m_singles) {
      if (slot.task == task) {
        slot = Single();
      }
    }
  }
  emit taskDropped(task);
  if (!cancelled) {
    continueBatch();
  }
}

bool PageJobScheduler::finishSingle(const BackgroundTaskPtr& task, const FilterResultPtr& result) {
  // The order is the one the main window always used.
  static const SingleJob order[]
      = {SingleJob::FillExport, SingleJob::ComicPage, SingleJob::PreviewRender, SingleJob::RenderAhead};
  for (const SingleJob kind : order) {
    Single& slot = single(kind);
    if (!slot.task || slot.task != task) {
      continue;
    }
    // Clear the slot first: the receiver may submit the next job of the same kind.
    const PageId page = slot.page;
    slot = Single();
    switch (kind) {
      case SingleJob::FillExport:
        emit fillExportFinished(page, result);
        break;
      case SingleJob::ComicPage:
        emit comicPageFinished(page, result);
        break;
      case SingleJob::PreviewRender:
        emit previewRenderFinished(page, result);
        break;
      case SingleJob::RenderAhead:
        emit renderAheadFinished(page, result);
        break;
    }
    return true;
  }
  return false;
}

void PageJobScheduler::continueBatch() {
  // A receiver of pageResult may have stopped the batch (an error result does).
  if (!m_batchQueue) {
    return;
  }
  if (m_batchQueue->allProcessed()) {
    emit batchCompleted();
    return;
  }
  // With nothing in flight a page starts whatever the memory, or no result would come to start the next one.
  while (batchPagesInFlight() == 0 || mayStartBatchPage()) {
    const BackgroundTaskPtr task(m_batchQueue->takeForProcessing());
    if (!task) {
      break;
    }
    submitBatchTask(task);
  }
  const PageInfo page(m_batchQueue->selectedPage());
  if (!page.isNull()) {
    emit batchPageSelected(page.id());
  }
}

void PageJobScheduler::submitToPool(const BackgroundTaskPtr& task) {
  m_pool->submitTask(task);
}

PageJobScheduler::Single& PageJobScheduler::single(SingleJob kind) {
  return m_singles[static_cast<size_t>(kind)];
}

const PageJobScheduler::Single& PageJobScheduler::single(SingleJob kind) const {
  return m_singles[static_cast<size_t>(kind)];
}
