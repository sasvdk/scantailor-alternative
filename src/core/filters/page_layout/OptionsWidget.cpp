// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "OptionsWidget.h"
#include "TabOrder.h"

#include <ColorSchemeManager.h>
#include <UnitsProvider.h>
#include <core/IconProvider.h>

#include <QIntValidator>
#include <QLineEdit>
#include <QSettings>
#include <utility>

#include "../../Utils.h"
#include "ApplyDialog.h"
#include "ApplyMarginsDialog.h"
#include "PageSequence.h"
#include "PageView.h"
#include "ProjectPages.h"
#include "Settings.h"
#include "../output/OutputSectionHeader.h"
#include "../output/PanelInputLock.h"
#include <core/DefaultParams.h>
#include <core/DefaultParamsProvider.h>
#include <UnitsConverter.h>
#include <QAction>

using namespace core;

namespace page_layout {
OptionsWidget::OptionsWidget(std::shared_ptr<Settings> settings,
                             std::shared_ptr<ProjectPages> pages,
                             const PageSelectionAccessor& pageSelectionAccessor)
    : m_settings(std::move(settings)),
      m_pages(std::move(pages)),
      m_pageSelectionAccessor(pageSelectionAccessor),
      m_leftRightLinked(true),
      m_topBottomLinked(true),
      m_connectionManager(std::bind(&OptionsWidget::setupUiConnections, this)),
      m_sourceDpiFocusWidget(nullptr) {
  {
    QSettings appSettings;
    m_leftRightLinked = appSettings.value("margins/leftRightLinked", true).toBool();
    m_topBottomLinked = appSettings.value("margins/topBottomLinked", true).toBool();
  }

  setupUi(this);
  installTabOrderByPosition(this);  // (1.0.93) Tab follows the layout: Apply to... and Fix DPI... in their drawn places; each chain button right after the field beside it
  setupIcons();
  setupSourceDpiControls();
  // Sections in the same style as Output (1.0.60). Fix DPI… stays inside Margins.
  convertToSection(marginsGroup, applyMarginsBtn);
  convertToSection(alignmentGroup, applyAlignmentBtn);
  convertToSection(groupBox, nullptr);
  // Alt turns each Apply to… into Reset for its own section (1.0.75).
  installAltReset(applyMarginsBtn, [this] { resetMarginsToDefaults(); });
  installAltReset(applyAlignmentBtn, [this] { resetAlignmentToDefaults(); });
  // Triple-click in a margin field sets it to 0 (1.0.75); a linked field follows, as when typing.
  for (QDoubleSpinBox* box : {topMarginSpinBox, bottomMarginSpinBox, leftMarginSpinBox, rightMarginSpinBox}) {
    output_section::installTripleClick(box, [box] {
      if (!box->isEnabled()) return;
      box->setValue(0.0);
      box->selectAll();
    }, tr("Triple-click to set to 0."));
  }
  {
    // DPI and Fix DPI… share one centred row (1.0.61): the dropdown is only as wide as its
    // longest entry, and the row Fix DPI… sat in (it held Apply to… before 1.0.60) goes away.
    sourceDpiCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    sourceDpiCombo->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    QLayout* holderParent = nullptr;
    if (QLayout* holder = output_section::layoutHolding(marginsGroup->layout(), fixDpiBtn, &holderParent)) {
      holder->removeWidget(fixDpiBtn);
      if (holderParent && output_section::onlySpacers(holder)) {
        const int i = holderParent->indexOf(holder);
        if (i >= 0) delete holderParent->takeAt(i);
      }
    }
    fixDpiBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);  // its normal size: the text is never cut
    sourceDpiLayout->insertWidget(sourceDpiLayout->indexOf(sourceDpiCombo) + 1, fixDpiBtn);
  }

  updateLinkDisplay(topBottomLink, m_topBottomLinked);
  updateLinkDisplay(leftRightLink, m_leftRightLinked);
  updateAlignmentButtonsEnabled();

  Utils::mapSetValue(m_alignmentByButton, alignTopLeftBtn, Alignment(Alignment::TOP, Alignment::LEFT));
  Utils::mapSetValue(m_alignmentByButton, alignTopBtn, Alignment(Alignment::TOP, Alignment::HCENTER));
  Utils::mapSetValue(m_alignmentByButton, alignTopRightBtn, Alignment(Alignment::TOP, Alignment::RIGHT));
  Utils::mapSetValue(m_alignmentByButton, alignLeftBtn, Alignment(Alignment::VCENTER, Alignment::LEFT));
  Utils::mapSetValue(m_alignmentByButton, alignCenterBtn, Alignment(Alignment::VCENTER, Alignment::HCENTER));
  Utils::mapSetValue(m_alignmentByButton, alignRightBtn, Alignment(Alignment::VCENTER, Alignment::RIGHT));
  Utils::mapSetValue(m_alignmentByButton, alignBottomLeftBtn, Alignment(Alignment::BOTTOM, Alignment::LEFT));
  Utils::mapSetValue(m_alignmentByButton, alignBottomBtn, Alignment(Alignment::BOTTOM, Alignment::HCENTER));
  Utils::mapSetValue(m_alignmentByButton, alignBottomRightBtn, Alignment(Alignment::BOTTOM, Alignment::RIGHT));

  m_alignmentButtonGroup = new QButtonGroup(this);
  for (const auto& buttonAndAlignment : m_alignmentByButton) {
    m_alignmentButtonGroup->addButton(buttonAndAlignment.first);
  }

  setupUiConnections();
}

OptionsWidget::~OptionsWidget() = default;

namespace {
// One input lock per panel (1.0.91), made on first use.
PanelInputLock* inputLock(QObject* panel) {
  if (auto* found = panel->findChild<QObject*>(QStringLiteral("panelInputLock"), Qt::FindDirectChildrenOnly)) return static_cast<PanelInputLock*>(found);
  auto* lock = new PanelInputLock(panel);
  lock->setObjectName(QStringLiteral("panelInputLock"));
  return lock;
}
}  // namespace

void OptionsWidget::preUpdateUI(const PageInfo& pageInfo, const Margins& marginsMm, const Alignment& alignment) {
  commitSourceDpiIfValid();
  m_sourceDpiFocusWidget = isSourceDpiFieldFocused() ? focusWidget() : nullptr;

  auto block = m_connectionManager.getScopedBlock();

  m_pageId = pageInfo.id();
  m_dpi = pageInfo.metadata().dpi();
  m_sourceImagePixelSize = pageInfo.metadata().size();
  m_marginsMM = marginsMm;
  m_alignment = alignment;

  showAlignment(alignment);

  autoMargins->setChecked(m_settings->isPageAutoMarginsEnabled(m_pageId));
  updateMarginsControlsEnabled();

  m_leftRightLinked = m_leftRightLinked && (marginsMm.left() == marginsMm.right());
  m_topBottomLinked = m_topBottomLinked && (marginsMm.top() == marginsMm.bottom());
  updateLinkDisplay(topBottomLink, m_topBottomLinked);
  updateLinkDisplay(leftRightLink, m_leftRightLinked);

  // Looks final at once; input waits for processing (1.0.91).
  inputLock(this)->lock({marginsGroup, alignmentGroup});
  updateSourceDpiDisplay();  // was filled only after processing ("Custom" first)

  onUnitsChanged(UnitsProvider::getInstance().getUnits());
}  // OptionsWidget::preUpdateUI

void OptionsWidget::showAlignment(const Alignment& alignment) {
  for (const auto& [button, btnAlignment] : m_alignmentByButton) {
    if (alignment.isAutoVertical()) {
      if ((btnAlignment.vertical() == Alignment::VCENTER) && (btnAlignment.horizontal() == alignment.horizontal())) {
        button->setChecked(true);
        break;
      }
    } else if (alignment.isAutoHorizontal()) {
      if ((btnAlignment.horizontal() == Alignment::HCENTER) && (btnAlignment.vertical() == alignment.vertical())) {
        button->setChecked(true);
        break;
      }
    } else if (btnAlignment.horizontal()==alignment.horizontal() && btnAlignment.vertical()==alignment.vertical()) {
      button->setChecked(true);
      break;
    }
  }

  alignWithOthersCB->setChecked(!alignment.isNull());
  freezeAggregateHardSizeCb->setChecked(m_settings->isAggregateHardSizeFrozen());

  if (alignment.horizontal() == Alignment::HAUTO) {
    hAlignmentModeCB->setCurrentIndex(0);
  } else if (alignment.horizontal() == Alignment::HORIGINAL) {
    hAlignmentModeCB->setCurrentIndex(2);
  } else {
    hAlignmentModeCB->setCurrentIndex(1);
  }
  if (alignment.vertical() == Alignment::VAUTO) {
    vAlignmentModeCB->setCurrentIndex(0);
  } else if (alignment.vertical() == Alignment::VORIGINAL) {
    vAlignmentModeCB->setCurrentIndex(2);
  } else {
    vAlignmentModeCB->setCurrentIndex(1);
  }

  updateAlignmentModeEnabled();
  updateAutoModeButtons();
}

void OptionsWidget::postUpdateUI() {
  auto block = m_connectionManager.getScopedBlock();

  inputLock(this)->unlock();
  marginsGroup->setEnabled(true);
  alignmentGroup->setEnabled(true);

  m_marginsMM = m_settings->getHardMarginsMM(m_pageId);
  updateMarginsDisplay();
  updateSourceDpiDisplay();

  if (m_sourceDpiFocusWidget) {
    m_sourceDpiFocusWidget->setFocus(Qt::OtherFocusReason);
    m_sourceDpiFocusWidget = nullptr;
  }
}

void OptionsWidget::marginsSetExternally(const Margins& marginsMm) {
  m_marginsMM = marginsMm;

  if (autoMargins->isChecked()) {
    autoMargins->setChecked(false);
    m_settings->setPageAutoMarginsEnabled(m_pageId, false);
    updateMarginsControlsEnabled();
  }

  updateMarginsDisplay();
}

void OptionsWidget::onUnitsChanged(Units units) {
  auto block = m_connectionManager.getScopedBlock();

  int decimals;
  double step;
  switch (units) {
    case PIXELS:
    case MILLIMETRES:
      decimals = 1;
      step = 1.0;
      break;
    default:
      decimals = 2;
      step = 0.01;
      break;
  }

  topMarginSpinBox->setDecimals(decimals);
  topMarginSpinBox->setSingleStep(step);
  bottomMarginSpinBox->setDecimals(decimals);
  bottomMarginSpinBox->setSingleStep(step);
  leftMarginSpinBox->setDecimals(decimals);
  leftMarginSpinBox->setSingleStep(step);
  rightMarginSpinBox->setDecimals(decimals);
  rightMarginSpinBox->setSingleStep(step);
  // No unit in the fields (the status bar shows it); keep them just wide enough for the value.
  for (QDoubleSpinBox* box : {topMarginSpinBox, bottomMarginSpinBox, leftMarginSpinBox, rightMarginSpinBox}) {
    box->setSuffix(QString());
    box->setFixedWidth(box->fontMetrics().horizontalAdvance(QStringLiteral("88,88")) + 34);  // compact: margins are small values
  }

  updateMarginsDisplay();
}

void OptionsWidget::horMarginsChanged(const double val) {
  if (m_leftRightLinked) {
    auto block = m_connectionManager.getScopedBlock();
    leftMarginSpinBox->setValue(val);
    rightMarginSpinBox->setValue(val);
  }

  double dummy;
  double leftMarginSpinBoxValue = leftMarginSpinBox->value();
  double rightMarginSpinBoxValue = rightMarginSpinBox->value();
  UnitsProvider::getInstance().convertTo(leftMarginSpinBoxValue, dummy, MILLIMETRES, m_dpi);
  UnitsProvider::getInstance().convertTo(rightMarginSpinBoxValue, dummy, MILLIMETRES, m_dpi);

  m_marginsMM.setLeft(leftMarginSpinBoxValue);
  m_marginsMM.setRight(rightMarginSpinBoxValue);

  emit marginsSetLocally(m_marginsMM);
}

void OptionsWidget::vertMarginsChanged(const double val) {
  if (m_topBottomLinked) {
    auto block = m_connectionManager.getScopedBlock();
    topMarginSpinBox->setValue(val);
    bottomMarginSpinBox->setValue(val);
  }

  double dummy;
  double topMarginSpinBoxValue = topMarginSpinBox->value();
  double bottomMarginSpinBoxValue = bottomMarginSpinBox->value();
  UnitsProvider::getInstance().convertTo(dummy, topMarginSpinBoxValue, MILLIMETRES, m_dpi);
  UnitsProvider::getInstance().convertTo(dummy, bottomMarginSpinBoxValue, MILLIMETRES, m_dpi);

  m_marginsMM.setTop(topMarginSpinBoxValue);
  m_marginsMM.setBottom(bottomMarginSpinBoxValue);

  emit marginsSetLocally(m_marginsMM);
}

void OptionsWidget::topBottomLinkClicked() {
  m_topBottomLinked = !m_topBottomLinked;
  QSettings().setValue("margins/topBottomLinked", m_topBottomLinked);
  updateLinkDisplay(topBottomLink, m_topBottomLinked);
  topBottomLinkToggled(m_topBottomLinked);
}

void OptionsWidget::leftRightLinkClicked() {
  m_leftRightLinked = !m_leftRightLinked;
  QSettings().setValue("margins/leftRightLinked", m_leftRightLinked);
  updateLinkDisplay(leftRightLink, m_leftRightLinked);
  leftRightLinkToggled(m_leftRightLinked);
}

void OptionsWidget::alignWithOthersToggled() {
  m_alignment.setNull(!alignWithOthersCB->isChecked());

  updateAlignmentModeEnabled();
  emit alignmentChanged(m_alignment);
}

void OptionsWidget::autoMarginsToggled(bool checked) {
  m_settings->setPageAutoMarginsEnabled(m_pageId, checked);
  updateMarginsControlsEnabled();

  emit reloadRequested();
}

void OptionsWidget::horizontalAlignmentModeChanged(int idx) {
  switch (idx) {
    case 0:
      m_alignment.setHorizontal(Alignment::HAUTO);
      updateAutoModeButtons();
      break;
    case 1:
      m_alignment.setHorizontal(m_alignmentByButton.at(getCheckedAlignmentButton()).horizontal());
      break;
    case 2:
      m_alignment.setHorizontal(Alignment::HORIGINAL);
      updateAutoModeButtons();
      break;
    default:
      break;
  }

  updateAlignmentButtonsEnabled();
  emit alignmentChanged(m_alignment);
}

void OptionsWidget::verticalAlignmentModeChanged(int idx) {
  switch (idx) {
    case 0:
      m_alignment.setVertical(Alignment::VAUTO);
      updateAutoModeButtons();
      break;
    case 1:
      m_alignment.setVertical(m_alignmentByButton.at(getCheckedAlignmentButton()).vertical());
      break;
    case 2:
      m_alignment.setVertical(Alignment::VORIGINAL);
      updateAutoModeButtons();
      break;
    default:
      break;
  }

  updateAlignmentButtonsEnabled();
  emit alignmentChanged(m_alignment);
}

void OptionsWidget::alignmentButtonClicked() {
  auto* const button = dynamic_cast<QToolButton*>(sender());
  assert(button);

  const Alignment& alignment = m_alignmentByButton.at(button);

  if (m_alignment.isAutoVertical()) {
    m_alignment.setHorizontal(alignment.horizontal());
  } else if (m_alignment.isAutoHorizontal()) {
    m_alignment.setVertical(alignment.vertical());
  } else {
    const bool reference=m_alignment.useForSize();m_alignment = alignment;m_alignment.setUseForSize(reference);
  }

  emit alignmentChanged(m_alignment);
}

// Reset (Alt+click on Apply to…, 1.0.75): this page's section goes back to Settings → Default
// parameters, then the view is fitted like Ctrl+0.
void OptionsWidget::resetMarginsToDefaults() {
  const DefaultParams& defaults = DefaultParamsProvider::getInstance().getParams();
  const DefaultParams::PageLayoutParams& layout = defaults.getPageLayoutParams();
  Margins marginsMm = layout.getHardMargins();
  {
    double left = marginsMm.left(), top = marginsMm.top(), right = marginsMm.right(), bottom = marginsMm.bottom();
    const UnitsConverter converter(m_dpi);
    converter.convert(left, top, defaults.getUnits(), MILLIMETRES);
    converter.convert(right, bottom, defaults.getUnits(), MILLIMETRES);
    marginsMm = Margins(left, top, right, bottom);
  }
  if (layout.isAutoMargins()) {
    autoMargins->setChecked(true);  // recalculates the margins
  } else {
    {
      auto block = m_connectionManager.getScopedBlock();
      autoMargins->setChecked(false);
    }
    m_settings->setPageAutoMarginsEnabled(m_pageId, false);
    updateMarginsControlsEnabled();
    const bool topBottom = m_topBottomLinked, leftRight = m_leftRightLinked;
    m_marginsMM = marginsMm;
    updateMarginsDisplay();
    if (topBottom != m_topBottomLinked) emit topBottomLinkToggled(m_topBottomLinked);
    if (leftRight != m_leftRightLinked) emit leftRightLinkToggled(m_leftRightLinked);
    emit marginsSetLocally(m_marginsMM);
  }
  fitPage();
}

void OptionsWidget::resetAlignmentToDefaults() {
  Alignment alignment = DefaultParamsProvider::getInstance().getParams().getPageLayoutParams().getAlignment();
  alignment.setUseForSize(m_alignment.useForSize());  // whether the page sets the common size is kept
  m_alignment = alignment;
  {
    auto block = m_connectionManager.getScopedBlock();
    showAlignment(alignment);
  }
  updateAlignmentButtonsEnabled();
  emit alignmentChanged(m_alignment);
  fitPage();
}

void OptionsWidget::fitPage() {
  if (QWidget* top = window()) {
    if (auto* fit = top->findChild<QAction*>(QStringLiteral("actionFitPage"))) fit->trigger();
  }
}

void OptionsWidget::showApplyMarginsDialog() {
  auto* dialog = new ApplyMarginsDialog(this, m_pageId, m_pageSelectionAccessor);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(tr("Apply Margins"));
  connect(dialog, SIGNAL(accepted(const std::set<PageId>&, bool, bool, bool, bool)), this,
          SLOT(applyMargins(const std::set<PageId>&, bool, bool, bool, bool)));
  dialog->show();
}

void OptionsWidget::showApplyAlignmentDialog() {
  auto* dialog = new ApplyDialog(this, m_pageId, m_pageSelectionAccessor);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(tr("Apply alignment"));
  connect(dialog, SIGNAL(accepted(const std::set<PageId>&)), this, SLOT(applyAlignment(const std::set<PageId>&)));
  dialog->show();
}

void OptionsWidget::applyMargins(const std::set<PageId>& pages,
                                 bool applyLeft,
                                 bool applyRight,
                                 bool applyTop,
                                 bool applyBottom) {
  if (pages.empty()) {
    return;
  }

  const bool autoMarginsEnabled = m_settings->isPageAutoMarginsEnabled(m_pageId);
  for (const PageId& pageId : pages) {
    m_settings->setPageAutoMarginsEnabled(pageId, autoMarginsEnabled);
    if (autoMarginsEnabled) {
      m_settings->invalidateContentSize(pageId);
    } else {
      Margins target = m_settings->getHardMarginsMM(pageId);
      if (applyLeft) {
        target.setLeft(m_marginsMM.left());
      }
      if (applyRight) {
        target.setRight(m_marginsMM.right());
      }
      if (applyTop) {
        target.setTop(m_marginsMM.top());
      }
      if (applyBottom) {
        target.setBottom(m_marginsMM.bottom());
      }
      m_settings->setHardMarginsMM(pageId, target);
    }
  }

  emit aggregateHardSizeChanged();
  emit invalidateAllThumbnails();
}

void OptionsWidget::applyAlignment(const std::set<PageId>& pages) {
  if (pages.empty()) {
    return;
  }

  for (const PageId& pageId : pages) {
    if (pageId == m_pageId) {
      continue;
    }

    auto target=m_alignment;target.setUseForSize(m_settings->getPageAlignment(pageId).useForSize());m_settings->setPageAlignment(pageId, target);
  }

  emit invalidateAllThumbnails();
}

void OptionsWidget::freezeAggregateHardSizeToggled(const bool checked) {
  m_settings->setAggregateHardSizeFrozen(checked);
  emit aggregateHardSizeChanged();
}

void OptionsWidget::updateMarginsDisplay() {
  auto block = m_connectionManager.getScopedBlock();

  double topMarginValue = m_marginsMM.top();
  double bottomMarginValue = m_marginsMM.bottom();
  double leftMarginValue = m_marginsMM.left();
  double rightMarginValue = m_marginsMM.right();
  UnitsProvider::getInstance().convertFrom(leftMarginValue, topMarginValue, MILLIMETRES, m_dpi);
  UnitsProvider::getInstance().convertFrom(rightMarginValue, bottomMarginValue, MILLIMETRES, m_dpi);

  topMarginSpinBox->setValue(topMarginValue);
  bottomMarginSpinBox->setValue(bottomMarginValue);
  leftMarginSpinBox->setValue(leftMarginValue);
  rightMarginSpinBox->setValue(rightMarginValue);

  m_leftRightLinked = m_leftRightLinked && (leftMarginSpinBox->value() == rightMarginSpinBox->value());
  m_topBottomLinked = m_topBottomLinked && (topMarginSpinBox->value() == bottomMarginSpinBox->value());
  updateLinkDisplay(topBottomLink, m_topBottomLinked);
  updateLinkDisplay(leftRightLink, m_leftRightLinked);
}

void OptionsWidget::updateLinkDisplay(QToolButton* button, const bool linked) {
  button->setIcon(linked ? m_chainIcon : m_brokenChainIcon);
}

void OptionsWidget::updateAlignmentButtonsEnabled() {
  bool enableHorizontalButtons = !m_alignment.isAutoHorizontal() ? alignWithOthersCB->isChecked() : false;
  bool enableVerticalButtons = !m_alignment.isAutoVertical() ? alignWithOthersCB->isChecked() : false;

  alignTopLeftBtn->setEnabled(enableHorizontalButtons && enableVerticalButtons);
  alignTopBtn->setEnabled(enableVerticalButtons);
  alignTopRightBtn->setEnabled(enableHorizontalButtons && enableVerticalButtons);
  alignLeftBtn->setEnabled(enableHorizontalButtons);
  alignCenterBtn->setEnabled(enableHorizontalButtons || enableVerticalButtons);
  alignRightBtn->setEnabled(enableHorizontalButtons);
  alignBottomLeftBtn->setEnabled(enableHorizontalButtons && enableVerticalButtons);
  alignBottomBtn->setEnabled(enableVerticalButtons);
  alignBottomRightBtn->setEnabled(enableHorizontalButtons && enableVerticalButtons);
}

void OptionsWidget::updateMarginsControlsEnabled() {
  const bool enabled = !m_settings->isPageAutoMarginsEnabled(m_pageId);

  topMarginSpinBox->setEnabled(enabled);
  bottomMarginSpinBox->setEnabled(enabled);
  leftMarginSpinBox->setEnabled(enabled);
  rightMarginSpinBox->setEnabled(enabled);
  topBottomLink->setEnabled(enabled);
  leftRightLink->setEnabled(enabled);
}

#define CONNECT(...) m_connectionManager.addConnection(connect(__VA_ARGS__))

void OptionsWidget::setupUiConnections() {
  CONNECT(topMarginSpinBox, SIGNAL(valueChanged(double)), this, SLOT(vertMarginsChanged(double)));
  CONNECT(bottomMarginSpinBox, SIGNAL(valueChanged(double)), this, SLOT(vertMarginsChanged(double)));
  CONNECT(leftMarginSpinBox, SIGNAL(valueChanged(double)), this, SLOT(horMarginsChanged(double)));
  CONNECT(rightMarginSpinBox, SIGNAL(valueChanged(double)), this, SLOT(horMarginsChanged(double)));
  CONNECT(autoMargins, SIGNAL(toggled(bool)), this, SLOT(autoMarginsToggled(bool)));
  CONNECT(hAlignmentModeCB, SIGNAL(currentIndexChanged(int)), this, SLOT(horizontalAlignmentModeChanged(int)));
  CONNECT(vAlignmentModeCB, SIGNAL(currentIndexChanged(int)), this, SLOT(verticalAlignmentModeChanged(int)));
  CONNECT(topBottomLink, SIGNAL(clicked()), this, SLOT(topBottomLinkClicked()));
  CONNECT(leftRightLink, SIGNAL(clicked()), this, SLOT(leftRightLinkClicked()));
  CONNECT(applyMarginsBtn, SIGNAL(clicked()), this, SLOT(showApplyMarginsDialog()));
  CONNECT(fixDpiBtn, SIGNAL(clicked()), this, SLOT(onFixDpiClicked()));
  CONNECT(sourceDpiCombo, SIGNAL(activated(int)), this, SLOT(sourceDpiComboActivated(int)));
  CONNECT(sourceXDpi, SIGNAL(editingFinished()), this, SLOT(sourceDpiEditingFinished()));
  CONNECT(sourceYDpi, SIGNAL(editingFinished()), this, SLOT(sourceDpiEditingFinished()));
  CONNECT(alignWithOthersCB, SIGNAL(toggled(bool)), this, SLOT(alignWithOthersToggled()));
  CONNECT(applyAlignmentBtn, SIGNAL(clicked()), this, SLOT(showApplyAlignmentDialog()));
  CONNECT(freezeAggregateHardSizeCb, SIGNAL(clicked(bool)), this, SLOT(freezeAggregateHardSizeToggled(bool)));
  for (const auto& kv : m_alignmentByButton) {
    CONNECT(kv.first, SIGNAL(clicked()), this, SLOT(alignmentButtonClicked()));
  }
}

#undef CONNECT

bool OptionsWidget::leftRightLinked() const {
  return m_leftRightLinked;
}

bool OptionsWidget::topBottomLinked() const {
  return m_topBottomLinked;
}

const Margins& OptionsWidget::marginsMM() const {
  return m_marginsMM;
}

const Alignment& OptionsWidget::alignment() const {
  return m_alignment;
}

void OptionsWidget::updateAutoModeButtons() {
  auto block = m_connectionManager.getScopedBlock();

  if (m_alignment.isAutoVertical() && !m_alignment.isAutoHorizontal()) {
    switch (m_alignmentByButton.at(getCheckedAlignmentButton()).horizontal()) {
      case Alignment::LEFT:
        alignLeftBtn->setChecked(true);
        break;
      case Alignment::RIGHT:
        alignRightBtn->setChecked(true);
        break;
      default:
        alignCenterBtn->setChecked(true);
        break;
    }
  } else if (m_alignment.isAutoHorizontal() && !m_alignment.isAutoVertical()) {
    switch (m_alignmentByButton.at(getCheckedAlignmentButton()).vertical()) {
      case Alignment::TOP:
        alignTopBtn->setChecked(true);
        break;
      case Alignment::BOTTOM:
        alignBottomBtn->setChecked(true);
        break;
      default:
        alignCenterBtn->setChecked(true);
        break;
    }
  }
}

QToolButton* OptionsWidget::getCheckedAlignmentButton() const {
  auto* checkedButton = dynamic_cast<QToolButton*>(m_alignmentButtonGroup->checkedButton());
  if (!checkedButton) {
    checkedButton = alignCenterBtn;
  }
  return checkedButton;
}

void OptionsWidget::updateAlignmentModeEnabled() {
  const bool isAlignmentNull = m_alignment.isNull();

  vAlignmentModeCB->setEnabled(!isAlignmentNull);
  hAlignmentModeCB->setEnabled(!isAlignmentNull);

  updateAlignmentButtonsEnabled();
}

void OptionsWidget::setupIcons() {
  auto& iconProvider = IconProvider::getInstance();
  topBottomLink->setIcon(iconProvider.getIcon("ver_chain"));
  leftRightLink->setIcon(iconProvider.getIcon("ver_chain"));
  alignTopLeftBtn->setIcon(iconProvider.getIcon("stock-gravity-north-west"));
  alignTopBtn->setIcon(iconProvider.getIcon("stock-gravity-north"));
  alignTopRightBtn->setIcon(iconProvider.getIcon("stock-gravity-north-east"));
  alignRightBtn->setIcon(iconProvider.getIcon("stock-gravity-east"));
  alignBottomRightBtn->setIcon(iconProvider.getIcon("stock-gravity-south-east"));
  alignBottomBtn->setIcon(iconProvider.getIcon("stock-gravity-south"));
  alignBottomLeftBtn->setIcon(iconProvider.getIcon("stock-gravity-south-west"));
  alignLeftBtn->setIcon(iconProvider.getIcon("stock-gravity-west"));
  alignCenterBtn->setIcon(iconProvider.getIcon("stock-center"));
  m_chainIcon = iconProvider.getIcon("stock-vchain");
  m_brokenChainIcon = iconProvider.getIcon("stock-vchain-broken");
}

void OptionsWidget::onFixDpiClicked() {
  emit fixDpiRequested();
}

void OptionsWidget::setupSourceDpiControls() {
  sourceDpiCombo->addItem(tr("Custom"), QVariant());
  sourceDpiCombo->addItem(QStringLiteral("300 × 300"), QSize(300, 300));
  sourceDpiCombo->addItem(QStringLiteral("400 × 400"), QSize(400, 400));
  sourceDpiCombo->addItem(QStringLiteral("600 × 600"), QSize(600, 600));
  sourceDpiCombo->addItem(QStringLiteral("1200 × 1200"), QSize(1200, 1200));

  // Line the custom fields up under the combo box.
  // "DPI", centred with Fix DPI… on its row (1.0.61); the Custom fields are centred below it.
  // Panel labels have no colon (1.0.61).
  sourceDpiLabel->setText(tr("DPI"));
  sourceDpiLayout->insertStretch(0);  // same stretch as the spacer at the end: centred
  sourceDpiFieldsLayout->insertStretch(0);
  sourceXDpi->setToolTip(tr("Horizontal DPI of the scan. Press Enter to apply."));
  sourceYDpi->setToolTip(tr("Vertical DPI of the scan. Press Enter to apply."));
  sourceDpiCombo->setToolTip(tr("Resolution the page was scanned at, in DPI (the same horizontally and vertically). Choose Custom to type it."));
  sourceXDpi->setMaxLength(4);
  sourceYDpi->setMaxLength(4);
  sourceXDpi->setValidator(new QIntValidator(sourceXDpi));
  sourceYDpi->setValidator(new QIntValidator(sourceYDpi));

  m_sourceDpiNormalPalette = sourceXDpi->palette();
  m_sourceDpiErrorPalette = m_sourceDpiNormalPalette;
  const QColor errorColor(ColorSchemeManager::instance().getColorParam("FixDpiDialogErrorText", QColor(Qt::red)));
  m_sourceDpiErrorPalette.setColor(QPalette::Text, errorColor);
}

void OptionsWidget::updateSourceDpiDisplay() {
  auto block = m_connectionManager.getScopedBlock();

  if (m_dpi.isNull()) {
    sourceXDpi->clear();
    sourceYDpi->clear();
  } else {
    sourceXDpi->setText(QString::number(m_dpi.horizontal()));
    sourceYDpi->setText(QString::number(m_dpi.vertical()));
  }

  updateSourceDpiComboFromFields();

  const ImageMetadata metadata(m_sourceImagePixelSize, m_dpi);
  decorateSourceDpiField(sourceXDpi, metadata.horizontalDpiStatus());
  decorateSourceDpiField(sourceYDpi, metadata.verticalDpiStatus());
}

void OptionsWidget::commitSourceDpiIfValid() {
  if (m_pageId.isNull() || !m_pages) {
    return;
  }

  bool xOk = false;
  bool yOk = false;
  const int horizontalDpi = sourceXDpi->text().toInt(&xOk);
  const int verticalDpi = sourceYDpi->text().toInt(&yOk);
  if (!xOk || !yOk) {
    return;
  }

  const Dpi dpi(horizontalDpi, verticalDpi);
  if (dpi == m_dpi) {
    return;
  }

  const ImageMetadata updated(m_sourceImagePixelSize, dpi);
  if (!updated.isDpiOK()) {
    return;
  }

  m_pages->updateImageMetadata(m_pageId.imageId(), updated);
  m_dpi = dpi;
  // The thumbnail list keeps its own copy of each page's DPI, and a reload reads
  // the page from there: refresh it, or the new DPI shows only after a stage switch.
  const PageSequence pages(m_pages->toPageSequence(PAGE_VIEW));
  for (size_t i = 0; i < pages.numPages(); ++i) {
    if (pages.pageAt(i).imageId() == m_pageId.imageId()) {
      emit invalidateThumbnail(pages.pageAt(i));
    }
  }
  emit invalidateAllThumbnails();
  emit reloadRequested();
  updateMarginsDisplay();
}

void OptionsWidget::decorateSourceDpiField(QLineEdit* field, const ImageMetadata::DpiStatus dpiStatus) {
  if (dpiStatus == ImageMetadata::DPI_OK) {
    field->setPalette(m_sourceDpiNormalPalette);
    field->setToolTip(QString());
    return;
  }

  field->setPalette(m_sourceDpiErrorPalette);
  switch (dpiStatus) {
    case ImageMetadata::DPI_TOO_LARGE:
      field->setToolTip(tr("DPI is too large and most likely wrong."));
      break;
    case ImageMetadata::DPI_TOO_SMALL:
      field->setToolTip(
          tr("DPI is too small. Even if it's correct, you are not going to get acceptable results with it."));
      break;
    case ImageMetadata::DPI_TOO_SMALL_FOR_THIS_PIXEL_SIZE:
      field->setToolTip(
          tr("An extremely low DPI value. That might correspond to a very large paper size for the pixel size in "
             "question."));
      break;
    default:
      field->setToolTip(QString());
      break;
  }
}

void OptionsWidget::updateSourceDpiComboFromFields() {
  bool xOk = false;
  bool yOk = false;
  const QSize dpi(sourceXDpi->text().toInt(&xOk), sourceYDpi->text().toInt(&yOk));

  if (xOk && yOk) {
    const int count = sourceDpiCombo->count();
    for (int i = 0; i < count; ++i) {
      const QVariant data(sourceDpiCombo->itemData(i));
      if (data.isValid() && (dpi == data.toSize())) {
        sourceDpiCombo->setCurrentIndex(i);
        updateSourceDpiFieldsVisibility();
        return;
      }
    }
  }

  sourceDpiCombo->setCurrentIndex(0);
  updateSourceDpiFieldsVisibility();
}

void OptionsWidget::updateSourceDpiFieldsVisibility() {
  const bool custom = sourceDpiCombo->currentIndex() == 0;
  sourceXDpi->setVisible(custom);
  sourceDpiTimesLabel->setVisible(custom);
  sourceYDpi->setVisible(custom);
}

void OptionsWidget::keepSourceDpiFieldsEnabled() {
  sourceDpiLabel->setEnabled(true);
  sourceDpiCombo->setEnabled(true);
  sourceDpiTimesLabel->setEnabled(true);
  sourceXDpi->setEnabled(true);
  sourceYDpi->setEnabled(true);
  fixDpiBtn->setEnabled(true);
}

bool OptionsWidget::isSourceDpiFieldFocused() const {
  const QWidget* const focused = focusWidget();
  return (focused == sourceXDpi) || (focused == sourceYDpi) || (focused == sourceDpiCombo);
}

void OptionsWidget::sourceDpiComboActivated(const int index) {
  const QVariant data(sourceDpiCombo->itemData(index));
  if (!data.isValid()) {
    // Custom: show the fields with the current values, ready to type.
    updateSourceDpiFieldsVisibility();
    sourceXDpi->setFocus(Qt::OtherFocusReason);
    sourceXDpi->selectAll();
    return;
  }

  const QSize dpi(data.toSize());
  sourceXDpi->setText(QString::number(dpi.width()));
  sourceYDpi->setText(QString::number(dpi.height()));
  sourceDpiEditingFinished();
}

void OptionsWidget::sourceDpiEditingFinished() {
  updateSourceDpiComboFromFields();

  bool xOk = false;
  bool yOk = false;
  const int horizontalDpi = sourceXDpi->text().toInt(&xOk);
  const int verticalDpi = sourceYDpi->text().toInt(&yOk);
  if (xOk && yOk) {
    const ImageMetadata metadata(m_sourceImagePixelSize, Dpi(horizontalDpi, verticalDpi));
    decorateSourceDpiField(sourceXDpi, metadata.horizontalDpiStatus());
    decorateSourceDpiField(sourceYDpi, metadata.verticalDpiStatus());
  }

  commitSourceDpiIfValid();
}
}  // namespace page_layout
