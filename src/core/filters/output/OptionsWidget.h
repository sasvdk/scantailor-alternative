// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_OUTPUT_OPTIONSWIDGET_H_
#define SCANTAILOR_OUTPUT_OPTIONSWIDGET_H_

#include <core/ConnectionManager.h>

#include <QtCore/QObjectCleanupHandler>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtWidgets/QStackedLayout>
#include <list>
#include <memory>
#include <set>

#include "ColorParams.h"
#include "OutputApplyScope.h"
#include <QHash>
#include "DepthPerception.h"
#include "DewarpingOptions.h"
#include "Dpi.h"
#include "FilterOptionsWidget.h"
#include "ImageViewTab.h"
#include "OptionsWidgetBinarization.h"
#include "OutputProcessingParams.h"
#include "PageId.h"
#include "PageSelectionAccessor.h"
#include "Params.h"
#include "ui_OptionsWidget.h"

namespace dewarping {
class DistortionModel;
}

namespace output {
class PaperTextureWidget;
class LevelPresetsWidget;
class Settings;

class OptionsWidget : public FilterOptionsWidget, private Ui::OptionsWidget {
  Q_OBJECT
 public:
  OptionsWidget(std::shared_ptr<Settings> settings, const PageSelectionAccessor& pageSelectionAccessor);

  ~OptionsWidget() override;

  void preUpdateUI(const PageId& pageId);

  void postUpdateUI();

  // The page's output was rewritten in the background while its views stayed as they were;
  // the next switch to a tab other than Fill Zones reloads them.
  void markOutputRefreshed(const PageId& pageId);
  Q_INVOKABLE void adjustGrayscaleTone(int delta);

  ImageViewTab lastTab() const;

  // Chooses the tab the next page shows, without reloading anything (for a stage that is not on
  // screen); the tab bar of the shown Output view does this with tabChanged().
  void setLastTab(ImageViewTab tab) { m_lastTab = tab; }

  const DepthPerception& depthPerception() const;

  // The Dewarping tab bar drives these (the side panel no longer shows Dewarping).
  void setDewarpingModeFromBar(DewarpingMode mode);
  void setPostDeskewFromBar(bool enabled);
  void setDepthFromBar(int tenths);
  void commitDepthFromBar();
  void resetDewarpingFromBar();
  void showApplyDewarping();
  bool dewarpResultView() const { return m_dewarpResultView; }
  void setDewarpResultView(bool result) { m_dewarpResultView = result; }

 signals:

  void despeckleLevelChanged(double level, bool* handled);

  void depthPerceptionChanged(double val);
  void grayscaleToneRequested(const PageId& page, int tone, int whitePoint, bool* handled);
  // Fill zones of this page were edited in the Fill Zones tab; its exported output is stale.
  void fillZonesEdited(const PageId& page);

 public slots:

  void tabChanged(ImageViewTab tab);

  void distortionModelChanged(const dewarping::DistortionModel& model);

 private slots:

  void applySplittingButtonClicked();

  void dpiChanged(const std::set<PageId>& pages, const Dpi& dpi);

  void applySplittingOptionsConfirmed(const std::set<PageId>& pages);

  void colorModeChanged(int idx);

  void paperRestorationChanged();

  void blackOnWhiteToggled(bool value);

  void applyProcessingParamsClicked();

  void applyProcessingParamsConfirmed(const std::set<PageId>& pages);

  void thresholdMethodChanged(int idx);

  void fillingColorChanged(int idx);

  void pictureShapeChanged(int idx);

  void pictureShapeSensitivityChanged(int value);

  void higherSearchSensivityToggled(bool checked);

  void wienerCoefChanged(double value);

  void wienerWindowSizeChanged(int value);

  void colorSegmentationToggled(bool checked);

  void reduceNoiseChanged(int value);

  void redAdjustmentChanged(int value);

  void greenAdjustmentChanged(int value);

  void blueAdjustmentChanged(int value);

  void posterizeToggled(bool checked);

  void posterizeLevelChanged(int value);

  void posterizeNormalizationToggled(bool checked);

  void posterizeForceBwToggled(bool checked);

  void fillMarginsToggled(bool checked);

  void fillOffcutToggled(bool checked);
  void fillOffcutFromPaperToggled(bool checked);

  void fillOutsidePageBoxToggled(bool checked);

  void equalizeIlluminationToggled(bool checked);

  void equalizeIlluminationColorToggled(bool checked);

  void savitzkyGolaySmoothingToggled(bool checked);

  void morphologicalSmoothingToggled(bool checked);

  void splittingToggled(bool checked);

  void bwForegroundToggled(bool checked);

  void colorForegroundToggled(bool checked);

  void originalBackgroundToggled(bool checked);

  void binarizationSettingsChanged();

  void despeckleToggled(bool checked);

  void despeckleSliderReleased();

  void despeckleSliderValueChanged(int value);

  void applyDespeckleButtonClicked();

  void applyDespeckleConfirmed(const std::set<PageId>& pages);

  void dewarpingChanged(const std::set<PageId>& pages, const DewarpingOptions& opt);

  void resetDewarping();

  void applyDepthPerceptionButtonClicked();

  void applyDepthPerceptionConfirmed(const std::set<PageId>& pages);

  void depthPerceptionChangedSlot(int val);

  void updateBinarizationOptionsDisplay(int idx);

  void sendReloadRequested();

 private:
  bool m_dewarpResultView = false;
  void configureOutputSections();
  bool confirmTextureConversion(const std::set<PageId>& pages);
  void applySection(ApplyScope scope, const QString& title);
  void showSection(QWidget* body, bool visible);
  // reason: shown as the header tooltip while the section is unavailable.
  void setSectionAvailable(CollapsibleGroupBox* body, bool available, const QString& reason = QString());
  QHash<QWidget*, QWidget*> m_sections;
  void handleDespeckleLevelChange(double level, bool delay = false);

  void reloadIfNecessary();

  void updateDpiDisplay();

  void updateColorsDisplay();

  void updateDewarpingDisplay();

  void updateProcessingDisplay();

  void addOptionsWidgetBinarization(OptionsWidgetBinarization* widget);

  void setupUiConnections();

  QComboBox* m_outputDpiSelector = nullptr;
  QComboBox* m_dewarpingModeSelector = nullptr;
  QCheckBox* m_postDeskewCheck = nullptr;
  QSpinBox* m_toneSpin = nullptr;
  QSpinBox* m_whitePointSpin = nullptr;
  PaperTextureWidget* m_textureWidget;
  void textureChanged();
  LevelPresetsWidget* m_levelPresetsWidget = nullptr;
  void levelPresetsChanged();
  void applyPaperConversion();
  std::shared_ptr<Settings> m_settings;
  PageSelectionAccessor m_pageSelectionAccessor;
  PageId m_pageId;
  Dpi m_outputDpi;
  ColorParams m_colorParams;
  SplittingOptions m_splittingOptions;
  PictureShapeOptions m_pictureShapeOptions;
  DepthPerception m_depthPerception;
  DewarpingOptions m_dewarpingOptions;
  double m_despeckleLevel;
  ImageViewTab m_lastTab;
  std::set<PageId> m_refreshedOutputs;
  QTimer m_delayedReloadRequest;

  ConnectionManager m_connectionManager;
};
}  // namespace output
#endif  // ifndef SCANTAILOR_OUTPUT_OPTIONSWIDGET_H_
