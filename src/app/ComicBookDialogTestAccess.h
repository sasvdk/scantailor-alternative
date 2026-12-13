// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_COMICBOOKDIALOGTESTACCESS_H_
#define SCANTAILOR_APP_COMICBOOKDIALOGTESTACCESS_H_

// Included only by check programs. The one definition of ComicBookDialog::TestAccess.
//
// Widgets that have an object name are not here: use scenario::child<T>(*dialog, "name"):
//   m_filePattern comicFilePattern (QLineEdit)      m_folder comicFolder (comic_ui::PathEdit)
//   m_spaces comicSpaces (QComboBox)                m_preview comicNamePreview (QLabel)
//   m_filePreview comicFilePreview (QLabel)         m_fileWarnings comicFileWarnings (QLabel)
//   m_projectDpi comicProjectDpi (QCheckBox)        m_innerCodes comicInnerCodes (QToolButton)
//   m_fileCodes comicFileCodes (QToolButton)        m_warning comicWarning (QFrame)
//   m_assigned comicAssigned (QFrame)               m_defaults comicDefaults (QToolButton)
// m_coverPreview (comicCoverPreview) exists only while a cover preview is shown, so it has an accessor here:
// the checks test it for null.

#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QToolButton>
#include <functional>

#include "ComicBookDialog.h"

class ComicBookDialog::TestAccess {
 public:
  // Widgets without an object name.
  static QStackedWidget* stack(ComicBookDialog& dialog) { return dialog.m_stack; }
  static QLabel* warningText(ComicBookDialog& dialog) { return dialog.m_warningText; }
  static QScrollArea* scroll(ComicBookDialog& dialog) { return dialog.m_scroll; }
  static QWidget* content(ComicBookDialog& dialog) { return dialog.m_content; }
  static QPushButton* more(ComicBookDialog& dialog) { return dialog.m_more; }
  static QCheckBox* keepJpg(ComicBookDialog& dialog) { return dialog.m_keepJpg; }
  static QCheckBox* comicInfo(ComicBookDialog& dialog) { return dialog.m_comicInfo; }
  static QToolButton* cbz(ComicBookDialog& dialog) { return dialog.m_cbz; }
  static QPushButton* create(ComicBookDialog& dialog) { return dialog.m_create; }
  static QPushButton* jpgOnly(ComicBookDialog& dialog) { return dialog.m_jpgOnly; }
  static QLabel* doneTitle(ComicBookDialog& dialog) { return dialog.m_doneTitle; }
  static QLabel* doneDetails(ComicBookDialog& dialog) { return dialog.m_doneDetails; }
  static QLabel* coverPreview(ComicBookDialog& dialog) { return dialog.m_coverPreview; }

  // State and hooks. The two file hooks are replaced by checks, so they are returned as references.
  static const QString& donePath(const ComicBookDialog& dialog) { return dialog.m_donePathValue; }
  static std::function<void(const QString&)>& openFileHook(ComicBookDialog& dialog) { return dialog.m_openFile; }
  static std::function<void(const QString&)>& editFileHook(ComicBookDialog& dialog) { return dialog.m_editFile; }
  static ComicBookDialog::Context& context(ComicBookDialog& dialog) { return dialog.m_ctx; }
  static ComicBookExport* exporter(ComicBookDialog& dialog) { return dialog.m_export; }
  static int notCurrentCount(const ComicBookDialog& dialog) { return dialog.m_notCurrent; }
  static void setNotCurrentCount(ComicBookDialog& dialog, int count) { dialog.m_notCurrent = count; }
  static const QStringList& pageFiles(const ComicBookDialog& dialog) { return dialog.m_pageFiles; }

  // Actions.
  static void refreshPagesState(ComicBookDialog& dialog) { dialog.refreshPagesState(); }
  static void startExport(ComicBookDialog& dialog, bool makeArchive) { dialog.startExport(makeArchive); }
  static void editCover(ComicBookDialog& dialog, int slot) { dialog.editCover(slot); }
};

#endif  // SCANTAILOR_APP_COMICBOOKDIALOGTESTACCESS_H_
