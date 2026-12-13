// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_CORE_BACKGROUNDTASK_H_
#define SCANTAILOR_CORE_BACKGROUNDTASK_H_

#include <QAtomicInt>
#include <exception>
#include <memory>

#include "AbstractCommand.h"
#include "FilterResult.h"
#include "PageId.h"
#include "TaskStatus.h"

class BackgroundTask : public AbstractCommand<FilterResultPtr>, public TaskStatus {
 public:
  enum Type { INTERACTIVE, BATCH };

  class CancelledException : public std::exception {
   public:
    const char* what() const noexcept override;
  };


  explicit BackgroundTask(Type type) : m_type(type) {}

  Type type() const { return m_type; }

  void cancel() override {
    m_cancelFlag.storeRelaxed(1);
  }

  bool isCancelled() const override {
    return m_cancelFlag.loadRelaxed() != 0;
  }

  /**
   * \brief If cancelled, throws CancelledException.
   */
  void throwIfCancelled() const override;

  /**
   * \brief The page this task processes and the last stage it runs (0-5).
   * \note Set where the task is made, before it is submitted. Project info uses it to say where a page failed.
   */
  void setPageContext(const PageId& page, int lastStage) {
    m_page = page;
    m_lastStage = lastStage;
  }
  const PageId& processedPage() const { return m_page; }
  int lastStage() const { return m_lastStage; }

 private:
  QAtomicInt m_cancelFlag;
  PageId m_page;
  int m_lastStage = 0;
  const Type m_type;
};


using BackgroundTaskPtr = std::shared_ptr<BackgroundTask>;

#endif  // ifndef SCANTAILOR_CORE_BACKGROUNDTASK_H_
