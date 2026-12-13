// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "OptionsWidget.h"
#include "TabOrder.h"

#include <UnitsProvider.h>

#include <boost/bind/bind.hpp>
#include <utility>

#include <core/IconProvider.h>
#include <QAction>
#include <QApplication>
#include <QGridLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QResizeEvent>
#include <QShortcut>
#include "../../OutputSectionHeader.h"
#include "../../PanelInputLock.h"
#include "ApplyDialog.h"
#include "Settings.h"

namespace select_content {
namespace {
class WrappingExplanation final : public QLabel {
 public:
  using QLabel::QLabel;

 protected:
  void resizeEvent(QResizeEvent* event) override {
    QLabel::resizeEvent(event);
    if (m_resizing || width() <= 0)
      return;
    m_resizing = true;
    const int available = qMax(1, contentsRect().width() - 2 * margin());
    const int needed = fontMetrics().boundingRect(QRect(0, 0, available, 16777215), Qt::TextWordWrap, text()).height()
                       + 2 * margin() + 8;
    if (minimumHeight() != needed)
      setMinimumHeight(needed);
    m_resizing = false;
  }

 private:
  bool m_resizing = false;
};
}  // namespace

OptionsWidget::OptionsWidget(std::shared_ptr<Settings> settings, const PageSelectionAccessor& pageSelectionAccessor)
    : m_settings(std::move(settings)),
      m_pageSelectionAccessor(pageSelectionAccessor),
      m_connectionManager(std::bind(&OptionsWidget::setupUiConnections, this)) {
  setupUi(this);
  installTabOrderByPosition(
      this);  // (1.0.93) Tab follows the layout: Auto, Manual, Disable; Width before Height; both Apply to... in order
  m_showBusyOptions.setSingleShot(true);
  connect(&m_showBusyOptions, &QTimer::timeout, this, [this] { setBoxesUpdatesEnabled(true); });
  {
    // Page Box and Content Box as sections in the Output style (1.0.60), each with its own Apply to….
    auto* root = qobject_cast<QVBoxLayout*>(layout());
    const int at = root->indexOf(groupBox);
    auto* applyPage = new QPushButton(this);
    applyPage->setObjectName("applyPageBoxButton");
    connect(applyPage, &QPushButton::clicked, this, [this] { showApplyBoxDialog(true); });
    m_pageBoxSection = outputSectionHeader(pageBoxGroup, applyPage, this);
    disconnect(applyToBtn, nullptr, this, nullptr);
    connect(applyToBtn, &QPushButton::clicked, this, [this] { showApplyBoxDialog(false); });
    m_contentBoxSection = outputSectionHeader(contentBoxGroup, applyToBtn, this);
    root->insertWidget(at, m_pageBoxSection);
    root->insertWidget(at + 1, m_contentBoxSection);
    groupBox->hide();
    // Compact (1.0.64): Auto, Manual, Disable on one centred row in each box, like Deskew.
    gridLayout->removeWidget(pageDetectDisableBtn);
    gridLayout->removeWidget(pageDetectAutoBtn);
    gridLayout->removeWidget(pageDetectManualBtn);
    QHBoxLayout* pageRow = centredRow({pageDetectAutoBtn, pageDetectManualBtn, pageDetectDisableBtn});
    gridLayout->addLayout(pageRow, 0, 0, 1, 2);
    gridLayout_2->removeWidget(contentDetectDisableBtn);
    gridLayout_2->removeWidget(contentDetectAutoBtn);
    gridLayout_2->removeWidget(contentDetectManualBtn);
    QHBoxLayout* contentRow = centredRow({contentDetectAutoBtn, contentDetectManualBtn, contentDetectDisableBtn});
    gridLayout_2->addLayout(contentRow, 0, 1, 1, 2);
    compactEqualWidths(this,
                       {pageDetectAutoBtn, pageDetectManualBtn, pageDetectDisableBtn, contentDetectAutoBtn,
                        contentDetectManualBtn, contentDetectDisableBtn},
                       20, {pageRow, contentRow});
  }
  buildTrimPanel();  // between the Page Box / Content Box group and Page Size Calculation

  auto* section = new CollapsibleGroupBox(tr("Page size calculation"), this);
  section->setObjectName("pageSizeCalculationGroup");
  auto* body = new QVBoxLayout(section);
  m_reference = new QCheckBox(tr("Use this page to determine\nthe common page size"), section);
  m_reference->setObjectName("sizeReferenceCheck");
  body->addWidget(m_reference);
  auto* explanation = new WrappingExplanation(
      tr("Excluded pages still use the common output size, but do not determine its dimensions."), section);
  explanation->setObjectName("sizeReferenceExplanation");
  explanation->setWordWrap(true);
  explanation->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
  body->setSizeConstraint(QLayout::SetMinimumSize);
  body->addWidget(explanation);
  auto* apply = new QPushButton(tr("Apply to…"), this);
  apply->setObjectName("applySizeReferenceButton");
  auto* shell = outputSectionHeader(section, apply, this);
  auto* root = qobject_cast<QVBoxLayout*>(layout());
  root->insertWidget(root->count() - 1, shell);
  connect(apply, &QPushButton::clicked, this, [this] {
    auto* dialog = new ApplyDialog(this, m_pageId, m_pageSelectionAccessor, true);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    const bool value = m_reference->isChecked();
    connect(dialog, &ApplyDialog::applySelection, this, [this, value](const std::set<PageId>& pages, bool, bool) {
      if (!m_setReference)
        return;
      for (const auto& page : pages)
        m_setReference(page, value);
      emit invalidateAllThumbnails();
      if (pages.count(m_pageId))
        emit reloadRequested();
    });
    dialog->show();
  });
  connect(m_reference, &QCheckBox::clicked, this, [this](bool checked) {
    if (m_setReference) {
      m_setReference(m_pageId, checked);
      emit invalidateAllThumbnails();
      emit reloadRequested();
    }
  });

  // Geometry: run Deskew's automatic rotation / oblique, or reset them, without
  // leaving Select Content, then detect the content box again.
  {
    auto* geometry = new CollapsibleGroupBox(tr("Deskew"), this);
    geometry->setObjectName("geometryGroup");
    auto* body = new QVBoxLayout(geometry);
    // UI-022 (1.0.67): the current values, read-only, and where to edit them.
    m_geometryValues = new QLabel(geometry);
    m_geometryValues->setObjectName("geometryValues");
    m_geometryValues->setAlignment(Qt::AlignHCenter);
    m_geometryValues->setWordWrap(true);
    m_geometryValues->setToolTip(tr("The rotation and oblique the Deskew stage uses for this page."));
    body->addWidget(m_geometryValues);
    {
      // The text, with the stage shortcut, is set in updateGeometryInfo(): the main window's
      // actions don't exist yet while this panel is built.
      auto* edit = new QLabel(geometry);
      m_editInDeskew = edit;
      edit->setObjectName("geometryEditInDeskew");
      edit->setAlignment(Qt::AlignHCenter);
      edit->setWordWrap(true);  // a long translation wraps instead of widening the panel (1.0.72)
      edit->setToolTip(tr("Go to the Deskew stage to set the angles by hand."));
      connect(edit, &QLabel::linkActivated, this, [this] {
        for (QWidget* top : QApplication::topLevelWidgets())
          if (QAction* action = top->findChild<QAction*>("actionSwitchFilter3")) {
            action->trigger();
            return;
          }
      });
      body->addWidget(edit);
    }
    // Compact (1.0.64): Auto deskew and Auto oblique on one centered row, Reset centered below.
    QPushButton* buttons[3] = {};
    const QString names[] = {tr("Auto deskew"), tr("Auto oblique"), tr("Reset")};
    const char* keys[] = {"Ctrl+Shift+A", "Ctrl+Shift+O", "Ctrl+Shift+R"};
    const QString tips[] = {tr("Detect rotation and oblique for this page, as Auto in the Deskew stage."),
                            tr("Keep the rotation and detect the oblique for this page."),
                            tr("Set rotation and oblique to 0 for this page.")};
    const char* objectNames[] = {"geometryAutoDeskewButton", "geometryAutoObliqueButton", "geometryResetButton"};
    for (int action = 0; action < 3; ++action) {
      auto* button = new QPushButton(names[action], geometry);
      button->setObjectName(objectNames[action]);
      button->setToolTip(tips[action] + " (" + QString::fromLatin1(keys[action]) + ")");
      buttons[action] = button;
      connect(button, &QPushButton::clicked, this, [this, action] { runGeometry({m_pageId}, action); });
      auto* shortcut = new QShortcut(QKeySequence(QString::fromLatin1(keys[action])), this);
      shortcut->setContext(Qt::WindowShortcut);
      shortcut->setAutoRepeat(false);
      connect(shortcut, &QShortcut::activated, this, [this, action] {
        if (isVisible() && isEnabled()) {
          runGeometry({m_pageId}, action);
        }
      });
    }
    QHBoxLayout* autoRow = centredRow({buttons[0], buttons[1]});
    body->addLayout(autoRow);
    body->addLayout(centredRow({buttons[2]}));
    // A long translation stacks Auto deskew and Auto oblique instead of widening the panel (1.0.72).
    compactEqualWidths(geometry, {buttons[0], buttons[1], buttons[2]}, 20, {autoRow});
    m_redetect = new QCheckBox(tr("Detect content box again"), geometry);
    m_redetect->setObjectName("geometryRedetectCheck");
    m_redetect->setToolTip(tr("After changing rotation or oblique, set the content box to Auto and detect it again."));
    m_redetect->setChecked(true);
    body->addWidget(m_redetect);
    auto* applyGeometry = new QPushButton(tr("Apply to…"), this);
    applyGeometry->setObjectName("applyGeometryButton");
    auto* menu = new QMenu(applyGeometry);
    for (int action = 0; action < 3; ++action) {
      connect(menu->addAction(names[action] + QChar(0x2026)), &QAction::triggered, this, [this, action] {
        auto* dialog = new ApplyDialog(this, m_pageId, m_pageSelectionAccessor, true);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle(tr("Apply Deskew"));
        connect(dialog, &ApplyDialog::applySelection, this,
                [this, action](const std::set<PageId>& pages, bool, bool) { runGeometry(pages, action); });
        dialog->show();
      });
    }
    applyGeometry->setMenu(menu);
    auto* geometryShell = outputSectionHeader(geometry, applyGeometry, this);
    auto* rootLayout = qobject_cast<QVBoxLayout*>(layout());
    rootLayout->insertWidget(rootLayout->count() - 1, geometryShell);
  }
  setupUiConnections();
}

OptionsWidget::~OptionsWidget() = default;

void OptionsWidget::buildTrimPanel() {
  auto* trim = new CollapsibleGroupBox(tr("Trim"), this);
  trim->setObjectName("contentTrimGroup");
  trim->setToolTip(tr("Trim the content box on each side, in millimeters. Negative values make it larger."));
  // Laid out exactly like the Margins panel in Page Layout: a grid of label, field and
  // chain, centred between two stretching spacers.
  auto* centre = new QHBoxLayout(trim);
  auto* grid = new QGridLayout();
  centre->addStretch(1);
  centre->addLayout(grid);
  centre->addStretch(1);
  auto& icons = IconProvider::getInstance();
  const QIcon chain = icons.getIcon("stock-vchain"), broken = icons.getIcon("stock-vchain-broken");
  auto spin = [&](const char* name, int row, const QString& label) {
    auto* text = new QLabel(label, trim);
    auto* box = new QDoubleSpinBox(trim);
    box->setObjectName(name);
    box->setDecimals(1);
    box->setSingleStep(1.0);  // as Margins: 0.1 mm (one scan pixel) per click was invisible (1.0.61)
    box->setRange(-50.0, 50.0);
    box->setFixedWidth(box->fontMetrics().horizontalAdvance(QStringLiteral("88,88")) + 34);  // as Margins
    text->setBuddy(box);
    grid->addWidget(text, row, 0);
    grid->addWidget(box, row, 1);
    connect(box, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this, box](double) { trimFieldChanged(box); });
    return box;
  };
  auto link = [&](const char* name, int row, bool* linked) {
    auto* button = new QToolButton(trim);
    button->setObjectName(name);
    // Size, icon size and style of the Margins panel's chain buttons.
    button->setFixedSize(20, 36);
    button->setIcon(chain);
    button->setIconSize(QSize(18, 24));
    button->setStyleSheet(QStringLiteral(
        "QToolButton:!hover { padding: 0; border: none; background-color: transparent; }\n"
        "QToolButton:hover { padding: 0; border: 1px solid palette(highlight); background-color: palette(base); }\n"
        "QToolButton:pressed { padding: 0; border: 1px solid palette(highlight); background-color: "
        "palette(alternative-base); }"));
    // The same wording as the Margins chains; also the accessible name (icon-only, 1.0.65).
    const QString tip = row == 0 ? tr("Link top and bottom: changing one changes both")
                                 : tr("Link left and right: changing one changes both");
    button->setToolTip(tip);
    button->setAccessibleName(tip);
    grid->addWidget(button, row, 2, 2, 1);
    connect(button, &QToolButton::clicked, this, [this, button, linked, chain, broken] {
      *linked = !*linked;
      button->setIcon(*linked ? chain : broken);
      if (*linked) {  // linking copies the first value to the second
        trimFieldChanged(button == m_trimTopBottomLink ? m_trimTop : m_trimLeft);
      }
    });
    return button;
  };
  m_trimTop = spin("trimTopSpinBox", 0, tr("Top"));
  m_trimBottom = spin("trimBottomSpinBox", 1, tr("Bottom"));
  m_trimLeft = spin("trimLeftSpinBox", 2, tr("Left"));
  m_trimRight = spin("trimRightSpinBox", 3, tr("Right"));
  m_trimTopBottomLink = link("trimTopBottomLink", 0, &m_trimTopBottomLinked);
  m_trimLeftRightLink = link("trimLeftRightLink", 2, &m_trimLeftRightLinked);
  trim->setCollapsed(true);  // collapsed by default; the user's choice is remembered afterwards
  m_trimApply.setSingleShot(true);
  m_trimApply.setInterval(250);
  connect(&m_trimApply, &QTimer::timeout, this, &OptionsWidget::applyTrimToCurrentPage);

  auto* apply = new QPushButton(tr("Apply to…"), this);
  apply->setObjectName("applyTrimButton");
  connect(apply, &QPushButton::clicked, this, [this] {
    auto* dialog = new ApplyDialog(this, m_pageId, m_pageSelectionAccessor, true);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(tr("Apply trim"));
    const Margins value = trimFromFields();
    connect(dialog, &ApplyDialog::applySelection, this, [this, value](const std::set<PageId>& pages, bool, bool) {
      const int skipped = applyTrim(pages, value);
      emit invalidateAllThumbnails();
      if (skipped > 0) {
        QMessageBox::information(
            this, tr("Apply trim"),
            tr("%n page(s) were skipped: their content box is not detected yet or is disabled.", nullptr, skipped));
      }
      if (pages.count(m_pageId)) {
        emit reloadRequested();
      }
    });
    dialog->show();
  });
  auto* shell = outputSectionHeader(trim, apply, this);
  auto* root = qobject_cast<QVBoxLayout*>(layout());
  root->insertWidget(root->count() - 1, shell);
}

Margins OptionsWidget::trimFromFields() const {
  return Margins(m_trimLeft->value(), m_trimTop->value(), m_trimRight->value(), m_trimBottom->value());
}

void OptionsWidget::showTrim(const Margins& trimMm) {
  const QSignalBlocker b1(m_trimTop), b2(m_trimBottom), b3(m_trimLeft), b4(m_trimRight);
  m_trimTop->setValue(trimMm.top());
  m_trimBottom->setValue(trimMm.bottom());
  m_trimLeft->setValue(trimMm.left());
  m_trimRight->setValue(trimMm.right());
  // A page whose sides differ shows the chain broken, as the Margins panel does.
  const QIcon chain = IconProvider::getInstance().getIcon("stock-vchain");
  const QIcon broken = IconProvider::getInstance().getIcon("stock-vchain-broken");
  m_trimTopBottomLinked = m_trimTopBottomLinked && trimMm.top() == trimMm.bottom();
  m_trimLeftRightLinked = m_trimLeftRightLinked && trimMm.left() == trimMm.right();
  m_trimTopBottomLink->setIcon(m_trimTopBottomLinked ? chain : broken);
  m_trimLeftRightLink->setIcon(m_trimLeftRightLinked ? chain : broken);
}

void OptionsWidget::trimFieldChanged(QDoubleSpinBox* changed) {
  {
    const QSignalBlocker b1(m_trimTop), b2(m_trimBottom), b3(m_trimLeft), b4(m_trimRight);
    if (m_trimTopBottomLinked && (changed == m_trimTop || changed == m_trimBottom)) {
      (changed == m_trimTop ? m_trimBottom : m_trimTop)->setValue(changed->value());
    }
    if (m_trimLeftRightLinked && (changed == m_trimLeft || changed == m_trimRight)) {
      (changed == m_trimLeft ? m_trimRight : m_trimLeft)->setValue(changed->value());
    }
  }
  if (m_pageId.isNull()) {
    return;
  }
  m_trimPage = m_pageId;
  m_trimValue = trimFromFields();
  m_trimApply.start();
}

void OptionsWidget::applyTrimToCurrentPage() {
  const PageId page = m_trimPage;
  if (page.isNull()) {
    return;
  }
  if (page == m_pageId && !contentBoxGroup->isEnabled()) {
    m_trimApply.start();  // the page is still loading: try again in a moment
    return;
  }
  m_trimPage = PageId();
  // The edited page follows the fields, like the Margins panel. Only the box changes, so the
  // view is updated directly: no reload, nothing in the panel flashes (1.0.61). A page left
  // in the meantime still gets the trim that was typed for it.
  if (applyTrim({page}, m_trimValue) == 0) {
    emit invalidateThumbnail(page);
    if (page == m_pageId)
      emit contentRectChangedLocally(m_uiData.contentRect());
  }
}

int OptionsWidget::applyTrim(const std::set<PageId>& pages, const Margins& trimMm) {
  int skipped = 0;
  for (const PageId& page : pages) {
    std::unique_ptr<Params> params(m_settings->getPageParams(page));
    if (!params || params->contentDetectionMode() == MODE_DISABLED) {
      ++skipped;
      continue;
    }
    const QRectF base = (params->hasTrim() && !params->untrimmedContentRect().isEmpty())
                            ? params->untrimmedContentRect()
                            : params->contentRect();
    const QSizeF ppm = Params::pxPerMm(params->contentRect(), params->contentSizeMM());
    if (base.isEmpty() || ppm.isEmpty()) {
      ++skipped;
      continue;
    }
    params->setTrim(trimMm, base);
    const QRectF rect = params->hasTrim() ? Params::trimmedRect(base, trimMm, ppm, params->pageRect()) : base;
    params->setContentRect(rect);
    params->setContentSizeMM(QSizeF(rect.width() / ppm.width(), rect.height() / ppm.height()));
    m_settings->setPageParams(page, *params);
    if (page == m_pageId) {
      m_uiData.setContentRect(rect);
      m_uiData.setTrim(params->trimMm(), params->untrimmedContentRect());
    }
  }
  return skipped;
}

void OptionsWidget::runGeometry(const std::set<PageId>& pages, const int action) {
  if (!m_geometry || pages.empty()) {
    return;
  }
  m_geometry(pages, action);
  updateGeometryInfo();
  if (m_redetect->isChecked()) {
    for (const PageId& page : pages) {
      std::unique_ptr<Params> params(m_settings->getPageParams(page));
      if (!params) {
        continue;  // no settings yet: the content box is detected anyway
      }
      // As pressing Auto: detection mode Auto and dependencies that force a new detection.
      params->setContentDetectionMode(MODE_AUTO);
      Dependencies deps(params->dependencies());
      deps.setContentDetectionMode(MODE_DISABLED);
      params->setDependencies(deps);
      m_settings->setPageParams(page, *params);
    }
    if (pages.count(m_pageId)) {
      m_contentAutoRequested = true;
    }
  }
  emit invalidateAllThumbnails();
  if (pages.count(m_pageId)) {
    emit reloadRequested();
  }
}

void OptionsWidget::updateGeometryInfo() {
  if (m_editInDeskew) {
    QAction* toDeskew = nullptr;
    for (QWidget* top : QApplication::topLevelWidgets())
      if (!toDeskew)
        toDeskew = top->findChild<QAction*>("actionSwitchFilter3");
    QStringList keys;  // the stage has two: its letter and Ctrl+3
    if (toDeskew)
      for (const QKeySequence& sequence : toDeskew->shortcuts())
        keys << sequence.toString(QKeySequence::NativeText);
    const QString key = keys.join(tr(" or "));
    m_editInDeskew->setText(QStringLiteral("<a href=\"#deskew\">%1</a>").arg(tr("Edit in Deskew"))
                            + (key.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(key)));
  }
  if (m_geometryValues)
    m_geometryValues->setText(m_geometryInfo && !m_pageId.isNull() ? m_geometryInfo(m_pageId) : QString());
}

namespace {
// One input lock per panel (1.0.91), made on first use.
PanelInputLock* inputLock(QObject* panel) {
  if (auto* found = panel->findChild<QObject*>(QStringLiteral("panelInputLock"), Qt::FindDirectChildrenOnly))
    return static_cast<PanelInputLock*>(found);
  auto* lock = new PanelInputLock(panel);
  lock->setObjectName(QStringLiteral("panelInputLock"));
  return lock;
}
}  // namespace

void OptionsWidget::preUpdateUI(const PageInfo& pageInfo) {
  auto block = m_connectionManager.getScopedBlock();

  const bool refreshingContentBox = m_contentAutoRequested && pageInfo.id() == m_pageId;
  m_contentAutoRequested = false;
  m_showBusyOptions.stop();
  // Keep the sidebar painted during a quick same-page detection. The inputs
  // still lock immediately, and slower detections show the disabled state.
  setBoxesUpdatesEnabled(!refreshingContentBox);
  if (refreshingContentBox) {
    m_showBusyOptions.start(180);
  }
  m_pageId = pageInfo.id();
  updateGeometryInfo();
  m_reference->setChecked(!m_getReference || m_getReference(m_pageId));
  m_dpi = pageInfo.metadata().dpi();

  inputLock(this)->lock({contentBoxGroup, pageBoxGroup});  // looks final at once (1.0.91)

  if (!refreshingContentBox) {
    pageDetectOptions->hide();
    fineTuneBtn->hide();
    dimensionsWidget->hide();
  }

  onUnitsChanged(UnitsProvider::getInstance().getUnits());
}

void OptionsWidget::postUpdateUI(const UiData& uiData) {
  auto block = m_connectionManager.getScopedBlock();

  m_uiData = uiData;

  updateContentModeIndication(uiData.contentDetectionMode());
  updatePageModeIndication(uiData.pageDetectionMode());

  inputLock(this)->unlock();
  contentBoxGroup->setEnabled(true);
  pageBoxGroup->setEnabled(true);

  updatePageDetectOptionsDisplay();
  updatePageRectSize(m_uiData.pageRect().size());
  showTrim(uiData.trimMm());
  m_showBusyOptions.stop();
  setBoxesUpdatesEnabled(true);
}

void OptionsWidget::manualContentRectSet(const QRectF& contentRect) {
  m_uiData.setContentRect(contentRect);
  // A box drawn or resized by hand replaces the trim.
  m_uiData.setTrim(Margins(), QRectF());
  showTrim(Margins());
  m_uiData.setContentDetectionMode(MODE_MANUAL);
  updateContentModeIndication(MODE_MANUAL);

  commitCurrentParams();

  emit invalidateThumbnail(m_pageId);
}

void OptionsWidget::manualPageRectSet(const QRectF& pageRect) {
  m_uiData.setPageRect(pageRect);
  m_uiData.setPageDetectionMode(MODE_MANUAL);
  updatePageModeIndication(MODE_MANUAL);
  updatePageDetectOptionsDisplay();
  updatePageRectSize(pageRect.size());

  commitCurrentParams();

  emit invalidateThumbnail(m_pageId);
}

void OptionsWidget::updatePageRectSize(const QSizeF& size) {
  auto block = m_connectionManager.getScopedBlock();

  double width = size.width();
  double height = size.height();
  UnitsProvider::getInstance().convertFrom(width, height, PIXELS, m_dpi);

  widthSpinBox->setValue(width);
  heightSpinBox->setValue(height);
}

void OptionsWidget::contentDetectToggled(const AutoManualMode mode) {
  if (mode == MODE_AUTO) {
    m_contentAutoRequested = true;
    // Pressing Auto explicitly requests a new detection, even on an Auto page.
    auto deps = m_uiData.dependencies();
    deps.setContentDetectionMode(MODE_DISABLED);
    m_uiData.setDependencies(deps);
  }
  if (mode == MODE_DISABLED) {
    m_uiData.setTrim(Margins(), QRectF());
    showTrim(Margins());
  }
  m_uiData.setContentDetectionMode(mode);
  commitCurrentParams();

  if (mode != MODE_MANUAL) {
    emit reloadRequested();
  }
}

void OptionsWidget::pageDetectToggled(const AutoManualMode mode) {
  const bool needUpdateState = ((mode == MODE_MANUAL) && (m_uiData.pageDetectionMode() == MODE_DISABLED));

  m_uiData.setPageDetectionMode(mode);
  updatePageDetectOptionsDisplay();
  commitCurrentParams();

  if (mode != MODE_MANUAL) {
    emit reloadRequested();
  } else if (needUpdateState) {
    emit pageRectStateChanged(true);
    emit invalidateThumbnail(m_pageId);
  }
}

void OptionsWidget::fineTuningChanged(bool checked) {
  m_uiData.setFineTuneCornersEnabled(checked);
  commitCurrentParams();
  if (m_uiData.pageDetectionMode() == MODE_AUTO) {
    emit reloadRequested();
  }
}

void OptionsWidget::updateContentModeIndication(const AutoManualMode mode) {
  switch (mode) {
    case MODE_AUTO:
      contentDetectAutoBtn->setChecked(true);
      break;
    case MODE_MANUAL:
      contentDetectManualBtn->setChecked(true);
      break;
    case MODE_DISABLED:
      contentDetectDisableBtn->setChecked(true);
      break;
  }
}

void OptionsWidget::updatePageModeIndication(const AutoManualMode mode) {
  switch (mode) {
    case MODE_AUTO:
      pageDetectAutoBtn->setChecked(true);
      break;
    case MODE_MANUAL:
      pageDetectManualBtn->setChecked(true);
      break;
    case MODE_DISABLED:
      pageDetectDisableBtn->setChecked(true);
      break;
  }
}

void OptionsWidget::updatePageDetectOptionsDisplay() {
  fineTuneBtn->setChecked(m_uiData.isFineTuningCornersEnabled());
  pageDetectOptions->setVisible(m_uiData.pageDetectionMode() != MODE_DISABLED);
  fineTuneBtn->setVisible(m_uiData.pageDetectionMode() == MODE_AUTO);
  dimensionsWidget->setVisible(m_uiData.pageDetectionMode() == MODE_MANUAL);
}

void OptionsWidget::dimensionsChangedLocally(double) {
  double widthSpinBoxValue = widthSpinBox->value();
  double heightSpinBoxValue = heightSpinBox->value();
  UnitsProvider::getInstance().convertTo(widthSpinBoxValue, heightSpinBoxValue, PIXELS, m_dpi);

  QRectF newPageRect = m_uiData.pageRect();
  newPageRect.setSize(QSizeF(widthSpinBoxValue, heightSpinBoxValue));

  emit pageRectChangedLocally(newPageRect);
}

void OptionsWidget::commitCurrentParams() {
  updateDependenciesIfNecessary();

  Params params(m_uiData.contentRect(), m_uiData.contentSizeMM(), m_uiData.pageRect(), m_uiData.dependencies(),
                m_uiData.contentDetectionMode(), m_uiData.pageDetectionMode(), m_uiData.isFineTuningCornersEnabled());
  params.setTrim(m_uiData.trimMm(), m_uiData.untrimmedContentRect());
  m_settings->setPageParams(m_pageId, params);
}

void OptionsWidget::updateDependenciesIfNecessary() {
  // On switching to manual mode the page dependencies isn't updated
  // as Task::process isn't called, so we need to update it manually.
  if (!(m_uiData.contentDetectionMode() == MODE_MANUAL || m_uiData.pageDetectionMode() == MODE_MANUAL)) {
    return;
  }

  Dependencies deps = m_uiData.dependencies();
  if (m_uiData.contentDetectionMode() == MODE_MANUAL) {
    deps.setContentDetectionMode(MODE_MANUAL);
  }
  if (m_uiData.pageDetectionMode() == MODE_MANUAL) {
    deps.setPageDetectionMode(MODE_MANUAL);
  }
  m_uiData.setDependencies(deps);
}

void OptionsWidget::setBoxesUpdatesEnabled(const bool enabled) {
  for (QWidget* section : {m_pageBoxSection, m_contentBoxSection}) {
    if (section)
      section->setUpdatesEnabled(enabled);
  }
}

void OptionsWidget::showApplyBoxDialog(const bool pageBox) {
  auto* dialog = new ApplyDialog(this, m_pageId, m_pageSelectionAccessor);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->limitTo(pageBox);
  connect(dialog, SIGNAL(applySelection(const std::set<PageId>&, bool, bool)), this,
          SLOT(applySelection(const std::set<PageId>&, bool, bool)));
  dialog->show();
}

void OptionsWidget::showApplyToDialog() {
  auto* dialog = new ApplyDialog(this, m_pageId, m_pageSelectionAccessor);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  connect(dialog, SIGNAL(applySelection(const std::set<PageId>&, bool, bool)), this,
          SLOT(applySelection(const std::set<PageId>&, bool, bool)));
  dialog->show();
}

void OptionsWidget::applySelection(const std::set<PageId>& pages, const bool applyContentBox, const bool applyPageBox) {
  if (pages.empty()) {
    return;
  }

  const Params params(m_uiData.contentRect(), m_uiData.contentSizeMM(), m_uiData.pageRect(), Dependencies(),
                      m_uiData.contentDetectionMode(), m_uiData.pageDetectionMode(),
                      m_uiData.isFineTuningCornersEnabled());

  for (const PageId& pageId : pages) {
    if (m_pageId == pageId) {
      continue;
    }

    Params newParams(params);
    std::unique_ptr<Params> oldParams = m_settings->getPageParams(pageId);
    if (oldParams) {
      if (newParams.pageDetectionMode() == MODE_MANUAL) {
        if (!applyPageBox) {
          newParams.setPageRect(oldParams->pageRect());
        } else {
          QRectF correctedPageRect = newParams.pageRect();
          const QRectF sourceImageRect = newParams.dependencies().rotatedPageOutline().boundingRect();
          const QRectF currentImageRect = oldParams->dependencies().rotatedPageOutline().boundingRect();
          if (sourceImageRect.isValid() && currentImageRect.isValid()) {
            correctedPageRect.translate((currentImageRect.width() - sourceImageRect.width()) / 2,
                                        (currentImageRect.height() - sourceImageRect.height()) / 2);
            newParams.setPageRect(correctedPageRect);
          }
        }
      }
      if (newParams.contentDetectionMode() == MODE_MANUAL) {
        if (!applyContentBox) {
          newParams.setContentRect(oldParams->contentRect());
        } else if (!newParams.contentRect().isEmpty()) {
          QRectF correctedContentRect = newParams.contentRect();
          const QRectF& sourcePageRect = m_uiData.pageRect();
          const QRectF& newPageRect = newParams.pageRect();
          correctedContentRect.translate(newPageRect.x() - sourcePageRect.x(), newPageRect.y() - sourcePageRect.y());
          newParams.setContentRect(correctedContentRect);
        }
      }
    }

    if (applyContentBox) {
      // The copied box comes with this page's trim; an Auto box is trimmed again after detection.
      QRectF untrimmed = m_uiData.untrimmedContentRect();
      if (oldParams && !untrimmed.isEmpty()) {
        untrimmed.translate(newParams.pageRect().topLeft() - m_uiData.pageRect().topLeft());
      }
      newParams.setTrim(m_uiData.trimMm(), untrimmed);
    } else if (oldParams) {
      newParams.setTrim(oldParams->trimMm(), oldParams->untrimmedContentRect());
    }

    if (applyContentBox && newParams.contentDetectionMode() == MODE_AUTO) {
      newParams.setDependencies(
          Dependencies(QPolygonF(), MODE_DISABLED, newParams.pageDetectionMode(), newParams.isFineTuningEnabled()));
    }

    m_settings->setPageParams(pageId, newParams);
  }

  if (pages.size() > 1) {
    emit invalidateAllThumbnails();
  } else {
    for (const PageId& pageId : pages) {
      emit invalidateThumbnail(pageId);
    }
  }

  emit reloadRequested();
}  // OptionsWidget::applySelection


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

  widthSpinBox->setDecimals(decimals);
  widthSpinBox->setSingleStep(step);
  heightSpinBox->setDecimals(decimals);
  heightSpinBox->setSingleStep(step);

  updatePageRectSize(m_uiData.pageRect().size());
}

#define CONNECT(...) m_connectionManager.addConnection(connect(__VA_ARGS__))

void OptionsWidget::setupUiConnections() {
  CONNECT(widthSpinBox, SIGNAL(valueChanged(double)), this, SLOT(dimensionsChangedLocally(double)));
  CONNECT(heightSpinBox, SIGNAL(valueChanged(double)), this, SLOT(dimensionsChangedLocally(double)));
  CONNECT(contentDetectAutoBtn, &QPushButton::pressed, this,
          boost::bind(&OptionsWidget::contentDetectToggled, this, MODE_AUTO));
  CONNECT(contentDetectManualBtn, &QPushButton::pressed, this,
          boost::bind(&OptionsWidget::contentDetectToggled, this, MODE_MANUAL));
  CONNECT(contentDetectDisableBtn, &QPushButton::pressed, this,
          boost::bind(&OptionsWidget::contentDetectToggled, this, MODE_DISABLED));
  CONNECT(pageDetectAutoBtn, &QPushButton::pressed, this,
          boost::bind(&OptionsWidget::pageDetectToggled, this, MODE_AUTO));
  CONNECT(pageDetectManualBtn, &QPushButton::pressed, this,
          boost::bind(&OptionsWidget::pageDetectToggled, this, MODE_MANUAL));
  CONNECT(pageDetectDisableBtn, &QPushButton::pressed, this,
          boost::bind(&OptionsWidget::pageDetectToggled, this, MODE_DISABLED));
  CONNECT(fineTuneBtn, SIGNAL(toggled(bool)), this, SLOT(fineTuningChanged(bool)));
  // applyToBtn (Content Box Apply to…) is connected in the constructor (1.0.60).
}

#undef CONNECT


/*========================= OptionsWidget::UiData ======================*/

OptionsWidget::UiData::UiData()
    : m_contentDetectionMode(MODE_AUTO), m_pageDetectionMode(MODE_DISABLED), m_fineTuneCornersEnabled(false) {}

OptionsWidget::UiData::~UiData() = default;
}  // namespace select_content
