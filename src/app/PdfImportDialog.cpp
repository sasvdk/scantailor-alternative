// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "PdfImportDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <cmath>

PdfImportDialog::PdfImportDialog(const QString& pdfPath, const pdf_import::Info& info, QWidget* parent)
    : QDialog(parent), m_pdfPath(pdfPath), m_info(info) {
  setObjectName("pdfImportDialog");
  setWindowTitle(tr("Import PDF"));
  auto* layout = new QVBoxLayout(this);

  const QSizeF inches = info.firstPageSizePt / 72.0;
  const QString pages = info.pageCount == 1 ? tr("1 page") : tr("%1 pages").arg(info.pageCount);
  auto* about = new QLabel(tr("<b>%1</b><br>%4, %2 × %3 in")
                               .arg(QFileInfo(pdfPath).fileName().toHtmlEscaped())
                               .arg(inches.width(), 0, 'f', 2)
                               .arg(inches.height(), 0, 'f', 2)
                               .arg(pages),
                           this);
  about->setObjectName("pdfAbout");
  about->setWordWrap(true);
  layout->addWidget(about);

  auto* form = new QFormLayout();
  m_dpi = new QSpinBox(this);
  m_dpi->setObjectName("pdfDpi");
  m_dpi->setRange(72, 1200);
  m_dpi->setSuffix(tr(" DPI"));
  m_dpi->setValue(info.suggestedDpi);
  form->addRow(tr("Resolution:"), m_dpi);
  auto* found = new QLabel(info.nativeDpi > 0
                               ? tr("The scans in this PDF are %1 DPI. Keep that to get their pixels back unchanged.")
                                     .arg(pdf_import::snapDpi(info.nativeDpi))
                               : tr("No scans found inside (a PDF made from text?). Pick the resolution to draw the "
                                    "pages at."),
                           this);
  found->setObjectName("pdfFound");
  found->setWordWrap(true);
  form->addRow(QString(), found);

  m_color = new QComboBox(this);
  m_color->setObjectName("pdfColor");
  m_color->addItem(tr("Automatic"), int(pdf_import::ColorMode::Automatic));
  m_color->addItem(tr("Color"), int(pdf_import::ColorMode::Color));
  m_color->addItem(tr("Grayscale"), int(pdf_import::ColorMode::Grayscale));
  m_color->setToolTip(tr("Automatic keeps color pages in color, saves gray pages as grayscale and pure black "
                         "and white pages as 1-bit."));
  form->addRow(tr("Color:"), m_color);

  auto* folderRow = new QHBoxLayout();
  m_folder = new QLineEdit(QDir::toNativeSeparators(defaultFolder(pdfPath)), this);
  m_folder->setObjectName("pdfFolder");
  auto* browse = new QPushButton(tr("Browse…"), this);
  folderRow->addWidget(m_folder, 1);
  folderRow->addWidget(browse);
  form->addRow(tr("Folder:"), folderRow);
  layout->addLayout(form);

  const QStringList names = pdf_import::fileNames(info.pageCount, QStringLiteral("page-"));
  auto* hint = new QLabel(tr("STA writes %1 to %2 into this folder, then opens New project with them. "
                             "The PDF itself is only read.")
                              .arg(names.first(), names.last()),
                          this);
  hint->setObjectName("pdfHint");
  hint->setWordWrap(true);
  layout->addWidget(hint);

  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  buttons->button(QDialogButtonBox::Ok)->setText(tr("Import"));
  layout->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::accepted, this, &PdfImportDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(browse, &QPushButton::clicked, this, [this] {
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Folder for the pages"), m_folder->text());
    if (!dir.isEmpty()) m_folder->setText(QDir::toNativeSeparators(dir));
  });
  setMinimumWidth(560);
}

QString PdfImportDialog::defaultFolder(const QString& pdfPath) {
  const QFileInfo pdf(pdfPath);
  const QString base = pdf.absoluteDir().filePath(pdf.completeBaseName());
  QString candidate = base;
  for (int n = 2; n < 1000; ++n) {
    const QDir dir(candidate);
    if (!dir.exists() || dir.isEmpty()) {
      return candidate;
    }
    candidate = QStringLiteral("%1 (%2)").arg(base).arg(n);
  }
  return candidate;
}

pdf_import::Options PdfImportDialog::options() const {
  pdf_import::Options options;
  options.dpi = m_dpi->value();
  options.color = pdf_import::ColorMode(m_color->currentData().toInt());
  options.outDir = QDir::fromNativeSeparators(m_folder->text().trimmed());
  // At the scans' own resolution pictures are copied pixel for pixel, without smoothing.
  options.exactPixels = m_info.nativeDpi > 0 && std::abs(options.dpi - m_info.nativeDpi) <= options.dpi * 0.01;
  return options;
}

void PdfImportDialog::accept() {
  const pdf_import::Options opts = options();
  if (opts.outDir.isEmpty()) {
    QMessageBox::warning(this, windowTitle(), tr("Choose a folder for the pages."));
    return;
  }
  const QDir dir(opts.outDir);
  for (const QString& name : pdf_import::fileNames(m_info.pageCount, opts.prefix)) {
    if (QFileInfo::exists(dir.filePath(name))) {
      QMessageBox::warning(this, windowTitle(),
                           tr("%1 already exists in this folder. Choose an empty folder.").arg(name));
      return;
    }
  }
  QDialog::accept();
}
