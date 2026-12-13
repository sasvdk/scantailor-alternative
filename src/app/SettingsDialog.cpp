// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "SettingsDialog.h"
#include "DisabledReason.h"

#include <core/ApplicationSettings.h>
#include <tiff.h>

#include <QtCore/QDir>
#include <QtWidgets/QMessageBox>
#include <cmath>
#include <QFileDialog>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QCheckBox>
#include <QGroupBox>

#include "Application.h"

SettingsDialog::SettingsDialog(QWidget* parent) : QDialog(parent) {
  ui.setupUi(this);
  // (1.0.93) Deviation spin boxes in the order they are drawn: Deskew, Select content, Margins; each Coef then
  // Threshold.
  {
    QWidget* chain[] = {ui.highlightDeviationCB,
                        ui.deskewDeviationCoefSB,
                        ui.deskewDeviationThresholdSB,
                        ui.selectContentDeviationCoefSB,
                        ui.selectContentDeviationThresholdSB,
                        ui.marginsDeviationCoefSB,
                        ui.marginsDeviationThresholdSB};
    for (int i = 1; i < 7; ++i)
      QWidget::setTabOrder(chain[i - 1], chain[i]);
  }

  ApplicationSettings& settings = ApplicationSettings::getInstance();
  auto* miscellaneous = new QWidget(ui.tabWidget);
  miscellaneous->setObjectName("miscellaneousTab");
  auto* layout = new QVBoxLayout(miscellaneous);
  auto* label = new QLabel(tr("Image editor:"), miscellaneous);
  layout->addWidget(label);
  auto* row = new QHBoxLayout();
  m_imageEditor = new QLineEdit(settings.getImageEditor(), miscellaneous);
  m_imageEditor->setObjectName("imageEditorPath");
  m_imageEditor->setPlaceholderText(tr("Use the system default application"));
  label->setBuddy(m_imageEditor);
  row->addWidget(m_imageEditor, 1);
  auto* browse = new QPushButton(tr("Browse…"), miscellaneous);
  browse->setObjectName("browseImageEditor");
  row->addWidget(browse);
  auto* clear = new QPushButton(tr("Clear"), miscellaneous);
  clear->setObjectName("clearImageEditor");
  row->addWidget(clear);
  layout->addLayout(row);
  auto* hint = new QLabel(tr("Used when opening source images from the thumbnails. Select the editor's program file, "
                             "or leave this empty to use the system default application."),
                          miscellaneous);
  hint->setWordWrap(true);
  layout->addWidget(hint);
  {
    auto* experimental = new QGroupBox(tr("Experimental features"), miscellaneous);
    experimental->setObjectName("experimentalFeatures");
    auto* box = new QVBoxLayout(experimental);
    m_levelPresets = new QCheckBox(tr("Level presets"), experimental);
    m_levelPresets->setObjectName("levelPresetsFeature");
    m_levelPresets->setChecked(settings.isLevelPresetsEnabled());
    box->addWidget(m_levelPresets);
    auto* about = new QLabel(tr("Adds a Level Presets panel to the Output stage that lightens Color/Grayscale and "
                                "Mixed pages: Levels white point, Auto Contrast and a midtone shift, as in Photoshop. "
                                "Pages that already use level presets keep them when this is turned off."),
                             experimental);
    about->setWordWrap(true);
    box->addWidget(about);
    layout->addSpacing(8);
    layout->addWidget(experimental);
  }
  layout->addStretch();
  connect(clear, &QPushButton::clicked, m_imageEditor, &QLineEdit::clear);
  connect(browse, &QPushButton::clicked, this, [this] {
    auto path = QFileDialog::getOpenFileName(this, tr("Select image editor"), m_imageEditor->text(),
                                             tr("Programs (*.exe);;All files (*)"));
    if (!path.isEmpty())
      m_imageEditor->setText(QDir::toNativeSeparators(path));
  });
  ui.tabWidget->insertTab(ui.tabWidget->indexOf(ui.tab_2) + 1, miscellaneous, tr("Miscellaneous"));
  // (1.0.93) This tab is built after the .ui, so Tab used to reach OK and Cancel before its fields; put them right
  // after the tab bar, in the order drawn.
  {
    QWidget* chain[] = {ui.tabWidget->focusProxy(), m_imageEditor, browse, clear, m_levelPresets};
    for (int i = 1; i < 5; ++i)
      if (chain[i - 1])
        QWidget::setTabOrder(chain[i - 1], chain[i]);
  }


  ui.colorSchemeBox->addItem(tr("Dark"), "dark");
  ui.colorSchemeBox->addItem(tr("Light"), "light");
  ui.colorSchemeBox->addItem(tr("Native"), "native");
  ui.colorSchemeBox->setCurrentIndex(ui.colorSchemeBox->findData(settings.getColorScheme()));
  connect(ui.colorSchemeBox, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), [this](int) {
    QMessageBox::information(this, tr("Information"), tr("Restart ScanTailor to apply the new color scheme."));
  });

  ui.tiffCompressionBWBox->addItem(tr("None"), COMPRESSION_NONE);
  ui.tiffCompressionBWBox->addItem(tr("LZW"), COMPRESSION_LZW);
  ui.tiffCompressionBWBox->addItem(tr("Deflate"), COMPRESSION_DEFLATE);
  ui.tiffCompressionBWBox->addItem(tr("CCITT G4"), COMPRESSION_CCITTFAX4);
  ui.tiffCompressionBWBox->setCurrentIndex(ui.tiffCompressionBWBox->findData(settings.getTiffBwCompression()));

  ui.tiffCompressionColorBox->addItem(tr("None"), COMPRESSION_NONE);
  ui.tiffCompressionColorBox->addItem(tr("LZW"), COMPRESSION_LZW);
  ui.tiffCompressionColorBox->addItem(tr("Deflate"), COMPRESSION_DEFLATE);
  ui.tiffCompressionColorBox->addItem(tr("JPEG"), COMPRESSION_JPEG);
  ui.tiffCompressionColorBox->setCurrentIndex(ui.tiffCompressionColorBox->findData(settings.getTiffColorCompression()));

  {
    auto* app = static_cast<Application*>(qApp);
    for (const QString& locale : app->getLanguagesList()) {
      // Each language in its own name (Deutsch, français, 日本語), so a reader of that language finds it.
      QString languageName = QLocale(locale).nativeLanguageName();
      if (!languageName.isEmpty())
        languageName[0] = languageName[0].toUpper();
      if (!locale.contains(QChar('_')))
        languageName = languageName.section(" de ", 0, 0);  // "Español", not "Español de España"
      if (locale == "en" || languageName.isEmpty())
        languageName = QLocale::languageToString(QLocale(locale).language());
      ui.languageBox->addItem(languageName, locale);
    }
    ui.languageBox->setCurrentIndex(ui.languageBox->findData(app->getCurrentLocale()));
    // Panels built in code keep their texts until the next start (1.0.71).
    connect(ui.languageBox, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
      QMessageBox::information(this, tr("Information"), tr("Restart ScanTailor to show the new language everywhere."));
    });
    ui.languageBox->setEnabled(ui.languageBox->count() > 1);
    setDisabledReason(ui.languageBox, tr("Only one language is installed."));  // UI-023 (1.0.65)
  }

  ui.blackOnWhiteDetectionCB->setChecked(settings.isBlackOnWhiteDetectionEnabled());
  ui.blackOnWhiteDetectionAtOutputCB->setEnabled(ui.blackOnWhiteDetectionCB->isChecked());
  ui.blackOnWhiteDetectionAtOutputCB->setChecked(settings.isBlackOnWhiteDetectionOutputEnabled());
  connect(ui.blackOnWhiteDetectionCB, SIGNAL(clicked(bool)), SLOT(blackOnWhiteDetectionToggled(bool)));

  ui.highlightDeviationCB->setChecked(settings.isHighlightDeviationEnabled());

  ui.deskewDeviationCoefSB->setValue(settings.getDeskewDeviationCoef());
  ui.deskewDeviationThresholdSB->setValue(settings.getDeskewDeviationThreshold());
  ui.selectContentDeviationCoefSB->setValue(settings.getSelectContentDeviationCoef());
  ui.selectContentDeviationThresholdSB->setValue(settings.getSelectContentDeviationThreshold());
  ui.marginsDeviationCoefSB->setValue(settings.getMarginsDeviationCoef());
  ui.marginsDeviationThresholdSB->setValue(settings.getMarginsDeviationThreshold());

  ui.autoSaveProjectCB->setChecked(settings.isAutoSaveProjectEnabled());

  ui.thumbnailQualitySB->setValue(settings.getThumbnailQuality().width());
  ui.thumbnailSizeSB->setValue(settings.getMaxLogicalThumbnailSize().toSize().width());

  ui.singleColumnThumbnailsCB->setChecked(settings.isSingleColumnThumbnailDisplayEnabled());
  ui.cancelingSelectionQuestionCB->setChecked(settings.isCancelingSelectionQuestionEnabled());

  connect(ui.buttonBox, SIGNAL(accepted()), SLOT(commitChanges()));
}

SettingsDialog::~SettingsDialog() = default;

void SettingsDialog::commitChanges() {
  ApplicationSettings& settings = ApplicationSettings::getInstance();
  settings.setImageEditor(QDir::fromNativeSeparators(m_imageEditor->text().trimmed()));
  settings.setLevelPresetsEnabled(m_levelPresets->isChecked());

  settings.setAutoSaveProjectEnabled(ui.autoSaveProjectCB->isChecked());
  settings.setHighlightDeviationEnabled(ui.highlightDeviationCB->isChecked());
  settings.setColorScheme(ui.colorSchemeBox->currentData().toString());

  settings.setTiffBwCompression(ui.tiffCompressionBWBox->currentData().toInt());
  settings.setTiffColorCompression(ui.tiffCompressionColorBox->currentData().toInt());
  settings.setLanguage(ui.languageBox->currentData().toString());

  settings.setDeskewDeviationCoef(ui.deskewDeviationCoefSB->value());
  settings.setDeskewDeviationThreshold(ui.deskewDeviationThresholdSB->value());
  settings.setSelectContentDeviationCoef(ui.selectContentDeviationCoefSB->value());
  settings.setSelectContentDeviationThreshold(ui.selectContentDeviationThresholdSB->value());
  settings.setMarginsDeviationCoef(ui.marginsDeviationCoefSB->value());
  settings.setMarginsDeviationThreshold(ui.marginsDeviationThresholdSB->value());

  settings.setBlackOnWhiteDetectionEnabled(ui.blackOnWhiteDetectionCB->isChecked());
  settings.setBlackOnWhiteDetectionOutputEnabled(ui.blackOnWhiteDetectionAtOutputCB->isChecked());

  {
    const int quality = ui.thumbnailQualitySB->value();
    settings.setThumbnailQuality(QSize(quality, quality));
  }
  {
    const double width = ui.thumbnailSizeSB->value();
    const double height = std::round((width * (16.0 / 25.0)) * 100) / 100;
    settings.setMaxLogicalThumbnailSize(QSizeF(width, height));
  }

  settings.setSingleColumnThumbnailDisplayEnabled(ui.singleColumnThumbnailsCB->isChecked());
  settings.setCancelingSelectionQuestionEnabled(ui.cancelingSelectionQuestionCB->isChecked());

  emit settingsChanged();
}

void SettingsDialog::blackOnWhiteDetectionToggled(bool checked) {
  ui.blackOnWhiteDetectionAtOutputCB->setEnabled(checked);
}
