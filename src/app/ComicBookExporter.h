// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_COMICBOOKEXPORTER_H_
#define SCANTAILOR_APP_COMICBOOKEXPORTER_H_

#include <QObject>
#include <QPointer>
#include <QStringList>
#include <functional>
#include <vector>

#include "ComicBookDialog.h"
#include "FilterResult.h"
#include "NonCopyable.h"
#include "PageId.h"
#include "PageInfo.h"

class PageJobScheduler;
class ProjectSession;
class QWidget;

// Tools > Create comic book file: the dialog, and processing the pages whose output is not up to
// date, one at a time in the background while the dialog stays open (1.0.59).
class ComicBookExporter : public QObject {
  Q_OBJECT
  DECLARE_NON_COPYABLE(ComicBookExporter)

 public:
  // What the exporter needs from the window.
  struct Hooks {
    std::function<void(const PageId&)> invalidateThumbnail;
    std::function<void()> projectInfoChanged;       // MainWindow::noteProjectInfoChanged
    std::function<void(const PageId&)> removePage;  // MainWindow::removeFromProject({page})
  };

  ComicBookExporter(ProjectSession& session, PageJobScheduler& scheduler, QWidget* dialogParent, Hooks hooks);
  ~ComicBookExporter() override;

  void showDialog();
  ComicBookDialog* dialog() const;
  // The dialog's "not up to date" count, if it is open.
  void scheduleRefresh();
  // The open project was replaced: the dialog closes, processing stops.
  void projectReplaced();

  void startProcessing();
  void stopProcessing();
  int pagesDone() const;

  // Pages whose output is not up to date; -1 when unknown (no project, batch running).
  int countPagesNotCurrent() const;
  // Every page in project order, as the Output stage names its file.
  QStringList finishedPageFiles() const;

 signals:
  void processingProgress(int done, int total);
  void processingFinished(bool stopped);

 private:
  void pageProcessed(const PageId& page, const FilterResultPtr& result);
  void nextPage();
  void finish(bool stopped);
  std::vector<PageInfo> pagesNotCurrent() const;
  int projectDpi() const;
  QString pageToCover(const QByteArray& data, QString* error);
  ComicBookDialog::Context dialogContext();

  ProjectSession& m_session;
  PageJobScheduler& m_scheduler;
  QWidget* m_dialogParent;
  Hooks m_hooks;
  QPointer<ComicBookDialog> m_dialog;
  std::vector<PageInfo> m_queue;
  int m_done = 0;
  int m_total = 0;
  bool m_stop = false;
};

#endif  // SCANTAILOR_APP_COMICBOOKEXPORTER_H_
