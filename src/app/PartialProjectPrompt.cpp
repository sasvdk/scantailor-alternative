// SPDX-License-Identifier: GPL-3.0-or-later
#include "PartialProjectPrompt.h"

#include <QMessageBox>
#include <QPushButton>

PartialProjectPrompt::Choice PartialProjectPrompt::ask(QWidget* parent, const int skippedRecords) {
  QMessageBox box(QMessageBox::Warning, tr("Overwrite the project file?"),
                  tr("%n record(s) of this project could not be read when it was opened.", nullptr, skippedRecords)
                      + "\n\n"
                      + tr("Saving it to the same file deletes them for good. Use Save as… to keep the original file."),
                  QMessageBox::NoButton, parent);
  box.setObjectName("partialProjectOverwrite");
  QPushButton* overwrite = box.addButton(tr("Overwrite"), QMessageBox::DestructiveRole);
  QPushButton* saveAs = box.addButton(tr("Save as…"), QMessageBox::AcceptRole);
  QPushButton* cancel = box.addButton(QMessageBox::Cancel);
  box.setDefaultButton(saveAs);
  box.setEscapeButton(cancel);
  box.exec();
  if (box.clickedButton() == overwrite) {
    return Choice::Overwrite;
  }
  if (box.clickedButton() == saveAs) {
    return Choice::SaveAs;
  }
  return Choice::Cancel;
}
