#include <QHBoxLayout>
#include <QIntValidator>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include "../../DisabledReason.h"
#include "../../OutputSectionHeader.h"
#include "TabOrder.h"
// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "OptionsWidget.h"

#include "PaperTextureWidget.h"
#include "LevelPresetsWidget.h"
#include "ApplicationSettings.h"

#include <QToolTip>
#include <QPushButton>
#include <QSignalBlocker>
#include <QMessageBox>
#include <utility>

#include "../../Utils.h"
#include "ApplyColorsDialog.h"
#include "FillZoneComparator.h"
#include "OptionsWidgetBinarizationOtsu.h"
#include "OptionsWidgetBinarizationSauvola.h"
#include "OptionsWidgetBinarizationWolf.h"
#include "PictureZoneComparator.h"

using namespace core;

namespace output {
OptionsWidget::OptionsWidget(std::shared_ptr<Settings> settings, const PageSelectionAccessor& pageSelectionAccessor)
    : m_settings(std::move(settings)),
      m_pageSelectionAccessor(pageSelectionAccessor),
      m_despeckleLevel(1.0),
      m_lastTab(TAB_OUTPUT),
      m_connectionManager(std::bind(&OptionsWidget::setupUiConnections, this)) {
  setupUi(this);
  {
    // Image Preparation and Color Operations are rarely needed: start them collapsed,
    // once. After that each section keeps the state the user leaves it in.
    ApplicationSettings& appSettings = ApplicationSettings::getInstance();
    if (!appSettings.isOutputSectionsCollapsedByDefaultApplied()) {
      for (const char* section : {"commonOptions", "colorOperationsOptions"}) {
        appSettings.setSectionCollapsed(QLatin1String(section), true);
      }
      appSettings.setOutputSectionsCollapsedByDefaultApplied(true);
    }
  }
  auto* applyConversion = new QPushButton(tr("Apply to…"), paperRestorationGroup);
  applyConversion->setObjectName("applyPaperConversionButton");
  applyConversion->setToolTip(
      tr("Apply grayscale conversion, paper cleanup and tolerance to other pages. Background settings and exclusions "
         "are kept separately."));
  paperRestorationLayout->addWidget(applyConversion, 0, Qt::AlignHCenter);
  connect(applyConversion, &QPushButton::clicked, this, &OptionsWidget::applyPaperConversion);
  m_textureWidget = new PaperTextureWidget(paperRestorationGroup->parentWidget());
  auto* sectionLayout = qobject_cast<QVBoxLayout*>(paperRestorationGroup->parentWidget()->layout());
  sectionLayout->insertWidget(sectionLayout->indexOf(paperRestorationGroup) + 1, m_textureWidget);
  auto* toneRow = new QHBoxLayout;
  auto* lighter = new QPushButton(tr("Lighter"), paperRestorationGroup);
  auto* darker = new QPushButton(tr("Darker"), paperRestorationGroup);
  lighter->setObjectName("grayscaleLighter");
  darker->setObjectName("grayscaleDarker");
  lighter->setToolTip(tr("Make the paper lighter ([)."));
  darker->setToolTip(tr("Make the paper darker (])."));
  m_toneSpin = new QSpinBox(paperRestorationGroup);
  m_toneSpin->setObjectName("grayscaleTone");
  m_toneSpin->setRange(-10, 10);
  m_toneSpin->setToolTip(tr("Levels adjustment. Positive values darken; negative values lighten. Set 0 to reset."));
  toneRow->addWidget(lighter);
  toneRow->addWidget(m_toneSpin);
  toneRow->addWidget(darker);
  paperRestorationLayout->insertLayout(1, toneRow);
  auto* whiteRow = new QHBoxLayout;
  auto* whiteLabel = new QLabel(tr("White point"), paperRestorationGroup);
  m_whitePointSpin = new QSpinBox(paperRestorationGroup);
  m_whitePointSpin->setObjectName("grayscaleWhitePoint");
  m_whitePointSpin->setRange(1, 255);
  m_whitePointSpin->setValue(255);
  m_whitePointSpin->setKeyboardTracking(false);
  m_whitePointSpin->setToolTip(tr(
      "Input white point for Levels. Lower values lighten gray pixels. 225 gives a gentle adjustment; 255 leaves them "
      "unchanged. Black stays black. Applied after the Lighter/Darker adjustment and before background replacement."));
  whiteLabel->setBuddy(m_whitePointSpin);
  auto* resetWhite = new QPushButton(tr("Reset"), paperRestorationGroup);
  resetWhite->setObjectName("resetGrayscaleWhitePoint");
  resetWhite->setToolTip(tr("Reset white point to 255."));
  whiteRow->addWidget(whiteLabel);
  whiteRow->addWidget(m_whitePointSpin);
  whiteRow->addWidget(resetWhite);
  paperRestorationLayout->insertLayout(2, whiteRow);
  connect(resetWhite, &QPushButton::clicked, this, [this] { m_whitePointSpin->setValue(255); });

  connect(lighter, &QPushButton::clicked, this, [this] { m_toneSpin->setValue(m_toneSpin->value() - 1); });
  connect(darker, &QPushButton::clicked, this, [this] { m_toneSpin->setValue(m_toneSpin->value() + 1); });
  connect(m_whitePointSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this] { paperRestorationChanged(); });
  connect(m_toneSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this] { paperRestorationChanged(); });
  connect(m_textureWidget, &PaperTextureWidget::changed, this, &OptionsWidget::textureChanged);
  connect(m_textureWidget, &PaperTextureWidget::applyRequested, this,
          [this] { applySection(ApplyScope::Background, tr("Replace background")); });
  m_levelPresetsWidget = new LevelPresetsWidget(this);
  connect(m_levelPresetsWidget, &LevelPresetsWidget::changed, this, &OptionsWidget::levelPresetsChanged);


  m_delayedReloadRequest.setSingleShot(true);

  depthPerceptionSlider->setMinimum(qRound(DepthPerception::minValue() * 10));
  depthPerceptionSlider->setMaximum(qRound(DepthPerception::maxValue() * 10));

  despeckleSlider->setMinimum(qRound(0.5 * 10));
  despeckleSlider->setMaximum(qRound(3.5 * 10));

  colorModeSelector->addItem(tr("Black and white"), BLACK_AND_WHITE);
  colorModeSelector->addItem(tr("Color"), COLOR_GRAYSCALE);
  colorModeSelector->addItem(tr("Color to grayscale"), PAPER_GRAYSCALE);
  colorModeSelector->addItem(tr("Mixed"), MIXED);

  thresholdMethodBox->addItem(tr("Otsu"), T_OTSU);
  thresholdMethodBox->addItem(tr("Sauvola"), T_SAUVOLA);
  thresholdMethodBox->addItem(tr("Wolf"), T_WOLF);
  thresholdMethodBox->addItem(tr("Fox"), T_FOX);
  thresholdMethodBox->addItem(tr("Window"), T_WINDOW);
  thresholdMethodBox->addItem(tr("Bradley"), T_BRADLEY);
  thresholdMethodBox->addItem(tr("Grad"), T_GRAD);
  thresholdMethodBox->addItem(tr("EdgePlus"), T_EDGEPLUS);
  thresholdMethodBox->addItem(tr("BlurDiv"), T_BLURDIV);
  thresholdMethodBox->addItem(tr("EdgeDiv"), T_EDGEDIV);

  fillingColorBox->addItem(tr("Background"), FILL_BACKGROUND);
  applyColorsButton->setToolTip(tr("Apply only filling areas and filling color to other pages."));
  fillingOptions->setToolTip(
      tr("Solid color for enabled offcut, margin and outside-page filling: detected paper background, white or black. "
         "This does not select a background image or texture source."));
  fillingColorBox->addItem(tr("White"), FILL_WHITE);
  fillingColorBox->addItem(tr("Black"), FILL_BLACK);

  QPointer<OptionsWidgetBinarization> otsuOptionsWidgetBinarization = new OptionsWidgetBinarizationOtsu(m_settings);
  QPointer<OptionsWidgetBinarization> sauvolaOptionsWidgetBinarization
      = new OptionsWidgetBinarizationSauvola(m_settings);
  QPointer<OptionsWidgetBinarization> wolfOptionsWidgetBinarization = new OptionsWidgetBinarizationWolf(m_settings);
  QPointer<OptionsWidgetBinarization> foxOptionsWidgetBinarization = new OptionsWidgetBinarizationWolf(m_settings);
  QPointer<OptionsWidgetBinarization> windowOptionsWidgetBinarization = new OptionsWidgetBinarizationWolf(m_settings);
  QPointer<OptionsWidgetBinarization> bradleyOptionsWidgetBinarization
      = new OptionsWidgetBinarizationSauvola(m_settings);
  QPointer<OptionsWidgetBinarization> gradOptionsWidgetBinarization = new OptionsWidgetBinarizationWolf(m_settings);
  QPointer<OptionsWidgetBinarization> edgeplusOptionsWidgetBinarization
      = new OptionsWidgetBinarizationSauvola(m_settings);
  QPointer<OptionsWidgetBinarization> blurdivOptionsWidgetBinarization
      = new OptionsWidgetBinarizationSauvola(m_settings);
  QPointer<OptionsWidgetBinarization> edgedivOptionsWidgetBinarization
      = new OptionsWidgetBinarizationSauvola(m_settings);

  while (binarizationOptions->count() != 0) {
    binarizationOptions->removeWidget(binarizationOptions->widget(0));
  }
  addOptionsWidgetBinarization(otsuOptionsWidgetBinarization);
  addOptionsWidgetBinarization(sauvolaOptionsWidgetBinarization);
  addOptionsWidgetBinarization(wolfOptionsWidgetBinarization);
  addOptionsWidgetBinarization(foxOptionsWidgetBinarization);
  addOptionsWidgetBinarization(windowOptionsWidgetBinarization);
  addOptionsWidgetBinarization(bradleyOptionsWidgetBinarization);
  addOptionsWidgetBinarization(gradOptionsWidgetBinarization);
  addOptionsWidgetBinarization(edgeplusOptionsWidgetBinarization);
  addOptionsWidgetBinarization(blurdivOptionsWidgetBinarization);
  addOptionsWidgetBinarization(edgedivOptionsWidgetBinarization);
  updateBinarizationOptionsDisplay(binarizationOptions->currentIndex());

  pictureShapeSelector->addItem(tr("Off"), OFF_SHAPE);
  pictureShapeSelector->addItem(tr("Free"), FREE_SHAPE);
  pictureShapeSelector->addItem(tr("Rectangular"), RECTANGULAR_SHAPE);

  updateDpiDisplay();
  updateColorsDisplay();
  updateDewarpingDisplay();

  connect(binarizationOptions, SIGNAL(currentChanged(int)), this, SLOT(updateBinarizationOptionsDisplay(int)));

  setupUiConnections();
  configureOutputSections();
  updateDpiDisplay();
  updateColorsDisplay();
  updateDewarpingDisplay();
}

OptionsWidget::~OptionsWidget() = default;

void OptionsWidget::preUpdateUI(const PageId& pageId) {
  auto block = m_connectionManager.getScopedBlock();
  m_refreshedOutputs.erase(pageId);

  const Params params = m_settings->getParams(pageId);
  m_pageId = pageId;
  m_outputDpi = params.outputDpi();
  m_colorParams = params.colorParams();
  m_splittingOptions = params.splittingOptions();
  m_pictureShapeOptions = params.pictureShapeOptions();
  m_dewarpingOptions = params.dewarpingOptions();
  m_depthPerception = params.depthPerception();
  m_despeckleLevel = params.despeckleLevel();

  updateDpiDisplay();
  updateColorsDisplay();
  updateDewarpingDisplay();
  updateProcessingDisplay();
}

void OptionsWidget::postUpdateUI() {
  auto block = m_connectionManager.getScopedBlock();
  m_refreshedOutputs.erase(m_pageId);

  updateProcessingDisplay();
  m_dewarpingOptions = m_settings->getParams(m_pageId).dewarpingOptions();
  updateDewarpingDisplay();
}

void OptionsWidget::tabChanged(const ImageViewTab tab) {
  m_lastTab = tab;
  updateDpiDisplay();
  updateColorsDisplay();
  updateDewarpingDisplay();
  reloadIfNecessary();
}

void OptionsWidget::distortionModelChanged(const dewarping::DistortionModel& model) {
  m_settings->setDistortionModel(m_pageId, model);

  m_dewarpingOptions.setDewarpingMode(MANUAL);
  m_settings->setDewarpingOptions(m_pageId, m_dewarpingOptions);
  updateDewarpingDisplay();
}

void OptionsWidget::colorModeChanged(const int idx) {
  const int mode = colorModeSelector->itemData(idx).toInt();
  if (mode == PAPER_GRAYSCALE && !confirmTextureConversion({m_pageId})) {
    updateColorsDisplay();
    return;
  }
  m_colorParams.setColorMode((ColorMode) mode);
  if (mode == PAPER_GRAYSCALE) {
    auto common = m_colorParams.colorCommonOptions();
    auto paper = common.paperRestoration();
    paper.enabled = true;
    common.setPaperRestoration(paper);
    m_colorParams.setColorCommonOptions(common);
  }
  m_settings->setColorParams(m_pageId, m_colorParams);
  updateColorsDisplay();
  emit reloadRequested();
}

void OptionsWidget::levelPresetsChanged() {
  auto common = m_colorParams.colorCommonOptions();
  common.setLevelPresets(m_levelPresetsWidget->options());
  m_colorParams.setColorCommonOptions(common);
  m_settings->setColorParams(m_pageId, m_colorParams);
  emit invalidateThumbnail(m_pageId);
  m_delayedReloadRequest.start(250);
}

void OptionsWidget::textureChanged() {
  const auto options = m_textureWidget->options();
  const auto previous = m_settings->projectBackgrounds();
  const bool globalChanged = previous.first != options.first || previous.second != options.second
                             || previous.twoBackgrounds != options.twoBackgrounds;
  m_settings->setProjectBackgrounds(options);
  auto common = m_colorParams.colorCommonOptions();
  common.setPaperTexture(options);
  m_colorParams.setColorCommonOptions(common);
  m_settings->setColorParams(m_pageId, m_colorParams);
  if (globalChanged)
    emit invalidateAllThumbnails();
  else
    emit invalidateThumbnail(m_pageId);
  m_delayedReloadRequest.start(250);
}
void OptionsWidget::applyPaperConversion() {
  auto* dialog = new ApplyColorsDialog(this, m_pageId, m_pageSelectionAccessor);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(tr("Apply Color to grayscale settings"));
  connect(dialog, &ApplyColorsDialog::accepted, this, [this](const std::set<PageId>& pages) {
    const auto paper = m_colorParams.colorCommonOptions().paperRestoration();
    for (const auto& id : pages) {
      auto color = m_settings->getParams(id).colorParams();
      auto common = color.colorCommonOptions();
      common.setPaperRestoration(paper);
      color.setColorCommonOptions(common);
      m_settings->setColorParams(id, color);
    }
    emit invalidateAllThumbnails();
    if (pages.count(m_pageId))
      emit reloadRequested();
  });
  dialog->show();
}
void OptionsWidget::adjustGrayscaleTone(int delta) {
  if (m_colorParams.colorMode() == PAPER_GRAYSCALE && m_colorParams.colorCommonOptions().paperRestoration().enabled)
    m_toneSpin->setValue(m_toneSpin->value() + delta);
}
void OptionsWidget::paperRestorationChanged() {
  ColorCommonOptions common = m_colorParams.colorCommonOptions();
  PaperRestorationOptions paper = common.paperRestoration();
  const auto before = paper;
  paper.enabled = paperRestorationCB->isChecked();
  paper.interior = paperInteriorCB->isChecked();
  paper.margins = paperMarginCombo->currentIndex();
  paper.tolerance = paperToleranceSpin->value();
  paper.tone = m_toneSpin->value();
  paper.whitePoint = m_whitePointSpin->value();
  common.setPaperRestoration(paper);
  m_colorParams.setColorCommonOptions(common);
  m_settings->setColorParams(m_pageId, m_colorParams);
  updateColorsDisplay();
  auto nonTone = paper;
  nonTone.tone = before.tone;
  nonTone.whitePoint = before.whitePoint;
  if (nonTone == before && paper.enabled && m_colorParams.colorMode() == PAPER_GRAYSCALE && m_lastTab == TAB_OUTPUT) {
    bool handled = false;
    emit grayscaleToneRequested(m_pageId, paper.tone, paper.whitePoint, &handled);
    if (handled) {
      m_delayedReloadRequest.stop();
      return;
    }
  }
  emit invalidateThumbnail(m_pageId);
  m_delayedReloadRequest.start(250);
}

void OptionsWidget::thresholdMethodChanged(int idx) {
  const BinarizationMethod method = (BinarizationMethod) thresholdMethodBox->itemData(idx).toInt();
  BlackWhiteOptions blackWhiteOptions(m_colorParams.blackWhiteOptions());
  blackWhiteOptions.setBinarizationMethod(method);
  m_colorParams.setBlackWhiteOptions(blackWhiteOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);

  emit reloadRequested();
}

void OptionsWidget::fillingColorChanged(int idx) {
  const FillingColor color = (FillingColor) fillingColorBox->itemData(idx).toInt();
  ColorCommonOptions colorCommonOptions(m_colorParams.colorCommonOptions());
  colorCommonOptions.setFillingColor(color);
  m_colorParams.setColorCommonOptions(colorCommonOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);

  emit reloadRequested();
}

void OptionsWidget::pictureShapeChanged(const int idx) {
  const auto shapeMode = static_cast<PictureShape>(pictureShapeSelector->itemData(idx).toInt());
  m_pictureShapeOptions.setPictureShape(shapeMode);
  m_settings->setPictureShapeOptions(m_pageId, m_pictureShapeOptions);

  pictureShapeSensitivityOptions->setVisible(shapeMode == RECTANGULAR_SHAPE);
  higherSearchSensitivityCB->setVisible(shapeMode != OFF_SHAPE);

  emit reloadRequested();
}

void OptionsWidget::pictureShapeSensitivityChanged(int value) {
  m_pictureShapeOptions.setSensitivity(value);
  m_settings->setPictureShapeOptions(m_pageId, m_pictureShapeOptions);

  m_delayedReloadRequest.start(750);
}

void OptionsWidget::higherSearchSensivityToggled(const bool checked) {
  m_pictureShapeOptions.setHigherSearchSensitivity(checked);
  m_settings->setPictureShapeOptions(m_pageId, m_pictureShapeOptions);

  emit reloadRequested();
}

void OptionsWidget::fillMarginsToggled(const bool checked) {
  ColorCommonOptions colorCommonOptions(m_colorParams.colorCommonOptions());
  colorCommonOptions.setFillMargins(checked);
  m_colorParams.setColorCommonOptions(colorCommonOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);
  emit reloadRequested();
}

void OptionsWidget::fillOffcutFromPaperToggled(bool checked) {
  auto common = m_colorParams.colorCommonOptions();
  common.setFillOffcutFromPaper(checked);
  m_colorParams.setColorCommonOptions(common);
  m_settings->setColorParams(m_pageId, m_colorParams);
  emit reloadRequested();
}

void OptionsWidget::fillOffcutToggled(const bool checked) {
  ColorCommonOptions colorCommonOptions(m_colorParams.colorCommonOptions());
  colorCommonOptions.setFillOffcut(checked);
  if (checked) {
    colorCommonOptions.setFillOutsidePageBox(false);
    fillOutsidePageBoxCB->blockSignals(true);
    fillOutsidePageBoxCB->setChecked(false);
    fillOutsidePageBoxCB->blockSignals(false);
  }
  m_colorParams.setColorCommonOptions(colorCommonOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);
  emit reloadRequested();
}

void OptionsWidget::fillOutsidePageBoxToggled(const bool checked) {
  ColorCommonOptions colorCommonOptions(m_colorParams.colorCommonOptions());
  colorCommonOptions.setFillOutsidePageBox(checked);
  if (checked) {
    colorCommonOptions.setFillOffcut(false);
    fillOffcutCB->blockSignals(true);
    fillOffcutCB->setChecked(false);
    fillOffcutCB->blockSignals(false);
  }
  m_colorParams.setColorCommonOptions(colorCommonOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);
  emit reloadRequested();
}

void OptionsWidget::equalizeIlluminationToggled(const bool checked) {
  BlackWhiteOptions blackWhiteOptions(m_colorParams.blackWhiteOptions());
  blackWhiteOptions.setNormalizeIllumination(checked);

  if (m_colorParams.colorMode() == MIXED) {
    if (!checked) {
      ColorCommonOptions colorCommonOptions(m_colorParams.colorCommonOptions());
      colorCommonOptions.setNormalizeIllumination(false);
      equalizeIlluminationColorCB->setChecked(false);
      m_colorParams.setColorCommonOptions(colorCommonOptions);
    }
    equalizeIlluminationColorCB->setEnabled(checked);
  }

  m_colorParams.setBlackWhiteOptions(blackWhiteOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);
  emit reloadRequested();
}

void OptionsWidget::equalizeIlluminationColorToggled(const bool checked) {
  ColorCommonOptions opt(m_colorParams.colorCommonOptions());
  opt.setNormalizeIllumination(checked);
  m_colorParams.setColorCommonOptions(opt);
  m_settings->setColorParams(m_pageId, m_colorParams);
  emit reloadRequested();
}


void OptionsWidget::binarizationSettingsChanged() {
  emit reloadRequested();
  emit invalidateThumbnail(m_pageId);
}

void OptionsWidget::dpiChanged(const std::set<PageId>& pages, const Dpi& dpi) {
  for (const PageId& pageId : pages) {
    Params params(m_settings->getParams(pageId));
    if (params.dewarpingOptions().dewarpingMode() == AUTO) {
      DewarpingOptions opt(params.dewarpingOptions());
      opt.setDewarpingMode(MANUAL);
      m_settings->setDewarpingOptions(pageId, opt);
    }
    m_settings->setDpi(pageId, dpi);
  }

  if (pages.size() > 1) {
    emit invalidateAllThumbnails();
  } else {
    for (const PageId& pageId : pages) {
      emit invalidateThumbnail(pageId);
    }
  }

  if (pages.find(m_pageId) != pages.end()) {
    m_outputDpi = dpi;
    updateDpiDisplay();
    emit reloadRequested();
  }
}

void OptionsWidget::applySplittingButtonClicked() {
  auto* dialog = new ApplyColorsDialog(this, m_pageId, m_pageSelectionAccessor);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(tr("Apply splitting settings"));
  connect(dialog, SIGNAL(accepted(const std::set<PageId>&)), this,
          SLOT(applySplittingOptionsConfirmed(const std::set<PageId>&)));
  dialog->show();
}

void OptionsWidget::applySplittingOptionsConfirmed(const std::set<PageId>& pages) {
  for (const PageId& pageId : pages) {
    m_settings->setSplittingOptions(pageId, m_splittingOptions);
  }

  if (pages.size() > 1) {
    emit invalidateAllThumbnails();
  } else {
    for (const PageId& pageId : pages) {
      emit invalidateThumbnail(pageId);
    }
  }

  if (pages.find(m_pageId) != pages.end()) {
    emit reloadRequested();
  }
}

void OptionsWidget::despeckleToggled(bool checked) {
  if (checked) {
    handleDespeckleLevelChange(0.1 * despeckleSlider->value());
  } else {
    handleDespeckleLevelChange(0);
  };

  despeckleSlider->setEnabled(checked);
}

void OptionsWidget::despeckleSliderReleased() {
  const double value = 0.1 * despeckleSlider->value();
  handleDespeckleLevelChange(value);
}

void OptionsWidget::despeckleSliderValueChanged(int value) {
  const double newValue = 0.1 * value;

  const QString tooltipText(QString::number(newValue));
  despeckleSlider->setToolTip(tooltipText);

  // Show the tooltip immediately.
  const QPoint center(despeckleSlider->rect().center());
  QPoint tooltipPos(despeckleSlider->mapFromGlobal(QCursor::pos()));
  tooltipPos.setY(center.y());
  tooltipPos.setX(qBound(0, tooltipPos.x(), despeckleSlider->width()));
  tooltipPos = despeckleSlider->mapToGlobal(tooltipPos);
  QToolTip::showText(tooltipPos, tooltipText, despeckleSlider);

  if (despeckleSlider->isSliderDown()) {
    return;
  }

  handleDespeckleLevelChange(newValue, true);
}

void OptionsWidget::handleDespeckleLevelChange(const double level, const bool delay) {
  m_despeckleLevel = level;
  m_settings->setDespeckleLevel(m_pageId, level);

  bool handled = false;
  emit despeckleLevelChanged(level, &handled);

  if (handled) {
    // This means we are on the "Despeckling" tab.
    emit invalidateThumbnail(m_pageId);
  } else {
    if (delay) {
      m_delayedReloadRequest.start(750);
    } else {
      emit reloadRequested();
    }
  }
}

void OptionsWidget::applyDespeckleButtonClicked() {
  auto* dialog = new ApplyColorsDialog(this, m_pageId, m_pageSelectionAccessor);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(tr("Apply despeckling level"));
  connect(dialog, SIGNAL(accepted(const std::set<PageId>&)), this,
          SLOT(applyDespeckleConfirmed(const std::set<PageId>&)));
  dialog->show();
}

void OptionsWidget::applyDespeckleConfirmed(const std::set<PageId>& pages) {
  for (const PageId& pageId : pages) {
    m_settings->setDespeckleLevel(pageId, m_despeckleLevel);
  }

  if (pages.size() > 1) {
    emit invalidateAllThumbnails();
  } else {
    for (const PageId& pageId : pages) {
      emit invalidateThumbnail(pageId);
    }
  }

  if (pages.find(m_pageId) != pages.end()) {
    emit reloadRequested();
  }
}

void OptionsWidget::dewarpingChanged(const std::set<PageId>& pages, const DewarpingOptions& opt) {
  for (const PageId& pageId : pages) {
    m_settings->setDewarpingOptions(pageId, opt);
  }

  if (pages.size() > 1) {
    emit invalidateAllThumbnails();
  } else {
    for (const PageId& pageId : pages) {
      emit invalidateThumbnail(pageId);
    }
  }

  if (pages.find(m_pageId) != pages.end()) {
    if (m_dewarpingOptions != opt) {
      m_dewarpingOptions = opt;


      // We also have to reload if we are currently on the "Fill zones" tab,
      // as it makes use of original <-> dewarped coordinate mapping,
      // which is too hard to update without reloading.  For consistency,
      // we reload not just on TAB_FILL_ZONES but on all tabs except TAB_DEWARPING.
      // PS: the static original <-> dewarped mappings are constructed
      // in Task::UiUpdater::updateUI().  Look for "new DewarpingPointMapper" there.
      // Always re-render, and stay on the current tab: on the Dewarping tab the grid
      // must follow the new mode at once (it used to change only after leaving the tab).
      updateDewarpingDisplay();
      emit reloadRequested();
    }
  }
}  // OptionsWidget::dewarpingChanged

void OptionsWidget::setDewarpingModeFromBar(const DewarpingMode mode) {
  DewarpingOptions options(m_dewarpingOptions);
  options.setDewarpingMode(mode);
  dewarpingChanged(std::set<PageId>{m_pageId}, options);
}

void OptionsWidget::setPostDeskewFromBar(const bool enabled) {
  DewarpingOptions options(m_dewarpingOptions);
  options.setPostDeskew(enabled);
  dewarpingChanged(std::set<PageId>{m_pageId}, options);
}

void OptionsWidget::setDepthFromBar(const int tenths) {
  m_depthPerception.setValue(0.1 * tenths);
  m_settings->setDepthPerception(m_pageId, m_depthPerception);
  {
    QSignalBlocker block(depthPerceptionSlider);
    depthPerceptionSlider->setValue(tenths);
  }
  // The grid follows at once; the page is re-rendered when the slider is let go.
  emit depthPerceptionChanged(m_depthPerception.value());
}

void OptionsWidget::commitDepthFromBar() {
  emit invalidateThumbnail(m_pageId);
  emit reloadRequested();
}

void OptionsWidget::resetDewarpingFromBar() {
  resetDewarping();
}

void OptionsWidget::showApplyDewarping() {
  changeDewarpingButton->click();
}

void OptionsWidget::resetDewarping() {
  // Back to no dewarping: forget the (possibly hand-edited) grid and the depth setting.
  m_settings->setDistortionModel(m_pageId, dewarping::DistortionModel());
  m_depthPerception = DepthPerception();
  m_settings->setDepthPerception(m_pageId, m_depthPerception);
  DewarpingOptions options(m_dewarpingOptions);
  options.setDewarpingMode(OFF);
  m_settings->setDewarpingOptions(m_pageId, options);
  m_dewarpingOptions = options;
  updateDewarpingDisplay();
  emit depthPerceptionChanged(m_depthPerception.value());
  emit invalidateThumbnail(m_pageId);
  emit reloadRequested();
}

void OptionsWidget::applyDepthPerceptionButtonClicked() {
  auto* dialog = new ApplyColorsDialog(this, m_pageId, m_pageSelectionAccessor);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(tr("Apply depth perception"));
  connect(dialog, SIGNAL(accepted(const std::set<PageId>&)), this,
          SLOT(applyDepthPerceptionConfirmed(const std::set<PageId>&)));
  dialog->show();
}

void OptionsWidget::applyDepthPerceptionConfirmed(const std::set<PageId>& pages) {
  for (const PageId& pageId : pages) {
    m_settings->setDepthPerception(pageId, m_depthPerception);
  }

  if (pages.size() > 1) {
    emit invalidateAllThumbnails();
  } else {
    for (const PageId& pageId : pages) {
      emit invalidateThumbnail(pageId);
    }
  }

  if (pages.find(m_pageId) != pages.end()) {
    emit reloadRequested();
  }
}

void OptionsWidget::depthPerceptionChangedSlot(int val) {
  m_depthPerception.setValue(0.1 * val);
  const QString tooltipText(QString::number(m_depthPerception.value()));
  depthPerceptionSlider->setToolTip(tooltipText);

  // Show the tooltip immediately.
  const QPoint center(depthPerceptionSlider->rect().center());
  QPoint tooltipPos(depthPerceptionSlider->mapFromGlobal(QCursor::pos()));
  tooltipPos.setY(center.y());
  tooltipPos.setX(qBound(0, tooltipPos.x(), depthPerceptionSlider->width()));
  tooltipPos = depthPerceptionSlider->mapToGlobal(tooltipPos);
  QToolTip::showText(tooltipPos, tooltipText, depthPerceptionSlider);

  m_settings->setDepthPerception(m_pageId, m_depthPerception);
  // Propagate the signal.
  emit depthPerceptionChanged(m_depthPerception.value());
}

void OptionsWidget::markOutputRefreshed(const PageId& pageId) {
  m_refreshedOutputs.insert(pageId);
}

void OptionsWidget::reloadIfNecessary() {
  // A background export leaves the stored output current, so the comparisons below see
  // nothing to do, but the views still show the page from before the edit.
  if (m_lastTab != TAB_FILL_ZONES && m_refreshedOutputs.erase(m_pageId)) {
    emit reloadRequested();
    return;
  }
  ZoneSet savedPictureZones;
  ZoneSet savedFillZones;
  DewarpingOptions savedDewarpingOptions;
  dewarping::DistortionModel savedDistortionModel;
  DepthPerception savedDepthPerception;
  double savedDespeckleLevel = 1.0;

  std::unique_ptr<OutputParams> outputParams(m_settings->getOutputParams(m_pageId));
  if (outputParams) {
    savedPictureZones = outputParams->pictureZones();
    savedFillZones = outputParams->fillZones();
    savedDewarpingOptions = outputParams->outputImageParams().dewarpingMode();
    savedDistortionModel = outputParams->outputImageParams().distortionModel();
    savedDepthPerception = outputParams->outputImageParams().depthPerception();
    savedDespeckleLevel = outputParams->outputImageParams().despeckleLevel();
  }

  if (!PictureZoneComparator::equal(savedPictureZones, m_settings->pictureZonesForPage(m_pageId))) {
    emit reloadRequested();
    return;
  } else if (!FillZoneComparator::equal(savedFillZones, m_settings->fillZonesForPage(m_pageId))) {
    emit reloadRequested();
    return;
  }

  const Params params(m_settings->getParams(m_pageId));

  if (savedDespeckleLevel != params.despeckleLevel()) {
    emit reloadRequested();
    return;
  }

  if ((savedDewarpingOptions.dewarpingMode() == OFF) && (params.dewarpingOptions().dewarpingMode() == OFF)) {
  } else if (savedDepthPerception.value() != params.depthPerception().value()) {
    emit reloadRequested();
    return;
  } else if ((savedDewarpingOptions.dewarpingMode() == AUTO) && (params.dewarpingOptions().dewarpingMode() == AUTO)) {
  } else if ((savedDewarpingOptions.dewarpingMode() == MARGINAL)
             && (params.dewarpingOptions().dewarpingMode() == MARGINAL)) {
  } else if (!savedDistortionModel.matches(params.distortionModel())) {
    emit reloadRequested();
    return;
  } else if ((savedDewarpingOptions.dewarpingMode() == OFF) != (params.dewarpingOptions().dewarpingMode() == OFF)) {
    emit reloadRequested();
    return;
  }
}  // OptionsWidget::reloadIfNecessary

void OptionsWidget::updateDpiDisplay() {
  if (m_outputDpiSelector) {
    QSignalBlocker block(m_outputDpiSelector);
    QSignalBlocker editBlock(m_outputDpiSelector->lineEdit());
    m_outputDpiSelector->setCurrentText(QString::number(std::max(m_outputDpi.horizontal(), m_outputDpi.vertical())));
    dpiLabel->setVisible(m_outputDpi.horizontal() != m_outputDpi.vertical());
  }

  if (m_outputDpi.horizontal() != m_outputDpi.vertical()) {
    dpiLabel->setText(QString::fromUtf8("%1 × %2").arg(m_outputDpi.horizontal()).arg(m_outputDpi.vertical()));
  } else {
    dpiLabel->setText(QString::number(m_outputDpi.horizontal()));
  }
}

void OptionsWidget::updateColorsDisplay() {
  const QSignalBlocker paperBlock1(paperRestorationCB), paperBlock2(paperInteriorCB), paperBlock3(paperMarginCombo),
      paperBlock4(paperToleranceSpin);
  colorModeSelector->blockSignals(true);

  const ColorMode colorMode = m_colorParams.colorMode();
  const int colorModeIdx = colorModeSelector->findData(colorMode);
  colorModeSelector->setCurrentIndex(colorModeIdx);

  bool thresholdOptionsVisible = false;
  bool pictureShapeVisible = false;
  bool splittingOptionsVisible = false;
  switch (colorMode) {
    case MIXED:
      pictureShapeVisible = true;
      splittingOptionsVisible = true;
      // fall through
    case BLACK_AND_WHITE:
      thresholdOptionsVisible = true;
      // fall through
    case COLOR_GRAYSCALE:
    case PAPER_GRAYSCALE:
      break;
  }

  showSection(commonOptions, true);
  setSectionAvailable(commonOptions, colorMode != PAPER_GRAYSCALE,
                      tr("Not used in color to grayscale mode: Paper cleanup replaces it."));
  ColorCommonOptions colorCommonOptions(m_colorParams.colorCommonOptions());
  BlackWhiteOptions blackWhiteOptions(m_colorParams.blackWhiteOptions());

  if (!blackWhiteOptions.normalizeIllumination() && colorMode == MIXED) {
    colorCommonOptions.setNormalizeIllumination(false);
  }
  m_colorParams.setColorCommonOptions(colorCommonOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);

  fillMarginsCB->setChecked(colorCommonOptions.fillMargins());
  fillMarginsCB->setVisible(true);
  fillOffcutCB->setChecked(colorCommonOptions.fillOffcut());
  fillOffcutCB->setVisible(true);
  fillOffcutFromPaperCB->setVisible(true);
  fillOffcutFromPaperCB->setChecked(colorCommonOptions.fillOffcutFromPaper());
  fillOffcutFromPaperCB->setEnabled(colorMode == COLOR_GRAYSCALE && colorCommonOptions.fillOffcut()
                                    && !colorCommonOptions.fillOutsidePageBox());
  {
    if (!fillOffcutFromPaperCB->property("baseToolTip").isValid())
      fillOffcutFromPaperCB->setProperty("baseToolTip", fillOffcutFromPaperCB->toolTip());
    const QString base = fillOffcutFromPaperCB->property("baseToolTip").toString();
    const QString why = fillOffcutFromPaperCB->isEnabled() ? QString()
                        : colorMode != COLOR_GRAYSCALE     ? tr("Available in color mode.")
                        : !colorCommonOptions.fillOffcut() ? tr("Turn on Fill offcut first.")
                                                           : tr("Not available while Fill outside page box is on.");
    fillOffcutFromPaperCB->setToolTip(why.isEmpty() ? base : why + QStringLiteral("\n\n") + base);
  }
  fillOutsidePageBoxCB->setChecked(colorCommonOptions.fillOutsidePageBox());
  fillOutsidePageBoxCB->setVisible(true);
  equalizeIlluminationCB->setChecked(blackWhiteOptions.normalizeIllumination());
  equalizeIlluminationCB->setVisible(thresholdOptionsVisible);
  equalizeIlluminationColorCB->setChecked(colorCommonOptions.normalizeIllumination());
  equalizeIlluminationColorCB->setVisible(colorMode == COLOR_GRAYSCALE || colorMode == MIXED);
  equalizeIlluminationColorCB->setEnabled(colorMode == COLOR_GRAYSCALE || blackWhiteOptions.normalizeIllumination());
  savitzkyGolaySmoothingCB->setChecked(blackWhiteOptions.isSavitzkyGolaySmoothingEnabled());
  savitzkyGolaySmoothingCB->setVisible(thresholdOptionsVisible);
  morphologicalSmoothingCB->setChecked(blackWhiteOptions.isMorphologicalSmoothingEnabled());
  morphologicalSmoothingCB->setVisible(thresholdOptionsVisible);

  showSection(modePanel, m_lastTab != TAB_DEWARPING);
  showSection(pictureShapeOptions, pictureShapeVisible);
  showSection(thresholdOptions, thresholdOptionsVisible);
  showSection(despecklePanel, thresholdOptionsVisible && m_lastTab != TAB_DEWARPING);

  showSection(splittingOptions, splittingOptionsVisible);
  splittingCB->setChecked(m_splittingOptions.isSplitOutput());
  switch (m_splittingOptions.getSplittingMode()) {
    case BLACK_AND_WHITE_FOREGROUND:
      bwForegroundRB->setChecked(true);
      break;
    case COLOR_FOREGROUND:
      colorForegroundRB->setChecked(true);
      break;
  }
  originalBackgroundCB->setChecked(m_splittingOptions.isOriginalBackgroundEnabled());
  colorForegroundRB->setEnabled(m_splittingOptions.isSplitOutput());
  bwForegroundRB->setEnabled(m_splittingOptions.isSplitOutput());
  originalBackgroundCB->setEnabled(m_splittingOptions.isSplitOutput()
                                   && (m_splittingOptions.getSplittingMode() == BLACK_AND_WHITE_FOREGROUND));

  thresholdMethodBox->setCurrentIndex((int) blackWhiteOptions.getBinarizationMethod());
  binarizationOptions->setCurrentIndex((int) blackWhiteOptions.getBinarizationMethod());

  showSection(fillingOptions, true);
  fillingColorBox->setEnabled(colorMode != BLACK_AND_WHITE);
  fillingColorBox->setCurrentIndex((int) colorCommonOptions.getFillingColor());

  colorSegmentationCB->setVisible(thresholdOptionsVisible);
  segmenterOptionsWidget->setVisible(thresholdOptionsVisible);
  segmenterOptionsWidget->setEnabled(blackWhiteOptions.getColorSegmenterOptions().isEnabled());
  if (thresholdOptionsVisible) {
    posterizeCB->setEnabled(blackWhiteOptions.getColorSegmenterOptions().isEnabled());
    posterizeOptionsWidget->setEnabled(blackWhiteOptions.getColorSegmenterOptions().isEnabled()
                                       && colorCommonOptions.getPosterizationOptions().isEnabled());
  } else {
    posterizeCB->setEnabled(true);
    posterizeOptionsWidget->setEnabled(colorCommonOptions.getPosterizationOptions().isEnabled());
  }
  wienerCoef->setValue(colorCommonOptions.wienerCoef());
  wienerWindowSize->setValue(colorCommonOptions.wienerWindowSize());
  colorSegmentationCB->setChecked(blackWhiteOptions.getColorSegmenterOptions().isEnabled());
  reduceNoiseSB->setValue(blackWhiteOptions.getColorSegmenterOptions().getNoiseReduction());
  redAdjustmentSB->setValue(blackWhiteOptions.getColorSegmenterOptions().getRedThresholdAdjustment());
  greenAdjustmentSB->setValue(blackWhiteOptions.getColorSegmenterOptions().getGreenThresholdAdjustment());
  blueAdjustmentSB->setValue(blackWhiteOptions.getColorSegmenterOptions().getBlueThresholdAdjustment());
  posterizeCB->setChecked(colorCommonOptions.getPosterizationOptions().isEnabled());
  posterizeLevelSB->setValue(colorCommonOptions.getPosterizationOptions().getLevel());
  posterizeNormalizationCB->setChecked(colorCommonOptions.getPosterizationOptions().isNormalizationEnabled());
  posterizeForceBwCB->setChecked(colorCommonOptions.getPosterizationOptions().isForceBlackAndWhite());

  m_textureWidget->setOptions(colorCommonOptions.paperTexture());
  {
    // Experimental: shown when turned on in Settings, or when this page already uses it.
    const auto& level = colorCommonOptions.levelPresets();
    m_levelPresetsWidget->setOptions(level);
    showSection(m_levelPresetsWidget, ApplicationSettings::getInstance().isLevelPresetsEnabled() || level.enabled);
    setSectionAvailable(m_levelPresetsWidget, colorMode == COLOR_GRAYSCALE || colorMode == MIXED,
                        tr("Available in color and mixed modes."));
  }
  const auto& paper = colorCommonOptions.paperRestoration();
  const bool restoring = colorMode == PAPER_GRAYSCALE && paper.enabled;
  showSection(m_textureWidget, true);
  setSectionAvailable(m_textureWidget, restoring,
                      tr("Available in Color to grayscale mode with Convert paper to grayscale turned on."));
  m_textureWidget->setAvailable(restoring);
  // These controls tune paper restoration, so they are off while it is off; their tooltip says how to turn it on.
  const QString restorationOff = tr("Turn on Convert paper to grayscale to use this.");
  for (QWidget* control : std::initializer_list<QWidget*>{m_toneSpin, m_whitePointSpin, paperInteriorCB,
                                                          paperMarginCombo, paperToleranceSpin})
    setDisabledReason(control, restorationOff);
  for (const char* name : {"grayscaleLighter", "grayscaleDarker"})
    setDisabledReason(findChild<QPushButton*>(name), restorationOff);
  {
    QSignalBlocker blocker(m_toneSpin);
    m_toneSpin->setValue(paper.tone);
  }
  m_toneSpin->setEnabled(restoring);
  {
    QSignalBlocker blocker(m_whitePointSpin);
    m_whitePointSpin->setValue(paper.whitePoint);
  }
  m_whitePointSpin->setEnabled(restoring);
  for (const char* name : {"grayscaleLighter", "grayscaleDarker"})
    findChild<QPushButton*>(name)->setEnabled(restoring);
  showSection(paperRestorationGroup, colorMode == PAPER_GRAYSCALE);
  showSection(colorOperationsOptions, colorMode != PAPER_GRAYSCALE);
  paperRestorationCB->setChecked(paper.enabled);
  paperInteriorCB->setChecked(paper.interior);
  paperInteriorCB->setEnabled(restoring);
  paperMarginCombo->setCurrentIndex(paper.margins);
  paperMarginCombo->setEnabled(restoring);
  paperToleranceSpin->setValue(paper.tolerance);
  paperToleranceSpin->setEnabled(restoring);
  if (restoring) {
    equalizeIlluminationColorCB->setEnabled(false);
    wienerCoef->setEnabled(false);
    wienerWindowSize->setEnabled(false);
    posterizeCB->setEnabled(false);
    posterizeOptionsWidget->setEnabled(false);
  } else {
    wienerCoef->setEnabled(true);
    wienerWindowSize->setEnabled(true);
  }

  if (pictureShapeVisible) {
    const int pictureShapeIdx = pictureShapeSelector->findData(m_pictureShapeOptions.getPictureShape());
    pictureShapeSelector->setCurrentIndex(pictureShapeIdx);
    pictureShapeSensitivitySB->setValue(m_pictureShapeOptions.getSensitivity());
    pictureShapeSensitivityOptions->setVisible(m_pictureShapeOptions.getPictureShape() == RECTANGULAR_SHAPE);
    higherSearchSensitivityCB->setChecked(m_pictureShapeOptions.isHigherSearchSensitivity());
    higherSearchSensitivityCB->setVisible(m_pictureShapeOptions.getPictureShape() != OFF_SHAPE);
  }

  if (thresholdOptionsVisible) {
    if (m_despeckleLevel != 0) {
      despeckleCB->setChecked(true);
      despeckleSlider->setValue(qRound(10 * m_despeckleLevel));
    } else {
      despeckleCB->setChecked(false);
    }
    despeckleSlider->setEnabled(m_despeckleLevel != 0);
    despeckleSlider->setToolTip(QString::number(0.1 * despeckleSlider->value()));

    for (int i = 0; i < binarizationOptions->count(); i++) {
      auto* widget = dynamic_cast<OptionsWidgetBinarization*>(binarizationOptions->widget(i));
      widget->updateUi(m_pageId);
    }
  }

  colorModeSelector->blockSignals(false);
}  // OptionsWidget::updateColorsDisplay

void OptionsWidget::updateDewarpingDisplay() {
  if (m_dewarpingModeSelector) {
    QSignalBlocker modeBlock(m_dewarpingModeSelector), postBlock(m_postDeskewCheck);
    m_dewarpingModeSelector->setCurrentIndex(m_dewarpingModeSelector->findData(m_dewarpingOptions.dewarpingMode()));
    m_postDeskewCheck->setChecked(m_dewarpingOptions.needPostDeskew());
  }
  // Dewarping and depth perception live on the Dewarping tab bar now.
  showSection(dewarpingPanel, false);
  showSection(depthPerceptionPanel, false);

  switch (m_dewarpingOptions.dewarpingMode()) {
    case OFF:
      dewarpingStatusLabel->setText(tr("Off"));
      break;
    case AUTO:
      dewarpingStatusLabel->setText(tr("Auto"));
      break;
    case MANUAL:
      dewarpingStatusLabel->setText(tr("Manual"));
      break;
    case MARGINAL:
      dewarpingStatusLabel->setText(tr("Marginal"));
      break;
  }

  if ((m_dewarpingOptions.dewarpingMode() == MANUAL) || (m_dewarpingOptions.dewarpingMode() == MARGINAL)) {
    QString dewarpingStatus = dewarpingStatusLabel->text();
    if (m_dewarpingOptions.needPostDeskew()) {
      const double deskewAngle = -std::round(m_dewarpingOptions.getPostDeskewAngle() * 100) / 100;
      dewarpingStatus += " (" + tr("deskew") + ": " + QString::number(deskewAngle) + QChar(0x00B0) + ")";
    } else {
      dewarpingStatus += " (" + tr("deskew disabled") + ")";
    }
    dewarpingStatusLabel->setText(dewarpingStatus);
  }

  depthPerceptionSlider->blockSignals(true);
  depthPerceptionSlider->setValue(qRound(m_depthPerception.value() * 10));
  depthPerceptionSlider->blockSignals(false);
}

void OptionsWidget::savitzkyGolaySmoothingToggled(bool checked) {
  BlackWhiteOptions opt(m_colorParams.blackWhiteOptions());
  opt.setSavitzkyGolaySmoothingEnabled(checked);
  m_colorParams.setBlackWhiteOptions(opt);
  m_settings->setColorParams(m_pageId, m_colorParams);
  emit reloadRequested();
}

void OptionsWidget::morphologicalSmoothingToggled(bool checked) {
  BlackWhiteOptions opt(m_colorParams.blackWhiteOptions());
  opt.setMorphologicalSmoothingEnabled(checked);
  m_colorParams.setBlackWhiteOptions(opt);
  m_settings->setColorParams(m_pageId, m_colorParams);
  emit reloadRequested();
}

void OptionsWidget::bwForegroundToggled(bool checked) {
  if (!checked) {
    return;
  }

  originalBackgroundCB->setEnabled(checked);

  m_splittingOptions.setSplittingMode(BLACK_AND_WHITE_FOREGROUND);
  m_settings->setSplittingOptions(m_pageId, m_splittingOptions);
  emit reloadRequested();
}

void OptionsWidget::colorForegroundToggled(bool checked) {
  if (!checked) {
    return;
  }

  originalBackgroundCB->setEnabled(!checked);

  m_splittingOptions.setSplittingMode(COLOR_FOREGROUND);
  m_settings->setSplittingOptions(m_pageId, m_splittingOptions);
  emit reloadRequested();
}

void OptionsWidget::splittingToggled(bool checked) {
  m_splittingOptions.setSplitOutput(checked);

  bwForegroundRB->setEnabled(checked);
  colorForegroundRB->setEnabled(checked);
  originalBackgroundCB->setEnabled(checked && bwForegroundRB->isChecked());

  m_settings->setSplittingOptions(m_pageId, m_splittingOptions);
  emit reloadRequested();
}

void OptionsWidget::originalBackgroundToggled(bool checked) {
  m_splittingOptions.setOriginalBackgroundEnabled(checked);

  m_settings->setSplittingOptions(m_pageId, m_splittingOptions);
  emit reloadRequested();
}

void OptionsWidget::wienerCoefChanged(double value) {
  ColorCommonOptions colorCommonOptions = m_colorParams.colorCommonOptions();
  colorCommonOptions.setWienerCoef(value);
  m_colorParams.setColorCommonOptions(colorCommonOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);

  m_delayedReloadRequest.start(750);
}

void OptionsWidget::wienerWindowSizeChanged(int value) {
  ColorCommonOptions colorCommonOptions = m_colorParams.colorCommonOptions();
  colorCommonOptions.setWienerWindowSize(value);
  m_colorParams.setColorCommonOptions(colorCommonOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);

  m_delayedReloadRequest.start(750);
}

void OptionsWidget::colorSegmentationToggled(bool checked) {
  BlackWhiteOptions blackWhiteOptions = m_colorParams.blackWhiteOptions();
  BlackWhiteOptions::ColorSegmenterOptions segmenterOptions = blackWhiteOptions.getColorSegmenterOptions();
  segmenterOptions.setEnabled(checked);
  blackWhiteOptions.setColorSegmenterOptions(segmenterOptions);
  m_colorParams.setBlackWhiteOptions(blackWhiteOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);

  segmenterOptionsWidget->setEnabled(checked);
  if ((m_colorParams.colorMode() == BLACK_AND_WHITE) || (m_colorParams.colorMode() == MIXED)) {
    posterizeCB->setEnabled(checked);
    posterizeOptionsWidget->setEnabled(checked && posterizeCB->isChecked());
  }

  emit reloadRequested();
}

void OptionsWidget::reduceNoiseChanged(int value) {
  BlackWhiteOptions blackWhiteOptions = m_colorParams.blackWhiteOptions();
  BlackWhiteOptions::ColorSegmenterOptions segmenterOptions = blackWhiteOptions.getColorSegmenterOptions();
  segmenterOptions.setNoiseReduction(value);
  blackWhiteOptions.setColorSegmenterOptions(segmenterOptions);
  m_colorParams.setBlackWhiteOptions(blackWhiteOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);

  m_delayedReloadRequest.start(750);
}

void OptionsWidget::redAdjustmentChanged(int value) {
  BlackWhiteOptions blackWhiteOptions = m_colorParams.blackWhiteOptions();
  BlackWhiteOptions::ColorSegmenterOptions segmenterOptions = blackWhiteOptions.getColorSegmenterOptions();
  segmenterOptions.setRedThresholdAdjustment(value);
  blackWhiteOptions.setColorSegmenterOptions(segmenterOptions);
  m_colorParams.setBlackWhiteOptions(blackWhiteOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);

  m_delayedReloadRequest.start(750);
}

void OptionsWidget::greenAdjustmentChanged(int value) {
  BlackWhiteOptions blackWhiteOptions = m_colorParams.blackWhiteOptions();
  BlackWhiteOptions::ColorSegmenterOptions segmenterOptions = blackWhiteOptions.getColorSegmenterOptions();
  segmenterOptions.setGreenThresholdAdjustment(value);
  blackWhiteOptions.setColorSegmenterOptions(segmenterOptions);
  m_colorParams.setBlackWhiteOptions(blackWhiteOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);

  m_delayedReloadRequest.start(750);
}

void OptionsWidget::blueAdjustmentChanged(int value) {
  BlackWhiteOptions blackWhiteOptions = m_colorParams.blackWhiteOptions();
  BlackWhiteOptions::ColorSegmenterOptions segmenterOptions = blackWhiteOptions.getColorSegmenterOptions();
  segmenterOptions.setBlueThresholdAdjustment(value);
  blackWhiteOptions.setColorSegmenterOptions(segmenterOptions);
  m_colorParams.setBlackWhiteOptions(blackWhiteOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);

  m_delayedReloadRequest.start(750);
}

void OptionsWidget::posterizeToggled(bool checked) {
  ColorCommonOptions colorCommonOptions = m_colorParams.colorCommonOptions();
  ColorCommonOptions::PosterizationOptions posterizationOptions = colorCommonOptions.getPosterizationOptions();
  posterizationOptions.setEnabled(checked);
  colorCommonOptions.setPosterizationOptions(posterizationOptions);
  m_colorParams.setColorCommonOptions(colorCommonOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);

  posterizeOptionsWidget->setEnabled(checked);

  emit reloadRequested();
}

void OptionsWidget::posterizeLevelChanged(int value) {
  ColorCommonOptions colorCommonOptions = m_colorParams.colorCommonOptions();
  ColorCommonOptions::PosterizationOptions posterizationOptions = colorCommonOptions.getPosterizationOptions();
  posterizationOptions.setLevel(value);
  colorCommonOptions.setPosterizationOptions(posterizationOptions);
  m_colorParams.setColorCommonOptions(colorCommonOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);

  m_delayedReloadRequest.start(750);
}

void OptionsWidget::posterizeNormalizationToggled(bool checked) {
  ColorCommonOptions colorCommonOptions = m_colorParams.colorCommonOptions();
  ColorCommonOptions::PosterizationOptions posterizationOptions = colorCommonOptions.getPosterizationOptions();
  posterizationOptions.setNormalizationEnabled(checked);
  colorCommonOptions.setPosterizationOptions(posterizationOptions);
  m_colorParams.setColorCommonOptions(colorCommonOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);

  emit reloadRequested();
}

void OptionsWidget::posterizeForceBwToggled(bool checked) {
  ColorCommonOptions colorCommonOptions = m_colorParams.colorCommonOptions();
  ColorCommonOptions::PosterizationOptions posterizationOptions = colorCommonOptions.getPosterizationOptions();
  posterizationOptions.setForceBlackAndWhite(checked);
  colorCommonOptions.setPosterizationOptions(posterizationOptions);
  m_colorParams.setColorCommonOptions(colorCommonOptions);
  m_settings->setColorParams(m_pageId, m_colorParams);

  emit reloadRequested();
}

void OptionsWidget::updateBinarizationOptionsDisplay(int idx) {
  for (int i = 0; i < binarizationOptions->count(); i++) {
    QWidget* currentWidget = binarizationOptions->widget(i);
    currentWidget->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    currentWidget->resize(0, 0);

    disconnect(currentWidget, SIGNAL(stateChanged()), this, SLOT(binarizationSettingsChanged()));
  }

  QWidget* widget = binarizationOptions->widget(idx);
  widget->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
  widget->adjustSize();
  binarizationOptions->adjustSize();

  connect(widget, SIGNAL(stateChanged()), this, SLOT(binarizationSettingsChanged()));
}

void OptionsWidget::addOptionsWidgetBinarization(OptionsWidgetBinarization* widget) {
  widget->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
  binarizationOptions->addWidget(widget);
}

void OptionsWidget::sendReloadRequested() {
  emit reloadRequested();
}

#define CONNECT(...) m_connectionManager.addConnection(connect(__VA_ARGS__))

void OptionsWidget::setupUiConnections() {
  CONNECT(paperRestorationCB, SIGNAL(clicked(bool)), this, SLOT(paperRestorationChanged()));
  CONNECT(paperInteriorCB, SIGNAL(clicked(bool)), this, SLOT(paperRestorationChanged()));
  CONNECT(paperMarginCombo, SIGNAL(currentIndexChanged(int)), this, SLOT(paperRestorationChanged()));
  CONNECT(paperToleranceSpin, SIGNAL(valueChanged(double)), this, SLOT(paperRestorationChanged()));
  CONNECT(colorModeSelector, SIGNAL(currentIndexChanged(int)), this, SLOT(colorModeChanged(int)));
  CONNECT(thresholdMethodBox, SIGNAL(currentIndexChanged(int)), this, SLOT(thresholdMethodChanged(int)));
  CONNECT(fillingColorBox, SIGNAL(currentIndexChanged(int)), this, SLOT(fillingColorChanged(int)));
  CONNECT(pictureShapeSelector, SIGNAL(currentIndexChanged(int)), this, SLOT(pictureShapeChanged(int)));
  CONNECT(pictureShapeSensitivitySB, SIGNAL(valueChanged(int)), this, SLOT(pictureShapeSensitivityChanged(int)));
  CONNECT(higherSearchSensitivityCB, SIGNAL(clicked(bool)), this, SLOT(higherSearchSensivityToggled(bool)));

  CONNECT(wienerCoef, SIGNAL(valueChanged(double)), this, SLOT(wienerCoefChanged(double)));
  CONNECT(wienerWindowSize, SIGNAL(valueChanged(int)), this, SLOT(wienerWindowSizeChanged(int)));
  CONNECT(colorSegmentationCB, SIGNAL(clicked(bool)), this, SLOT(colorSegmentationToggled(bool)));
  CONNECT(reduceNoiseSB, SIGNAL(valueChanged(int)), this, SLOT(reduceNoiseChanged(int)));
  CONNECT(redAdjustmentSB, SIGNAL(valueChanged(int)), this, SLOT(redAdjustmentChanged(int)));
  CONNECT(greenAdjustmentSB, SIGNAL(valueChanged(int)), this, SLOT(greenAdjustmentChanged(int)));
  CONNECT(blueAdjustmentSB, SIGNAL(valueChanged(int)), this, SLOT(blueAdjustmentChanged(int)));
  CONNECT(posterizeCB, SIGNAL(clicked(bool)), this, SLOT(posterizeToggled(bool)));
  CONNECT(posterizeLevelSB, SIGNAL(valueChanged(int)), this, SLOT(posterizeLevelChanged(int)));
  CONNECT(posterizeNormalizationCB, SIGNAL(clicked(bool)), this, SLOT(posterizeNormalizationToggled(bool)));
  CONNECT(posterizeForceBwCB, SIGNAL(clicked(bool)), this, SLOT(posterizeForceBwToggled(bool)));

  CONNECT(fillMarginsCB, SIGNAL(clicked(bool)), this, SLOT(fillMarginsToggled(bool)));
  CONNECT(fillOffcutFromPaperCB, SIGNAL(clicked(bool)), this, SLOT(fillOffcutFromPaperToggled(bool)));
  CONNECT(fillOffcutCB, SIGNAL(clicked(bool)), this, SLOT(fillOffcutToggled(bool)));
  CONNECT(fillOutsidePageBoxCB, SIGNAL(clicked(bool)), this, SLOT(fillOutsidePageBoxToggled(bool)));
  CONNECT(equalizeIlluminationCB, SIGNAL(clicked(bool)), this, SLOT(equalizeIlluminationToggled(bool)));
  CONNECT(equalizeIlluminationColorCB, SIGNAL(clicked(bool)), this, SLOT(equalizeIlluminationColorToggled(bool)));
  CONNECT(savitzkyGolaySmoothingCB, SIGNAL(clicked(bool)), this, SLOT(savitzkyGolaySmoothingToggled(bool)));
  CONNECT(morphologicalSmoothingCB, SIGNAL(clicked(bool)), this, SLOT(morphologicalSmoothingToggled(bool)));
  CONNECT(splittingCB, SIGNAL(clicked(bool)), this, SLOT(splittingToggled(bool)));
  CONNECT(bwForegroundRB, SIGNAL(clicked(bool)), this, SLOT(bwForegroundToggled(bool)));
  CONNECT(colorForegroundRB, SIGNAL(clicked(bool)), this, SLOT(colorForegroundToggled(bool)));
  CONNECT(originalBackgroundCB, SIGNAL(clicked(bool)), this, SLOT(originalBackgroundToggled(bool)));
  // applyColorsButton, changeDpiButton and changeDewarpingButton are connected once in the section
  // layout (configureOutputSections). This function runs again after every options refresh, so
  // connecting their old handlers here opened a second Apply To window.

  CONNECT(applySplittingButton, SIGNAL(clicked()), this, SLOT(applySplittingButtonClicked()));

  CONNECT(applyDepthPerceptionButton, SIGNAL(clicked()), this, SLOT(applyDepthPerceptionButtonClicked()));

  CONNECT(despeckleCB, SIGNAL(clicked(bool)), this, SLOT(despeckleToggled(bool)));
  CONNECT(despeckleSlider, SIGNAL(sliderReleased()), this, SLOT(despeckleSliderReleased()));
  CONNECT(despeckleSlider, SIGNAL(valueChanged(int)), this, SLOT(despeckleSliderValueChanged(int)));
  CONNECT(applyDespeckleButton, SIGNAL(clicked()), this, SLOT(applyDespeckleButtonClicked()));
  CONNECT(depthPerceptionSlider, SIGNAL(valueChanged(int)), this, SLOT(depthPerceptionChangedSlot(int)));
  CONNECT(&m_delayedReloadRequest, SIGNAL(timeout()), this, SLOT(sendReloadRequested()));

  CONNECT(blackOnWhiteCB, SIGNAL(clicked(bool)), this, SLOT(blackOnWhiteToggled(bool)));
  CONNECT(applyProcessingOptionsButton, SIGNAL(clicked()), this, SLOT(applyProcessingParamsClicked()));
}

#undef CONNECT

ImageViewTab OptionsWidget::lastTab() const {
  return m_lastTab;
}

const DepthPerception& OptionsWidget::depthPerception() const {
  return m_depthPerception;
}

void OptionsWidget::blackOnWhiteToggled(bool value) {
  // The box reads "White on black" (1.0.93): checked means not black on white.
  value = !value;
  m_settings->setBlackOnWhite(m_pageId, value);
  OutputProcessingParams processingParams = m_settings->getOutputProcessingParams(m_pageId);
  processingParams.setBlackOnWhiteSetManually(true);
  m_settings->setOutputProcessingParams(m_pageId, processingParams);

  emit reloadRequested();
}

void OptionsWidget::applyProcessingParamsClicked() {
  auto* dialog = new ApplyColorsDialog(this, m_pageId, m_pageSelectionAccessor);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(tr("Apply processing settings"));
  connect(dialog, SIGNAL(accepted(const std::set<PageId>&)), this,
          SLOT(applyProcessingParamsConfirmed(const std::set<PageId>&)));
  dialog->show();
}

void OptionsWidget::applyProcessingParamsConfirmed(const std::set<PageId>& pages) {
  for (const PageId& pageId : pages) {
    m_settings->setBlackOnWhite(pageId, m_settings->getParams(m_pageId).isBlackOnWhite());
    OutputProcessingParams processingParams = m_settings->getOutputProcessingParams(pageId);
    processingParams.setBlackOnWhiteSetManually(true);
    m_settings->setOutputProcessingParams(pageId, processingParams);
  }

  if (pages.size() > 1) {
    emit invalidateAllThumbnails();
  } else {
    for (const PageId& pageId : pages) {
      emit invalidateThumbnail(pageId);
    }
  }

  if (pages.find(m_pageId) != pages.end()) {
    emit reloadRequested();
  }
}

void OptionsWidget::updateProcessingDisplay() {
  blackOnWhiteCB->setChecked(!m_settings->getParams(m_pageId).isBlackOnWhite());
}

void OptionsWidget::showSection(QWidget* body, bool visible) {
  if (m_sections.contains(body))
    m_sections[body]->setVisible(visible);
  else
    body->setVisible(visible);
}
void OptionsWidget::setSectionAvailable(CollapsibleGroupBox* body, bool available, const QString& reason) {
  // Collapse while still enabled so the header and body settle before greying out.
  if (!available)
    body->setCollapsed(true);
  body->setEnabled(available);
  // While unavailable, the reason is added to the widget's own tooltip.
  auto explain = [&](QWidget* w) {
    if (!w->property("baseToolTip").isValid())
      w->setProperty("baseToolTip", w->toolTip());
    const QString base = w->property("baseToolTip").toString();
    w->setToolTip(available || reason.isEmpty() ? base
                                                : (base.isEmpty() ? reason : base + QStringLiteral("\n") + reason));
  };
  if (m_sections.contains(body)) {
    m_sections[body]->setEnabled(available);
    explain(m_sections[body]);
  }
  explain(body);
}
void OptionsWidget::applySection(ApplyScope scope, const QString& title) {
  auto* dialog = new ApplyColorsDialog(this, m_pageId, m_pageSelectionAccessor);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(tr("Apply %1 settings").arg(title));
  const auto source = m_colorParams;
  const auto picture = m_pictureShapeOptions;
  connect(dialog, &ApplyColorsDialog::accepted, this, [this, scope, source, picture](const std::set<PageId>& pages) {
    if (scope == ApplyScope::Mode && source.colorMode() == PAPER_GRAYSCALE && !confirmTextureConversion(pages))
      return;
    bool reload = false;
    for (const auto& id : pages) {
      auto old = m_settings->getParams(id).colorParams();
      auto changed = scopedColorParams(old, source, scope);
      m_settings->setColorParams(id, changed);
      if (scope == ApplyScope::Picture)
        m_settings->setPictureShapeOptions(id, picture);
      emit invalidateThumbnail(id);
      reload |= id == m_pageId;
    }
    if (reload) {
      preUpdateUI(m_pageId);
      emit reloadRequested();
    }
  });
  dialog->show();
}
bool OptionsWidget::confirmTextureConversion(const std::set<PageId>& pages) {
  bool found = false;
  for (const auto& page : pages)
    if (m_settings->hasTexturedFillZones(page)) {
      found = true;
      break;
    }
  if (!found)
    return true;
  QMessageBox question(QMessageBox::Question, tr("Convert textured fills"),
                       tr("These pages contain textured fills. Convert them to white fills and continue? Zone shapes "
                          "and positions will be kept. Saved fill presets will remain unchanged."),
                       QMessageBox::Cancel, this);
  auto* convert = question.addButton(tr("Convert and continue"), QMessageBox::AcceptRole);
  question.setDefaultButton(QMessageBox::Cancel);
  question.exec();
  if (question.clickedButton() != convert)
    return false;
  for (const auto& page : pages)
    if (m_settings->convertTexturedFillZonesToWhite(page))
      emit invalidateThumbnail(page);
  return true;
}
void OptionsWidget::configureOutputSections() {
  commonOptions->setTitle(tr("Image preparation"));
  auto* fillLayout = qobject_cast<QVBoxLayout*>(fillingOptions->layout());
  int at = 0;
  for (auto* control : {fillOffcutCB, fillOffcutFromPaperCB, fillOutsidePageBoxCB, fillMarginsCB}) {
    control->setParent(fillingOptions);
    fillLayout->insertWidget(at++, control);
  }
  m_outputDpiSelector = new QComboBox(dpiPanel);
  m_outputDpiSelector->setObjectName("outputDpiSelector");
  m_outputDpiSelector->setEditable(true);
  m_outputDpiSelector->addItems({"300", "400", "600", "1200"});
  m_outputDpiSelector->setValidator(new QIntValidator(72, 1200, m_outputDpiSelector));
  m_outputDpiSelector->setMinimumContentsLength(5);
  m_outputDpiSelector->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  m_outputDpiSelector->setMinimumWidth(90);
  m_outputDpiSelector->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
  qobject_cast<QVBoxLayout*>(dpiPanel->layout())->addWidget(m_outputDpiSelector, 0, Qt::AlignHCenter);
  auto dpiEdited = [this] {
    bool ok = false;
    const int value = m_outputDpiSelector->currentText().toInt(&ok);
    if (ok && value >= 72 && value <= 1200) {
      if (m_outputDpi != Dpi(value, value))
        dpiChanged(std::set<PageId>{m_pageId}, Dpi(value, value));
    } else
      updateDpiDisplay();
  };
  connect(m_outputDpiSelector, qOverload<int>(&QComboBox::activated), this, [dpiEdited](int) { dpiEdited(); });
  connect(m_outputDpiSelector->lineEdit(), &QLineEdit::editingFinished, this, dpiEdited);
  disconnect(changeDpiButton, nullptr, this, nullptr);
  connect(changeDpiButton, &QPushButton::clicked, this, [this] {
    auto* dialog = new ApplyColorsDialog(this, m_pageId, m_pageSelectionAccessor);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(tr("Apply output resolution"));
    const auto dpi = m_outputDpi;
    connect(dialog, &ApplyColorsDialog::accepted, this,
            [this, dpi](const std::set<PageId>& pages) { dpiChanged(pages, dpi); });
    dialog->show();
  });
  m_dewarpingModeSelector = new QComboBox(dewarpingPanel);
  m_dewarpingModeSelector->setObjectName("dewarpingModeSelector");
  m_dewarpingModeSelector->addItem(tr("Off"), OFF);
  m_dewarpingModeSelector->addItem(tr("Auto (experimental)"), AUTO);
  m_dewarpingModeSelector->addItem(tr("Marginal (experimental)"), MARGINAL);
  m_dewarpingModeSelector->addItem(tr("Manual"), MANUAL);
  dewarpingPanel->layout()->addWidget(m_dewarpingModeSelector);
  m_postDeskewCheck = new QCheckBox(tr("Post deskew"), dewarpingPanel);
  m_postDeskewCheck->setObjectName("postDeskewCheck");
  dewarpingPanel->layout()->addWidget(m_postDeskewCheck);
  dewarpingStatusLabel->hide();
  auto* resetDewarping = new QPushButton(tr("Reset dewarping"), dewarpingPanel);
  resetDewarping->setObjectName("resetDewarpingButton");
  resetDewarping->setToolTip(
      tr("Turn dewarping off for this page and forget its grid and depth perception. Choose Auto again for a freshly "
         "detected grid."));
  dewarpingPanel->layout()->addWidget(resetDewarping);
  connect(resetDewarping, &QPushButton::clicked, this, &OptionsWidget::resetDewarping);
  auto dewarpingEdited = [this] {
    auto options = m_dewarpingOptions;
    options.setDewarpingMode(static_cast<DewarpingMode>(m_dewarpingModeSelector->currentData().toInt()));
    options.setPostDeskew(m_postDeskewCheck->isChecked());
    dewarpingChanged(std::set<PageId>{m_pageId}, options);
  };
  connect(m_dewarpingModeSelector, qOverload<int>(&QComboBox::activated), this,
          [dewarpingEdited](int) { dewarpingEdited(); });
  connect(m_postDeskewCheck, &QCheckBox::clicked, this, [dewarpingEdited](bool) { dewarpingEdited(); });
  disconnect(changeDewarpingButton, nullptr, this, nullptr);
  connect(changeDewarpingButton, &QPushButton::clicked, this, [this] {
    auto* dialog = new ApplyColorsDialog(this, m_pageId, m_pageSelectionAccessor);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(tr("Apply dewarping settings"));
    const auto source = m_dewarpingOptions;
    connect(dialog, &ApplyColorsDialog::accepted, this, [this, source](const std::set<PageId>& pages) {
      for (const auto& id : pages) {
        auto options = m_settings->getParams(id).dewarpingOptions();
        options.setDewarpingMode(source.dewarpingMode());
        options.setPostDeskew(source.needPostDeskew());
        dewarpingChanged(std::set<PageId>{id}, options);
      }
    });
    dialog->show();
  });
  auto* root = qobject_cast<QVBoxLayout*>(layout());
  auto add = [&](CollapsibleGroupBox* group, QPushButton* action) {
    auto* shell = outputSectionHeader(group, action, this);
    m_sections.insert(group, shell);
    root->addWidget(shell);
  };
  auto scoped = [&](CollapsibleGroupBox* group, ApplyScope scope) {
    const auto title = group->title();
    auto* action = new QPushButton(this);
    action->setObjectName(group->objectName() + "Apply");
    connect(action, &QPushButton::clicked, this, [this, scope, title] { applySection(scope, title); });
    add(group, action);
  };
  // Detach nested sections before moving the Mode group to the root.
  for (auto* group : {paperRestorationGroup, commonOptions, fillingOptions, thresholdOptions, colorOperationsOptions,
                      pictureShapeOptions})
    group->setParent(this);
  m_textureWidget->setParent(this);
  root->removeWidget(modePanel);
  root->removeWidget(dpiPanel);
  root->removeWidget(splittingOptions);
  root->removeWidget(despecklePanel);
  root->removeWidget(processingOptionsPanel);
  root->removeWidget(dewarpingPanel);
  root->removeWidget(depthPerceptionPanel);
  // Keep the vertical spacer after all sections.
  while (auto* item = root->takeAt(0))
    delete item;
  applyColorsButton->hide();
  applyColorsButton->setParent(this);
  auto* paperApply = findChild<QPushButton*>("applyPaperConversionButton");
  paperApply->hide();
  paperApply->setParent(this);
  disconnect(paperApply, nullptr, this, nullptr);
  connect(paperApply, &QPushButton::clicked, this, [this] { applySection(ApplyScope::Paper, tr("Paper cleanup")); });
  disconnect(applyColorsButton, nullptr, this, nullptr);
  connect(applyColorsButton, &QPushButton::clicked, this, [this] { applySection(ApplyScope::Filling, tr("Filling")); });
  for (auto* action : m_textureWidget->findChildren<QPushButton*>(QString(), Qt::FindDirectChildrenOnly)) {
    action->hide();
    action->setParent(this);
  }
  scoped(modePanel, ApplyScope::Mode);
  add(paperRestorationGroup, paperApply);
  scoped(m_textureWidget, ApplyScope::Background);
  add(fillingOptions, applyColorsButton);
  scoped(commonOptions, ApplyScope::Preparation);
  scoped(thresholdOptions, ApplyScope::Threshold);
  scoped(colorOperationsOptions, ApplyScope::Color);
  scoped(m_levelPresetsWidget, ApplyScope::Levels);
  scoped(pictureShapeOptions, ApplyScope::Picture);
  add(splittingOptions, applySplittingButton);
  add(despecklePanel, applyDespeckleButton);
  add(processingOptionsPanel, applyProcessingOptionsButton);
  add(dewarpingPanel, changeDewarpingButton);
  add(depthPerceptionPanel, applyDepthPerceptionButton);
  add(dpiPanel, changeDpiButton);
  root->addStretch(1);              // all spare height goes below the last section, never between closed ones
  installTabOrderByPosition(this);  // (1.0.93) Tab follows the screen, also after sections move, open or close
}
}  // namespace output
