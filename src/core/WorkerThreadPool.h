// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_CORE_WORKERTHREADPOOL_H_
#define SCANTAILOR_CORE_WORKERTHREADPOOL_H_

#include <QObject>
#include <memory>

#include "BackgroundTask.h"
#include "FilterResult.h"

class QThreadPool;

class WorkerThreadPool : public QObject {
  Q_OBJECT
 public:
  explicit WorkerThreadPool(QObject* parent = nullptr);

  ~WorkerThreadPool() override;

  /**
   * \brief Waits for pending jobs to finish and stop the thread.
   *
   * The destructor also performs these tasks, so this method is only
   * useful to prematuraly stop task processing.
   */
  void shutdown();

  // The most tasks that run at once.
  int maxThreads() const;

  // The most workers this PC can have: its logical threads (2 at most in a 32-bit build).
  static int maxThreadsOfThisPc();

  // The workers used when the user has not chosen a number; see BatchMemoryPlan::defaultWorkerCount.
  static int defaultThreadsOfThisPc();

  void submitTask(const BackgroundTaskPtr& task);

 signals:

  void taskResult(const BackgroundTaskPtr& task, const FilterResultPtr& result);

  /**
   * \brief A cancelled task ended without a result.
   *
   * It may still have stored part of its work before it noticed the cancellation.
   */
  void taskDropped(const BackgroundTaskPtr& task);

 private:
  class TaskResultEvent;

  void customEvent(QEvent* event) override;

  void updateNumberOfThreads();

  QThreadPool* m_pool;
};


#endif  // ifndef SCANTAILOR_CORE_WORKERTHREADPOOL_H_
