// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "ProjectOpeningContext.h"

#include <QMessageBox>
#include <cassert>

#include "FixDpiDialog.h"
#include "ProjectPages.h"
#include "version.h"

ProjectOpeningContext::ProjectOpeningContext(QWidget* parent, const QString& projectFile, const QDomDocument& doc)
    : m_projectFile(projectFile), m_reader(doc, projectFile), m_parent(parent) {}

ProjectOpeningContext::~ProjectOpeningContext() {
  // Deleting a null pointer is OK.
  delete m_fixDpiDialog;
}

void ProjectOpeningContext::proceed() {
  if (!m_reader.success()) {
    deleteLater();
    if (!m_reader.getVersion().isNull() && !ProjectReader::isVersionReadable(m_reader.getVersion())) {
      QMessageBox::warning(m_parent, tr("Error"),
                           tr("The project file is not compatible with the current application version."));
      return;
    }

    QMessageBox::critical(m_parent, tr("Error"), tr("Unable to interpret the project file."));
    return;
  }

  if (m_reader.savedByNewerBuild() && !confirmNewerProject()) {
    deleteLater();
    return;
  }

  if (m_reader.skippedRecords().any() && !confirmSkippedRecords()) {
    deleteLater();
    return;
  }

  if (m_reader.pages()->validateDpis()) {
    deleteLater();
    emit done(this);
    return;
  }

  showFixDpiDialog();
}

bool ProjectOpeningContext::confirmNewerProject() {
  const QString savedBy = m_reader.savedByVersion();
  const QString current = QStringLiteral(VERSION);
  const QString origin
      = savedBy.isEmpty()
            ? tr("This project was saved by a newer version of ScanTailor Alternative than this one (%1).").arg(current)
            : tr("This project was saved by ScanTailor Alternative %1, which is newer than this version (%2).")
                  .arg(savedBy, current);
  QMessageBox box(QMessageBox::Warning, tr("Project from a newer version"),
                  origin + "\n\n"
                      + tr("Settings that this version does not know will be lost if you save the project here.")
                      + "\n\n" + tr("Open it anyway?"),
                  QMessageBox::Open | QMessageBox::Cancel, m_parent);
  box.setObjectName("newerProjectWarning");
  box.setDefaultButton(QMessageBox::Cancel);
  return box.exec() == QMessageBox::Open;
}

bool ProjectOpeningContext::confirmSkippedRecords() {
  const int skipped = m_reader.skippedRecords().total();
  QMessageBox box(QMessageBox::Warning, tr("Project partly unreadable"),
                  tr("%n record(s) of this project could not be read and are left out.", nullptr, skipped) + "\n\n"
                      + tr("Saving the project to the same file would delete them for good. Use Save project as… to "
                           "keep the original file.")
                      + "\n\n" + tr("Open it anyway?"),
                  QMessageBox::Open | QMessageBox::Cancel, m_parent);
  box.setObjectName("skippedRecordsWarning");
  box.setDefaultButton(QMessageBox::Cancel);
  return box.exec() == QMessageBox::Open;
}

void ProjectOpeningContext::fixedDpiSubmitted() {
  m_reader.pages()->updateMetadataFrom(m_fixDpiDialog->files());
  emit done(this);
}

void ProjectOpeningContext::fixDpiDialogDestroyed() {
  deleteLater();
}

void ProjectOpeningContext::showFixDpiDialog() {
  assert(!m_fixDpiDialog);
  m_fixDpiDialog = new FixDpiDialog(m_reader.pages()->toImageFileInfo(), m_parent);
  m_fixDpiDialog->setAttribute(Qt::WA_DeleteOnClose);
  m_fixDpiDialog->setAttribute(Qt::WA_QuitOnClose, false);
  if (m_parent) {
    m_fixDpiDialog->setWindowModality(Qt::WindowModal);
  }
  connect(m_fixDpiDialog, SIGNAL(accepted()), this, SLOT(fixedDpiSubmitted()));
  connect(m_fixDpiDialog, SIGNAL(destroyed(QObject*)), this, SLOT(fixDpiDialogDestroyed()));
  m_fixDpiDialog->show();
}
