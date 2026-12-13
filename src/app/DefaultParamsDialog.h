// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_APP_DEFAULTPARAMSDIALOG_H_
#define SCANTAILOR_APP_DEFAULTPARAMSDIALOG_H_

#include <core/ConnectionManager.h>

#include <QButtonGroup>
#include <QWidget>
#include <list>
#include <set>
#include <unordered_map>

#include "DefaultParams.h"
#include "DefaultParamsProfileManager.h"
#include "OrthogonalRotation.h"
#include "ui_DefaultParamsDialog.h"

namespace output {
class PaperTextureWidget;
}

class DefaultParamsDialog : public QDialog, private Ui::DefaultParamsDialog {
  Q_OBJECT
 public:
  // Check programs reach private state only through this class (DefaultParamsDialogTestAccess.h).
  class TestAccess;

  explicit DefaultParamsDialog(QWidget* parent = nullptr, const QString& profileDirectory = QString());

  ~DefaultParamsDialog() override = default;

 protected:
  void showEvent(QShowEvent* event) override;

 private slots:

  void rotateLeft();

  void rotateRight();

  void resetRotation();

  void layoutModeChanged(int idx);

  void deskewModeChanged(bool autoMode);

  void pageDetectAutoToggled();

  void pageDetectManualToggled();

  void pageDetectDisableToggled();

  void autoMarginsToggled(bool checked);

  void alignmentModeChanged(int);

  void alignWithOthersToggled(bool);

  void topBottomLinkClicked();

  void leftRightLinkClicked();

  void horMarginsChanged(double val);

  void vertMarginsChanged(double val);

  void colorModeChanged(int idx);

  void paperRestorationToggled(bool checked);

  void thresholdMethodChanged(int idx);

  void pictureShapeChanged(int idx);

  void equalizeIlluminationToggled(bool checked);

  void splittingToggled(bool checked);

  void bwForegroundToggled(bool checked);

  void colorForegroundToggled(bool checked);

  void thresholdSliderValueChanged(int value);

  void colorSegmentationToggled(bool checked);

  void posterizeToggled(bool checked);

  void setLighterThreshold();

  void setDarkerThreshold();

  void setNeutralThreshold();

  void dpiSelectionChanged(int index);

  void dpiEditTextChanged(const QString& text);

  void depthPerceptionChangedSlot(int val);

  void despeckleToggled(bool checked);

  void despeckleSliderValueChanged(int value);

  void profileChanged(int index);

  void profileSavePressed();

  void profileDeletePressed();

  void commitChanges();

 private:
  void updateFixOrientationDisplay(const DefaultParams::FixOrientationParams& params);

  void updatePageSplitDisplay(const DefaultParams::PageSplitParams& params);

  void updateDeskewDisplay(const DefaultParams::DeskewParams& params);

  void updateSelectContentDisplay(const DefaultParams::SelectContentParams& params);

  void updatePageLayoutDisplay(const DefaultParams::PageLayoutParams& params);

  void updateOutputDisplay(const DefaultParams::OutputParams& params);

  void updateUnits(Units units);

  // UI-028 (1.0.67): Units is a combo; changing it converts the length fields.
  QComboBox* m_unitsCombo = nullptr;
  void unitsChosen(Units units);
  void alignTabContents();

  void setupUiConnections();

  void setRotation(const OrthogonalRotation& rotation);

  void setRotationPixmap();

  void updateAlignmentButtonsEnabled();

  void updateAutoModeButtons();

  void updateAlignmentModeEnabled();

  QToolButton* getCheckedAlignmentButton() const;

  void setLinkButtonLinked(QToolButton* button, bool linked);

  void loadParams(const DefaultParams& params);

  std::unique_ptr<DefaultParams> buildParams() const;

  bool isProfileNameReserved(const QString& name);

  void setTabWidgetsEnabled(bool enabled);

  void setupIcons();

  // Widens the dialog by what the visible tab's scroll areas lack horizontally, but not beyond \p maxWidth. The initial
  // width suits Segoe UI; a wider font would otherwise show a horizontal scroll bar at the initial size.
  void widenToAvoidHorizontalScrolling(int maxWidth);

  void widenToFitScreen();

  bool m_widthFitted = false;
  QSpinBox* m_toneSpin = nullptr;
  QSpinBox* m_whitePointSpin = nullptr;
  output::PaperTextureWidget* m_textureWidget;
  QIcon m_chainIcon;
  QIcon m_brokenChainIcon;
  bool m_leftRightLinkEnabled;
  bool m_topBottomLinkEnabled;
  OrthogonalRotation m_orthogonalRotation;
  std::unordered_map<QToolButton*, page_layout::Alignment> m_alignmentByButton;
  QButtonGroup* m_alignmentButtonGroup;
  DefaultParamsProfileManager m_profileManager;
  int m_customDpiItemIdx;
  QString m_customDpiValue;
  int m_customProfileItemIdx;
  Units m_currentUnits;
  std::set<QString> m_reservedProfileNames;

  ConnectionManager m_connectionManager;
};


#endif  // SCANTAILOR_APP_DEFAULTPARAMSDIALOG_H_
