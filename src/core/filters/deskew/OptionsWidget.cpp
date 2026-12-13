// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "OptionsWidget.h"

#include "ImageView.h"

#include <utility>
#include <QButtonGroup>
#include <QShortcut>
#include <QSignalBlocker>
#include <QApplication>
#include <QElapsedTimer>
#include <QCheckBox>
#include <QLineEdit>
#include <QLocale>
#include <QMouseEvent>
#include <functional>

#include <core/DefaultParams.h>
#include <core/DefaultParamsProvider.h>

#include <QGridLayout>
#include <algorithm>
#include "../../OutputSectionHeader.h"
#include "ApplyDialog.h"
#include "Params.h"
#include "Settings.h"
#include "TabOrder.h"

namespace deskew {
namespace {

// A triple click in a value box (a double click followed quickly by one more click at the same
// spot) runs a reset. Qt has no triple-click event, so the double click is remembered briefly.
class TripleClickReset : public QObject {
 public:
  TripleClickReset(QWidget* target, std::function<void()> reset) : QObject(target), m_reset(std::move(reset)) {
    target->installEventFilter(this);
  }

 protected:
  bool eventFilter(QObject*, QEvent* event) override {
    if (event->type() == QEvent::MouseButtonDblClick) {
      const auto* mouse = static_cast<QMouseEvent*>(event);
      if (mouse->button() == Qt::LeftButton) {
        m_doubleClick.start();
        m_doubleClickPos = mouse->position().toPoint();
      }
    } else if (event->type() == QEvent::MouseButtonPress) {
      const auto* mouse = static_cast<QMouseEvent*>(event);
      if (mouse->button() == Qt::LeftButton && m_doubleClick.isValid()
          && m_doubleClick.elapsed() <= QApplication::doubleClickInterval()
          && (mouse->position().toPoint() - m_doubleClickPos).manhattanLength()
                 <= 2 * QApplication::startDragDistance()) {
        m_doubleClick.invalidate();
        m_reset();
        return true;
      }
    }
    return false;
  }

 private:
  std::function<void()> m_reset;
  QElapsedTimer m_doubleClick;
  QPoint m_doubleClickPos;
};

void installTripleClickReset(QAbstractSpinBox* box, std::function<void()> reset) {
  // Mouse events go to the spin box's line edit, not to the spin box itself.
  if (auto* edit = box->findChild<QLineEdit*>())
    new TripleClickReset(edit, std::move(reset));
  box->setToolTip(box->toolTip().isEmpty()
                      ? QObject::tr("Triple-click to reset to the default value.")
                      : box->toolTip() + "\n" + QObject::tr("Triple-click to reset to the default value."));
}

Params mergeAngles(const std::unique_ptr<Params>& existing,
                   const OptionsWidget::UiData& cur,
                   bool applyDeskew,
                   bool applyOblique);

Params mergeParamsForApply(const std::unique_ptr<Params>& existing,
                           const OptionsWidget::UiData& cur,
                           const bool applyDeskew,
                           const bool applyOblique) {
  // A frame belongs to the page it was placed on: keep each page's own.
  Params merged(mergeAngles(existing, cur, applyDeskew, applyOblique));
  if (existing) {
    merged.setFrame(existing->frame());
  }
  return merged;
}

Params mergeAngles(const std::unique_ptr<Params>& existing,
                   const OptionsWidget::UiData& cur,
                   const bool applyDeskew,
                   const bool applyOblique) {
  const Dependencies deps(cur.dependencies());
  if (!existing) {
    return Params(applyDeskew ? cur.effectiveDeskewAngle() : 0.0, applyOblique ? cur.effectiveObliqueAngle() : 0.0,
                  deps, applyDeskew ? cur.mode() : MODE_AUTO,
                  applyOblique ? cur.obliqueMode()
                               : (DefaultParamsProvider::getInstance().getParams().getDeskewParams().isAutoOblique()
                                      ? MODE_AUTO
                                      : MODE_MANUAL));
  }
  return Params(applyDeskew ? cur.effectiveDeskewAngle() : existing->deskewAngle(),
                applyOblique ? cur.effectiveObliqueAngle() : existing->obliqueAngle(), deps,
                applyDeskew ? cur.mode() : existing->mode(),
                applyOblique ? cur.obliqueMode() : existing->obliqueMode());
}

}  // namespace

const double OptionsWidget::MAX_ANGLE = 45.0;

OptionsWidget::OptionsWidget(std::shared_ptr<Settings> settings, const PageSelectionAccessor& pageSelectionAccessor)
    : m_settings(std::move(settings)),
      m_pageSelectionAccessor(pageSelectionAccessor),
      m_connectionManager(std::bind(&OptionsWidget::setupUiConnections, this)) {
  setupUi(this);
  installTabOrderByPosition(this);  // (1.0.93) Tab follows the layout: Apply to... in the heading comes first
  convertToSection(deskewGroupBox, applyDeskewBtn);  // the Output section style (1.0.60)
  {
    // One centred block (1.0.62): View joins the Rotation/Oblique grid, labels are right-aligned,
    // every button and angle field has the same width, and the note and checkbox are centred.
    for (QWidget* w :
         {static_cast<QWidget*>(viewLabel), static_cast<QWidget*>(gridViewBtn), static_cast<QWidget*>(frameViewBtn)})
      horizontalLayout_view->removeWidget(w);
    verticalLayout->removeItem(horizontalLayout_view);
    delete horizontalLayout_view;
    horizontalLayout_view = nullptr;
    const int at = verticalLayout->indexOf(anglesGrid);
    verticalLayout->removeItem(anglesGrid);
    QWidget* const cells[5][3] = {{viewLabel, gridViewBtn, frameViewBtn},
                                  {rotationLabel, autoBtn, manualBtn},
                                  {angleLabel, angleSpinBox, nullptr},
                                  {obliqueModeLabel, obliqueAutoBtn, obliqueManualBtn},
                                  {obliqueLabel, obliqueSpinBox, nullptr}};
    for (const auto& row : cells)
      for (QWidget* w : row)
        if (w)
          anglesGrid->removeWidget(w);
    delete anglesGrid;
    anglesGrid = new QGridLayout();
    anglesGrid->setHorizontalSpacing(8);
    anglesGrid->setVerticalSpacing(8);
    for (int r = 0; r < 5; ++r) {
      for (int c = 0; c < 3; ++c) {
        QWidget* w = cells[r][c];
        if (!w)
          continue;
        if (auto* label = qobject_cast<QLabel*>(w)) {
          label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
          label->setIndent(0);  // the .ui indent pushed both Angle labels in from the right (1.0.63)
        }
        anglesGrid->addWidget(w, r, c, c == 0 ? Qt::AlignRight | Qt::AlignVCenter : Qt::AlignLeft | Qt::AlignVCenter);
      }
    }
    auto* centred = new QHBoxLayout();
    centred->addStretch(1);
    centred->addLayout(anglesGrid);
    centred->addStretch(1);
    verticalLayout->insertLayout(at, centred);
    autoRotationLabel->setAlignment(Qt::AlignHCenter);
    const int checkAt = verticalLayout->indexOf(topEdgeCheckBox);
    verticalLayout->removeWidget(topEdgeCheckBox);
    auto* checkRow = new QHBoxLayout();
    checkRow->addStretch(1);
    checkRow->addWidget(topEdgeCheckBox);
    checkRow->addStretch(1);
    verticalLayout->insertLayout(checkAt, checkRow);
    // Compact (1.0.63): one width, 10 px less on each side of the widest button (Manual).
    compactEqualWidths(deskewGroupBox, {gridViewBtn, frameViewBtn, autoBtn, manualBtn, obliqueAutoBtn, obliqueManualBtn,
                                        angleSpinBox, obliqueSpinBox});
  }
  // The two independent mode pairs must not exclude each other's selection.
  auto* rotationModes = new QButtonGroup(this);
  rotationModes->addButton(autoBtn);
  rotationModes->addButton(manualBtn);
  auto* obliqueModes = new QButtonGroup(this);
  obliqueModes->addButton(obliqueAutoBtn);
  obliqueModes->addButton(obliqueManualBtn);
  angleSpinBox->setSuffix(QChar(0x00B0));  // the degree symbol
  obliqueSpinBox->setSuffix(QChar(0x00B0));
  // Both angle boxes look the same: centred like the button texts, under their Auto button (1.0.63).
  for (QDoubleSpinBox* box : {angleSpinBox, obliqueSpinBox}) {
    box->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
    box->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  }
  angleSpinBox->setRange(-MAX_ANGLE, MAX_ANGLE);
  angleSpinBox->adjustSize();
  // Triple-click resets: rotation to the Default Parameters angle, oblique to 0. Like typing the
  // value, this sets it by hand for the page.
  installTripleClickReset(angleSpinBox, [this] {
    if (!angleSpinBox->isEnabled())
      return;
    angleSpinBox->setValue(
        degreesToSpinBox(DefaultParamsProvider::getInstance().getParams().getDeskewParams().getDeskewAngleDeg()));
    angleSpinBox->selectAll();
  });
  installTripleClickReset(obliqueSpinBox, [this] {
    if (!obliqueSpinBox->isEnabled())
      return;
    obliqueSpinBox->setValue(0.0);
    obliqueSpinBox->selectAll();
  });
  setSpinBoxUnknownState();
  topEdgeCheckBox->setChecked(!m_settings->algoContentBased());
  obliqueManualBtn->setChecked(true);
  obliqueAutoBtn->setChecked(false);

  auto* viewModes = new QButtonGroup(this);
  viewModes->addButton(gridViewBtn);
  viewModes->addButton(frameViewBtn);
  (ImageView::frameViewPreferred() ? frameViewBtn : gridViewBtn)->setChecked(true);
  connect(frameViewBtn, &QPushButton::toggled, this, [this](const bool enabled) {
    ImageView::setFrameViewPreferred(enabled);
    emit frameViewChanged(enabled);
  });
  // F and G switch views anywhere in the window while the Deskew stage is shown.
  auto addViewShortcut = [this](const char* key, QPushButton* button) {
    auto* shortcut = new QShortcut(QKeySequence(key), this);
    shortcut->setContext(Qt::WindowShortcut);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, button, [this, button] {
      if (isVisible() && !button->isChecked()) {
        button->click();
      }
    });
  };
  addViewShortcut("F", frameViewBtn);
  addViewShortcut("G", gridViewBtn);

  setupUiConnections();
}

OptionsWidget::~OptionsWidget() = default;

void OptionsWidget::showDeskewDialog() {
  auto* dialog = new ApplyDialog(this, m_pageId, m_pageSelectionAccessor);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(tr("Apply Deskew"));
  // Say what will be copied: an Auto mode makes each page measure its own angle.
  const QLocale locale;
  if (auto* box = dialog->findChild<QCheckBox*>("applyDeskewCheckBox")) {
    box->setText(m_uiData.mode() == MODE_AUTO
                     ? tr("Rotation: Auto (each page measures its own angle)")
                     : tr("Rotation: %1° (Manual)").arg(locale.toString(angleSpinBox->value(), 'f', 2)));
  }
  if (auto* box = dialog->findChild<QCheckBox*>("applyObliqueCheckBox")) {
    box->setText(m_uiData.obliqueMode() == MODE_AUTO
                     ? tr("Oblique: Auto (each page measures its own angle)")
                     : tr("Oblique: %1° (Manual)").arg(locale.toString(obliqueSpinBox->value(), 'f', 2)));
  }
  connect(dialog, &ApplyDialog::appliedTo, this, &OptionsWidget::appliedTo);
  connect(dialog, &ApplyDialog::appliedToAllPages, this, &OptionsWidget::appliedToAllPages);
  dialog->show();
}

void OptionsWidget::appliedTo(const std::set<PageId>& pages, const bool applyDeskew, const bool applyOblique) {
  if (pages.empty() || (!applyDeskew && !applyOblique)) {
    return;
  }

  // Auto copied to other pages: each page measures its own angle once (1.0.87). This used to happen
  // only because Auto pages were measured again on every visit.
  const bool remeasure
      = (applyDeskew && m_uiData.mode() == MODE_AUTO) || (applyOblique && m_uiData.obliqueMode() == MODE_AUTO);
  for (const PageId& pageId : pages) {
    std::unique_ptr<Params> existing(m_settings->getPageParams(pageId));
    const Params merged(mergeParamsForApply(existing, m_uiData, applyDeskew, applyOblique));
    m_settings->setPageParams(pageId, merged);
    if (remeasure && pageId != m_pageId)
      m_settings->markForRemeasure(pageId);
  }

  if (pages.size() > 1) {
    emit invalidateAllThumbnails();
  } else {
    for (const PageId& pageId : pages) {
      emit invalidateThumbnail(pageId);
    }
  }
}

void OptionsWidget::appliedToAllPages(const std::set<PageId>& pages, const bool applyDeskew, const bool applyOblique) {
  if (pages.empty() || (!applyDeskew && !applyOblique)) {
    return;
  }

  // Auto copied to other pages: each page measures its own angle once (1.0.87). This used to happen
  // only because Auto pages were measured again on every visit.
  const bool remeasure
      = (applyDeskew && m_uiData.mode() == MODE_AUTO) || (applyOblique && m_uiData.obliqueMode() == MODE_AUTO);
  for (const PageId& pageId : pages) {
    std::unique_ptr<Params> existing(m_settings->getPageParams(pageId));
    const Params merged(mergeParamsForApply(existing, m_uiData, applyDeskew, applyOblique));
    m_settings->setPageParams(pageId, merged);
    if (remeasure && pageId != m_pageId)
      m_settings->markForRemeasure(pageId);
  }
  emit invalidateAllThumbnails();
}

void OptionsWidget::manualDeskewAngleSetExternally(const double degrees) {
  m_uiData.setEffectiveDeskewAngle(degrees);
  m_uiData.setMode(MODE_MANUAL);
  updateModeIndication(MODE_MANUAL);
  setSpinBoxKnownState(degreesToSpinBox(degrees));
  commitCurrentParams();

  emit invalidateThumbnail(m_pageId);
}

void OptionsWidget::manualObliqueAngleSetExternally(const double degrees) {
  auto block = m_connectionManager.getScopedBlock();

  m_uiData.setEffectiveObliqueAngle(degrees);
  m_uiData.setObliqueMode(MODE_MANUAL);
  updateObliqueModeIndication(MODE_MANUAL);
  obliqueSpinBox->setValue(degrees);
  commitCurrentParams();

  emit invalidateThumbnail(m_pageId);
}

void OptionsWidget::preUpdateUI(const PageId& pageId) {
  m_pageId = pageId;
  // A page that was processed before shows its stored values at once (1.0.86); processing then
  // confirms them. Before, the panel showed "?" and disabled buttons until it was done, so every
  // stage switch visibly filled the panel in.
  if (const std::unique_ptr<Params> stored = m_settings->getPageParams(pageId)) {
    UiData data;
    data.setEffectiveDeskewAngle(stored->deskewAngle());
    data.setEffectiveObliqueAngle(stored->obliqueAngle());
    data.setMode(stored->mode());
    data.setObliqueMode(stored->obliqueMode());
    data.setDependencies(stored->dependencies());
    postUpdateUI(data);
    if (stored->mode() == MODE_AUTO && stored->dependencies().isNull()) {
      // Defaults of a page that was never measured (1.0.92): its angle is not 0 but unknown
      // until processing measures it, so show "?" rather than 0.00 that then jumps.
      auto block = m_connectionManager.getScopedBlock();
      angleSpinBox->setSpecialValueText("?");
      angleSpinBox->setValue(angleSpinBox->minimum());
    }
    return;
  }

  auto block = m_connectionManager.getScopedBlock();
  setSpinBoxUnknownState();
  autoBtn->setChecked(true);
  autoBtn->setEnabled(false);
  manualBtn->setEnabled(false);
  obliqueAutoBtn->setEnabled(false);
  obliqueManualBtn->setEnabled(false);
}

void OptionsWidget::postUpdateUI(const UiData& uiData) {
  auto block = m_connectionManager.getScopedBlock();

  m_uiData = uiData;
  {
    // The default view may have changed in Default Parameters.
    const QSignalBlocker blocker(frameViewBtn);
    (ImageView::frameViewPreferred() ? frameViewBtn : gridViewBtn)->setChecked(true);
  }
  autoBtn->setEnabled(true);
  manualBtn->setEnabled(true);
  obliqueAutoBtn->setEnabled(true);
  obliqueManualBtn->setEnabled(true);
  updateModeIndication(uiData.mode());
  updateObliqueModeIndication(uiData.obliqueMode());
  setSpinBoxKnownState(degreesToSpinBox(uiData.effectiveDeskewAngle()));
  obliqueSpinBox->setValue(m_uiData.effectiveObliqueAngle());
}

void OptionsWidget::spinBoxValueChanged(const double value) {
  auto block = m_connectionManager.getScopedBlock();

  const double degrees = spinBoxToDegrees(value);
  m_uiData.setEffectiveDeskewAngle(degrees);
  m_uiData.setMode(MODE_MANUAL);
  updateModeIndication(MODE_MANUAL);
  commitCurrentParams();

  emit manualDeskewAngleSet(degrees);
  emit invalidateThumbnail(m_pageId);
}

void OptionsWidget::modeChanged(const bool autoMode) {
  if (autoMode) {
    m_uiData.setMode(MODE_AUTO);
    if (m_uiData.obliqueMode() == MODE_AUTO) {
      m_uiData.setEffectiveObliqueAngle(0.0);
    }
    // Auto rotation also measures the oblique when the page's oblique is on Auto.
    m_settings->setPendingAutoOblique(m_pageId, m_uiData.obliqueMode() == MODE_AUTO);
    m_settings->clearPageParams(m_pageId);
    emit reloadRequested();
  } else {
    m_uiData.setMode(MODE_MANUAL);
    commitCurrentParams();
  }
}

void OptionsWidget::obliqueModeChanged(const bool autoMode) {
  if (autoMode) {
    m_uiData.setObliqueMode(MODE_AUTO);
    m_uiData.setEffectiveObliqueAngle(0.0);
    obliqueSpinBox->setValue(0.0);
    commitCurrentParams();
    // Measure once when the page is processed again.
    m_settings->setPendingAutoOblique(m_pageId, true);
    emit reloadRequested();
  } else {
    m_uiData.setObliqueMode(MODE_MANUAL);
    commitCurrentParams();
  }
}

void OptionsWidget::updateModeIndication(const AutoManualMode mode) {
  auto block = m_connectionManager.getScopedBlock();

  if (mode == MODE_AUTO) {
    autoBtn->setChecked(true);
  } else {
    manualBtn->setChecked(true);
  }
}

void OptionsWidget::updateObliqueModeIndication(const AutoManualMode mode) {
  auto block = m_connectionManager.getScopedBlock();

  if (mode == MODE_AUTO) {
    obliqueAutoBtn->setChecked(true);
  } else {
    obliqueManualBtn->setChecked(true);
  }
}

void OptionsWidget::setSpinBoxUnknownState() {
  auto block = m_connectionManager.getScopedBlock();

  angleSpinBox->setSpecialValueText("?");
  angleSpinBox->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
  angleSpinBox->setValue(angleSpinBox->minimum());
  angleSpinBox->setEnabled(false);
  obliqueSpinBox->setValue(0.0);
  obliqueSpinBox->setEnabled(false);
  obliqueAutoBtn->setEnabled(false);
  obliqueManualBtn->setEnabled(false);
}

void OptionsWidget::setSpinBoxKnownState(const double angle) {
  auto block = m_connectionManager.getScopedBlock();

  angleSpinBox->setSpecialValueText("");
  angleSpinBox->setValue(angle);

  // Centred like the oblique box and the button texts (1.0.63).
  angleSpinBox->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
  angleSpinBox->setEnabled(true);
  obliqueSpinBox->setEnabled(true);
  obliqueAutoBtn->setEnabled(true);
  obliqueManualBtn->setEnabled(true);
}

void OptionsWidget::frameSetExternally(const QPolygonF& frame) {
  m_uiData.setFrame(frame);
  commitCurrentParams();
}

void OptionsWidget::commitCurrentParams() {
  Params params(m_uiData.effectiveDeskewAngle(), m_uiData.effectiveObliqueAngle(), m_uiData.dependencies(),
                m_uiData.mode(), m_uiData.obliqueMode());
  params.setFrame(m_uiData.frame());
  m_settings->setPageParams(m_pageId, params);
}

double OptionsWidget::spinBoxToDegrees(const double sbValue) {
  // The spin box shows the angle in a usual geometric way,
  // with positive angles going counter-clockwise.
  // Internally, we operate with angles going clockwise,
  // because the Y axis points downwards in computer graphics.
  return -sbValue;
}

double OptionsWidget::degreesToSpinBox(const double degrees) {
  // See above.
  return -degrees;
}

#define CONNECT(...) m_connectionManager.addConnection(connect(__VA_ARGS__))

void OptionsWidget::topEdgeToggled(bool checked) {
  m_settings->setAlgoContentBased(!checked);
  m_settings->markAutoPagesForRemeasure();  // the setting is for all pages (1.0.87)
  if (autoBtn->isChecked()) {
    emit reloadRequested();
  }
}

void OptionsWidget::obliqueSpinBoxValueChanged(double value) {
  auto block = m_connectionManager.getScopedBlock();

  m_uiData.setEffectiveObliqueAngle(value);
  if (value != 0.0) {
    m_uiData.setObliqueMode(MODE_MANUAL);
    updateObliqueModeIndication(MODE_MANUAL);
  }
  commitCurrentParams();
  emit manualObliqueAngleSet(value);
  emit invalidateThumbnail(m_pageId);
}

void OptionsWidget::setupUiConnections() {
  CONNECT(angleSpinBox, SIGNAL(valueChanged(double)), this, SLOT(spinBoxValueChanged(double)));
  CONNECT(obliqueSpinBox, SIGNAL(valueChanged(double)), this, SLOT(obliqueSpinBoxValueChanged(double)));
  CONNECT(autoBtn, SIGNAL(toggled(bool)), this, SLOT(modeChanged(bool)));
  CONNECT(obliqueAutoBtn, SIGNAL(toggled(bool)), this, SLOT(obliqueModeChanged(bool)));
  CONNECT(topEdgeCheckBox, SIGNAL(toggled(bool)), this, SLOT(topEdgeToggled(bool)));
  CONNECT(applyDeskewBtn, SIGNAL(clicked()), this, SLOT(showDeskewDialog()));
}

#undef CONNECT

/*========================== OptionsWidget::UiData =========================*/

OptionsWidget::UiData::UiData()
    : m_effDeskewAngle(0.0), m_effObliqueAngle(0.0), m_mode(MODE_AUTO), m_obliqueMode(MODE_MANUAL) {}

OptionsWidget::UiData::~UiData() = default;
}  // namespace deskew