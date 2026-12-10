// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_APP_PDFIMPORTDIALOG_H_
#define SCANTAILOR_APP_PDFIMPORTDIALOG_H_

#include <QDialog>

#include "PdfImport.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;

// Asks how a PDF's pages become TIFF files: resolution, colour and the folder they go to.
class PdfImportDialog : public QDialog {
  Q_OBJECT
  friend class HomeScreenChecks;

 public:
  PdfImportDialog(const QString& pdfPath, const pdf_import::Info& info, QWidget* parent = nullptr);

  pdf_import::Options options() const;

  // An empty folder next to the PDF, named after it ("Frontier.pdf" → "Frontier", or
  // "Frontier (2)" when that folder already has files in it).
  static QString defaultFolder(const QString& pdfPath);

 private:
  void accept() override;

  QString m_pdfPath;
  pdf_import::Info m_info;
  QSpinBox* m_dpi = nullptr;
  QComboBox* m_color = nullptr;
  QLineEdit* m_folder = nullptr;
};

#endif  // SCANTAILOR_APP_PDFIMPORTDIALOG_H_
