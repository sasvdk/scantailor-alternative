// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_APP_OUTOFMEMORYDIALOG_H_
#define SCANTAILOR_APP_OUTOFMEMORYDIALOG_H_

#include <QDialog>
#include <QDateTime>
#include <QString>
#include <memory>

#include "ComicBook.h"
#include "OutputFileNameGenerator.h"
#include "ProjectPages.h"
#include "SelectedPage.h"
#include "StageSequence.h"
#include "ui_OutOfMemoryDialog.h"

class OutOfMemoryDialog : public QDialog {
  Q_OBJECT
 public:
  explicit OutOfMemoryDialog(QWidget* parent = nullptr);

  void setParams(const QString& projectFile,
                 // may be empty
                 std::shared_ptr<StageSequence> stages,
                 std::shared_ptr<ProjectPages> pages,
                 const SelectedPage& selectedPage,
                 const OutputFileNameGenerator& outFileNameGen);

  // Project data kept in the file besides the pages and filters.
  void setProjectExtras(const QDateTime& created, const comic::Settings& comicBook);

 private slots:

  void saveProject();

  void saveProjectAs();

 private:
  bool saveProjectWithFeedback(const QString& projectFile);

  void showSaveSuccessScreen();

  Ui::OutOfMemoryDialog ui;
  QString m_projectFile;
  std::shared_ptr<StageSequence> m_stages;
  std::shared_ptr<ProjectPages> m_pages;
  SelectedPage m_selectedPage;
  OutputFileNameGenerator m_outFileNameGen;
  QDateTime m_created;
  comic::Settings m_comicBook;
};


#endif  // ifndef SCANTAILOR_APP_OUTOFMEMORYDIALOG_H_
