// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "WorkerThreadPool.h"

#include <QCoreApplication>
#include <QThread>
#include <QThreadPool>
#include <algorithm>
#include <utility>

#include "AppLog.h"
#include "ApplicationSettings.h"
#include "BatchMemoryPlan.h"
#include "CpuInfo.h"
#include "ErrorWidget.h"
#include "FilterUiInterface.h"
#include "OutOfMemoryHandler.h"
#include "OutputWriteError.h"
#include "SystemMemory.h"

namespace {
class ProcessingErrorResult : public FilterResult {
 public:
  ProcessingErrorResult(QString message, PageFailure failure)
      : m_message(std::move(message)), m_failure(std::move(failure)) {}
  std::shared_ptr<AbstractFilter> filter() override { return nullptr; }
  PageFailure failure() const override { return m_failure; }
  void updateUI(FilterUiInterface* ui) override {
    ui->setImageWidget(
        new ErrorWidget(QObject::tr("Page processing stopped because of an error.\n"
                                    "You can save the project and retry after correcting the problem.\n\n%1")
                            .arg(m_message),
                        Qt::PlainText),
        FilterUiInterface::TRANSFER_OWNERSHIP);
  }

 private:
  QString m_message;
  PageFailure m_failure;
};
}  // namespace

class WorkerThreadPool::TaskResultEvent : public QEvent {
 public:
  TaskResultEvent(BackgroundTaskPtr task, FilterResultPtr result)
      : QEvent(User), m_task(std::move(task)), m_result(std::move(result)) {}

  const BackgroundTaskPtr& task() const { return m_task; }

  const FilterResultPtr& result() const { return m_result; }

 private:
  BackgroundTaskPtr m_task;
  FilterResultPtr m_result;
};


WorkerThreadPool::WorkerThreadPool(QObject* parent) : QObject(parent), m_pool(new QThreadPool(this)) {
  // Below normal, so Windows, the browser and this program's own window stay responsive on a weak CPU.
  m_pool->setThreadPriority(QThread::LowPriority);
  updateNumberOfThreads();
}

WorkerThreadPool::~WorkerThreadPool() = default;

void WorkerThreadPool::shutdown() {
  m_pool->waitForDone();
}

int WorkerThreadPool::maxThreads() const {
  return m_pool->maxThreadCount();
}

void WorkerThreadPool::submitTask(const BackgroundTaskPtr& task) {
  class Runnable : public QRunnable {
   public:
    Runnable(WorkerThreadPool& owner, BackgroundTaskPtr task) : m_owner(owner), m_task(std::move(task)) {
      setAutoDelete(true);
    }

    void run() override {
      // Every task reports back once: a null result means "dropped". The owner uses that to refresh what a
      // cancelled task may have stored, so a cancel that ends the task early must not stay silent.
      if (m_task->isCancelled()) {
        postResult(nullptr);
        return;
      }

      try {
        postResult((*m_task)());
      } catch (const BackgroundTask::CancelledException&) {
        postResult(nullptr);
      } catch (const std::bad_alloc&) {
        AppLog::write(QStringLiteral("error"), QStringLiteral("page processing ran out of memory"));
        OutOfMemoryHandler::instance().handleOutOfMemorySituation();
      } catch (const OutputWriteError& e) {
        const PageFailure failure{PageFailureReason::WriteFailed, e.files().value(0)};
        postError(QString::fromUtf8(e.what()), failure);
      } catch (const std::exception& e) {
        postError(QString::fromUtf8(e.what()), PageFailure{PageFailureReason::Unexpected, QString()});
      } catch (...) {
        // Anything else that is thrown must not end the program either.
        AppLog::write(QStringLiteral("error"), QStringLiteral("page processing: an unknown exception"));
        postErrorResult(QObject::tr("An unexpected error occurred."),
                        PageFailure{PageFailureReason::Unexpected, QString()});
      }
    }

   private:
    void postError(const QString& message, const PageFailure& failure) {
      AppLog::write(QStringLiteral("error"), QStringLiteral("page processing: ") + message);
      postErrorResult(message, failure);
    }

    void postErrorResult(const QString& message, const PageFailure& failure) {
      QCoreApplication::postEvent(
          &m_owner, new TaskResultEvent(m_task, std::make_shared<ProcessingErrorResult>(message, failure)));
    }

    void postResult(FilterResultPtr result) {
      QCoreApplication::postEvent(&m_owner, new TaskResultEvent(m_task, std::move(result)));
    }

    WorkerThreadPool& m_owner;
    BackgroundTaskPtr m_task;
  };


  updateNumberOfThreads();
  m_pool->start(new Runnable(*this, task));
}  // WorkerThreadPool::submitTask

void WorkerThreadPool::customEvent(QEvent* event) {
  if (auto* evt = dynamic_cast<TaskResultEvent*>(event)) {
    if (evt->result()) {
      emit taskResult(evt->task(), evt->result());
    } else {
      emit taskDropped(evt->task());
    }
  }
}

int WorkerThreadPool::maxThreadsOfThisPc() {
  int maxThreads = CpuInfo::read().logicalThreads;
  // Restricting num of processors for 32-bit due to
  // address space constraints.
  if (sizeof(void*) <= 4) {
    maxThreads = std::min(maxThreads, 2);
  }
  return maxThreads;
}

int WorkerThreadPool::defaultThreadsOfThisPc() {
  // Neither the cores nor the installed memory change while the program runs, and this is asked per page.
  static const int workers = [] {
    const CpuInfo cpu = CpuInfo::read();
    return BatchMemoryPlan::defaultWorkerCount(cpu.physicalCores, cpu.logicalThreads, SystemMemory::read().totalBytes);
  }();
  return std::min(workers, maxThreadsOfThisPc());
}

void WorkerThreadPool::updateNumberOfThreads() {
  const int maxThreads = maxThreadsOfThisPc();
  // A number the user chose is an upper bound; the memory gate still holds heavy pages back.
  int numThreads = ApplicationSettings::getInstance().getBatchProcessingThreads(defaultThreadsOfThisPc());
  numThreads = std::min(numThreads, maxThreads);
  m_pool->setMaxThreadCount(numThreads);
}
