// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "RelinkingDialog.h"

#include <core/IconProvider.h>

#include <QDir>
#include <QFileDialog>
#include <QLabel>
#include <QPushButton>
#include <cassert>

#include "FileChooserIcons.h"
#include "RelinkingSortingModel.h"

RelinkingDialog::RelinkingDialog(const QString& projectFilePath, QWidget* parent)
    : QDialog(parent), m_sortingModel(new RelinkingSortingModel), m_projectFileDir(QFileInfo(projectFilePath).path()) {
  ui.setupUi(this);
  ui.undoButton->setIcon(IconProvider::getInstance().getIcon("undo"));
  m_sortingModel->setSourceModel(&m_model);
  ui.listView->setModel(m_sortingModel);
  ui.listView->setTextElideMode(Qt::ElideMiddle);
  ui.errorLabel->setVisible(false);
  ui.undoButton->setVisible(false);

  connect(ui.listView->selectionModel(), SIGNAL(selectionChanged(const QItemSelection&, const QItemSelection&)),
          SLOT(selectionChanged(const QItemSelection&, const QItemSelection&)));

  connect(ui.pathVisualization, SIGNAL(clicked(const QString&, const QString&, int)),
          SLOT(pathButtonClicked(const QString&, const QString&, int)));

  connect(ui.undoButton, SIGNAL(clicked()), SLOT(undoButtonClicked()));

  // What to do, in words (1.0.83): an instruction line with the count of missing files, and buttons
  // that relink the selected row's folder or the file itself.
  m_summary = new QLabel(this);
  m_summary->setWordWrap(true);
  m_summary->setObjectName(QStringLiteral("relinkSummary"));
  ui.verticalLayout->insertWidget(0, m_summary);
  m_relinkFolder = ui.buttonBox->addButton(tr("Relink folder…"), QDialogButtonBox::ActionRole);
  m_relinkFile = ui.buttonBox->addButton(tr("Relink file…"), QDialogButtonBox::ActionRole);
  m_relinkFolder->setObjectName(QStringLiteral("relinkFolderButton"));
  m_relinkFile->setObjectName(QStringLiteral("relinkFileButton"));
  m_relinkFolder->setToolTip(
      tr("Choose the folder that now holds the selected file. Every file from the same folder moves along."));
  m_relinkFile->setToolTip(tr("Choose the new place of the selected file only."));
  connect(m_relinkFolder, &QPushButton::clicked, this, [this] { relinkSelected(true); });
  connect(m_relinkFile, &QPushButton::clicked, this, [this] { relinkSelected(false); });
  connect(&m_model, &QAbstractItemModel::dataChanged, this, [this] { updateSummary(); });
  connect(&m_model, &QAbstractItemModel::rowsInserted, this, [this] { updateSummary(); });
  connect(&m_model, &QAbstractItemModel::modelReset, this, [this] { updateSummary(); });
  updateSummary();

  disconnect(ui.buttonBox, SIGNAL(accepted()));
  connect(ui.buttonBox, SIGNAL(accepted()), SLOT(commitChanges()));
}

void RelinkingDialog::selectionChanged(const QItemSelection& selected, const QItemSelection& deselected) {
  updateButtons();
  if (selected.isEmpty()) {
    ui.pathVisualization->clear();
    ui.pathVisualization->setVisible(false);
  } else {
    ui.undoButton->setVisible(false);

    const QModelIndex index(selected.front().topLeft());
    const QString path(index.data(m_model.UncommittedPathRole).toString());
    const int type = index.data(m_model.TypeRole).toInt();
    ui.pathVisualization->setPath(RelinkablePath(path, (RelinkablePath::Type) type), /*clickable=*/true);
    ui.pathVisualization->setVisible(true);

    if (ui.errorLabel->isVisible()) {
      m_model.rollbackChanges();
    } else {
      m_model.commitChanges();
    }
  }

  ui.errorLabel->setVisible(false);
}

void RelinkingDialog::pathButtonClicked(const QString& prefixPath, const QString& suffixPath, const int type) {
  assert(!prefixPath.endsWith(QChar('/')) && !prefixPath.endsWith(QChar('\\')));
  assert(!suffixPath.startsWith(QChar('/')) && !suffixPath.startsWith(QChar('\\')));

  QString replacementPath;

  if (type == RelinkablePath::File) {
    const QDir dir(QFileInfo(prefixPath).dir());
    replacementPath = chooseSubstitution(tr("Substitution file for %1").arg(QDir::toNativeSeparators(prefixPath)),
                                         dir.exists() ? dir.path() : m_projectFileDir, QFileDialog::ExistingFile);
  } else {
    const QDir dir(prefixPath);
    replacementPath = chooseSubstitution(tr("Substitution directory for %1").arg(QDir::toNativeSeparators(prefixPath)),
                                         dir.exists() ? prefixPath : m_projectFileDir, QFileDialog::Directory);
  }
  replacementPath = RelinkablePath::normalize(replacementPath);

  if (replacementPath.isEmpty()) {
    return;
  }

  if (prefixPath == replacementPath) {
    return;
  }

  QString newPath(replacementPath);
  newPath += QChar('/');
  newPath += suffixPath;

  m_model.replacePrefix(prefixPath, replacementPath, (RelinkablePath::Type) type);

  if (m_model.checkForMerges()) {
    ui.errorLabel->setText(tr("This change would merge several files into one."));
    ui.errorLabel->setVisible(true);
    ui.pathVisualization->clear();
    ui.pathVisualization->setVisible(false);
  } else {
    ui.pathVisualization->setPath(RelinkablePath(newPath, (RelinkablePath::Type) type), /*clickable=*/false);
    ui.pathVisualization->setVisible(true);
  }

  ui.undoButton->setVisible(true);
  ui.listView->update();
}  // RelinkingDialog::pathButtonClicked

void RelinkingDialog::updateSummary() {
  const int missing = m_model.missingCount();
  const QString what
      = missing == 0 ? tr("All files were found.") : tr("%n file(s) or folder(s) are missing.", nullptr, missing);
  m_summary->setText(
      what + QStringLiteral(" ")
      + tr("Select a missing one, then click the folder in its path above the list, or use Relink folder… or "
           "Relink file…. A relinked folder takes every file from that folder along. Check the result, then OK."));
  updateButtons();
}

void RelinkingDialog::updateButtons() {
  const QModelIndexList rows
      = ui.listView->selectionModel() ? ui.listView->selectionModel()->selectedIndexes() : QModelIndexList();
  const bool one = rows.size() == 1;
  const int type = one ? rows.front().data(m_model.TypeRole).toInt() : -1;
  m_relinkFolder->setEnabled(one);
  m_relinkFile->setEnabled(one && type == RelinkablePath::File);
}

QString RelinkingDialog::chooseSubstitution(const QString& title, const QString& startDir, const int fileMode) {
  // STA's own choosers with plain icons: Windows file icons can freeze them (see FileChooserIcons.h). The folder
  // chooser shows folders only: with files shown, people opened the folder, picked a file and found Choose
  // disabled. Choose with nothing picked takes the folder that is open.
  QFileDialog dialog(this, title, startDir);
  dialog.setFileMode(static_cast<QFileDialog::FileMode>(fileMode));
  dialog.setOption(QFileDialog::ShowDirsOnly, fileMode == QFileDialog::Directory);
  file_chooser::usePlainIcons(dialog);
  if (dialog.exec() != QDialog::Accepted) {
    return QString();
  }
  const QStringList chosen = dialog.selectedFiles();
  return chosen.isEmpty() ? QString() : chosen.front();
}

// The buttons do what clicking the folder or the file name in the path above the list does.
void RelinkingDialog::relinkSelected(const bool folder) {
  const QModelIndexList rows = ui.listView->selectionModel()->selectedIndexes();
  if (rows.size() != 1)
    return;
  const QString path = RelinkablePath::normalize(rows.front().data(m_model.UncommittedPathRole).toString());
  const int type = rows.front().data(m_model.TypeRole).toInt();
  if (type == RelinkablePath::Dir) {
    pathButtonClicked(path, QString(), RelinkablePath::Dir);
  } else if (folder) {
    const int slash = path.lastIndexOf(QChar('/'));
    if (slash <= 0)
      return;
    pathButtonClicked(path.left(slash), path.mid(slash + 1), RelinkablePath::Dir);
  } else {
    pathButtonClicked(path, QString(), RelinkablePath::File);
  }
}

void RelinkingDialog::undoButtonClicked() {
  m_model.rollbackChanges();  // Has to go before selectionChanged()
  selectionChanged(ui.listView->selectionModel()->selection(), QItemSelection());
}

void RelinkingDialog::commitChanges() {
  m_model.commitChanges();
  accept();
}