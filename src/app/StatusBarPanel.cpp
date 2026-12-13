// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "StatusBarPanel.h"

#include <core/IconProvider.h>

#include <QtCore/QFileInfo>
#include <QtCore/QDir>
#include <cmath>
#include <QMouseEvent>
#include <QApplication>
#include <QGridLayout>
#include <QScreen>
#include <QGuiApplication>
#include <QFrame>
#include <QLocale>
#include "UnitsConverter.h"

#include "ImageViewInfoProvider.h"
#include "PageId.h"
#include "UnitsProvider.h"

StatusBarPanel::StatusBarPanel() {
  ui.setupUi(this);
  qApp->installEventFilter(this);
  ui.physSizeLabel->installEventFilter(this);
  ui.physSizeLabel->setCursor(Qt::PointingHandCursor);
  ui.physSizeLabel->setToolTip(
      tr("Press and hold to see page dimensions in pixels, millimeters, centimeters and inches."));
  ui.physSizeLabel->setAccessibleName(tr("Page dimensions"));
}

void StatusBarPanel::onMousePosChanged(const QPointF& mousePos) {
  StatusBarPanel::m_mousePos = mousePos;
  mousePosChanged();
}

void StatusBarPanel::onPhysSizeChanged(const QSizeF& physSize) {
  hideDimensionsPopup();
  StatusBarPanel::m_physSize = physSize;
  physSizeChanged();
}

void StatusBarPanel::onDpiChanged(const Dpi& dpi) {
  hideDimensionsPopup();
  StatusBarPanel::m_dpi = dpi;
  physSizeChanged();
}

void StatusBarPanel::onImageViewInfoProviderStopped() {
  hideDimensionsPopup();
  m_dpi = Dpi();
  onMousePosChanged(QPointF());
  onPhysSizeChanged(QSizeF());
}

void StatusBarPanel::updatePage(int pageNumber, size_t pageCount, const PageId& pageId) {
  ui.pageNoLabel->setText(tr("Page %1 of %2").arg(pageNumber).arg(pageCount));
  ui.pageNoLabel->setVisible(true);

  QString pageFileInfo = QFileInfo(pageId.imageId().filePath()).completeBaseName();
  if (pageFileInfo.size() > 15) {
    pageFileInfo = QString::fromUtf8("\u2026") + pageFileInfo.right(14);
  }
  if (pageId.subPage() != PageId::SINGLE_PAGE) {
    pageFileInfo = pageFileInfo.right(11) + ((pageId.subPage() == PageId::LEFT_PAGE) ? tr(" [L]") : tr(" [R]"));
  }

  ui.pageInfoLine->setVisible(true);
  ui.pageInfoLabel->setText(pageFileInfo);
  // The file name is not a page number: the tooltip says what it is (1.0.65).
  ui.pageInfoLabel->setToolTip(tr("Source file: %1").arg(QDir::toNativeSeparators(pageId.imageId().filePath())));
  ui.pageInfoLabel->setVisible(true);
}

namespace {
inline void clearAndHideLabel(QLabel* widget) {
  widget->clear();
  widget->hide();
}
}  // namespace

void StatusBarPanel::clear() {
  hideDimensionsPopup();
  clearAndHideLabel(ui.mousePosLabel);
  clearAndHideLabel(ui.physSizeLabel);
  clearAndHideLabel(ui.pageNoLabel);
  clearAndHideLabel(ui.pageInfoLabel);
  clearAndHideLabel(ui.zoneModeLabel);

  ui.mousePosLine->setVisible(false);
  ui.physSizeLine->setVisible(false);
  ui.pageInfoLine->setVisible(false);
  ui.zoneModeLine->setVisible(false);
}

void StatusBarPanel::onUnitsChanged(Units) {
  mousePosChanged();
  physSizeChanged();
}

void StatusBarPanel::mousePosChanged() {
  if (!m_mousePos.isNull() && !m_dpi.isNull()) {
    double x = m_mousePos.x();
    double y = m_mousePos.y();
    UnitsProvider::getInstance().convertFrom(x, y, PIXELS, m_dpi);

    switch (UnitsProvider::getInstance().getUnits()) {
      case PIXELS:
      case MILLIMETRES:
        x = std::ceil(x);
        y = std::ceil(y);
        break;
      default:
        x = std::ceil(x * 10) / 10;
        y = std::ceil(y * 10) / 10;
        break;
    }

    ui.mousePosLine->setVisible(true);
    ui.mousePosLabel->setText(QString("%1, %2").arg(x).arg(y));
    ui.mousePosLabel->setVisible(true);
  } else {
    clearAndHideLabel(ui.mousePosLabel);
    ui.mousePosLine->setVisible(false);
  }
}

void StatusBarPanel::physSizeChanged() {
  if (!m_physSize.isNull() && !m_dpi.isNull()) {
    double width = m_physSize.width();
    double height = m_physSize.height();
    UnitsProvider::getInstance().convertFrom(width, height, PIXELS, m_dpi);

    const Units units = UnitsProvider::getInstance().getUnits();
    switch (units) {
      case PIXELS:
        width = std::round(width);
        height = std::round(height);
        break;
      case MILLIMETRES:
        width = std::round(width);
        height = std::round(height);
        break;
      case CENTIMETRES:
        width = std::round(width * 10) / 10;
        height = std::round(height * 10) / 10;
        break;
      case INCHES:
        width = std::round(width * 10) / 10;
        height = std::round(height * 10) / 10;
        break;
    }

    ui.physSizeLine->setVisible(true);
    ui.physSizeLabel->setText(QString("%1 × %2 %3").arg(width).arg(height).arg(unitsToLocalizedString(units)));
    ui.physSizeLabel->setVisible(true);
  } else {
    clearAndHideLabel(ui.physSizeLabel);
    ui.physSizeLine->setVisible(false);
  }
}

void StatusBarPanel::onZoneModeChanged(ZoneCreationMode mode) {
  switch (mode) {
    case ZoneCreationMode::RECTANGULAR:
      ui.zoneModeLabel->setPixmap(IconProvider::getInstance().getIcon("rectangular-zone-mode").pixmap(16, 16));
      break;
    case ZoneCreationMode::LASSO:
      ui.zoneModeLabel->setPixmap(IconProvider::getInstance().getIcon("lasso-zone-mode").pixmap(16, 16));
      break;
    case ZoneCreationMode::POLYGONAL:
      ui.zoneModeLabel->setPixmap(IconProvider::getInstance().getIcon("polygonal-zone-mode").pixmap(16, 16));
      break;
  }
  ui.zoneModeLabel->setVisible(true);
  ui.zoneModeLine->setVisible(true);
}

void StatusBarPanel::onZoneModeProviderStopped() {
  clearAndHideLabel(ui.zoneModeLabel);
  ui.zoneModeLine->setVisible(false);
}

bool StatusBarPanel::eventFilter(QObject* watched, QEvent* event) {
  if (m_dimensionsHeld
      && (event->type() == QEvent::ApplicationDeactivate
          || (watched == window() && event->type() == QEvent::WindowDeactivate)))
    hideDimensionsPopup();
  if (watched == ui.physSizeLabel) {
    if (event->type() == QEvent::MouseButtonPress && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) {
      if (m_physSize.width() > 0 && m_physSize.height() > 0 && !m_dpi.isNull()) {
        m_dimensionsHeld = true;
        showDimensionsPopup();
        ui.physSizeLabel->grabMouse();
      }
      return true;
    }
    if (event->type() == QEvent::MouseButtonRelease && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) {
      hideDimensionsPopup();
      return true;
    }
    if (event->type() == QEvent::Hide)
      hideDimensionsPopup();
  }
  return QWidget::eventFilter(watched, event);
}
void StatusBarPanel::hideDimensionsPopup() {
  if (m_dimensionsHeld) {
    m_dimensionsHeld = false;
    if (QWidget::mouseGrabber() == ui.physSizeLabel)
      ui.physSizeLabel->releaseMouse();
  }
  if (m_dimensionsPopup)
    m_dimensionsPopup->hide();
}
void StatusBarPanel::showDimensionsPopup() {
  delete m_dimensionsPopup;
  auto* popup = new QFrame(this, Qt::ToolTip);
  m_dimensionsPopup = popup;
  popup->setObjectName("pageDimensionsPopup");
  popup->setFrameShape(QFrame::StyledPanel);
  popup->setAttribute(Qt::WA_ShowWithoutActivating);
  auto* grid = new QGridLayout(popup);
  grid->setContentsMargins(14, 8, 14, 8);
  grid->setHorizontalSpacing(4);
  grid->setVerticalSpacing(2);
  const Units types[] = {PIXELS, MILLIMETRES, CENTIMETRES, INCHES};
  const QString names[] = {tr("Pixels"), tr("Millimeters"), tr("Centimeters"), tr("Inches")};
  for (int i = 0; i < 4; ++i) {
    double width = m_physSize.width(), height = m_physSize.height();
    UnitsConverter(m_dpi).convert(width, height, PIXELS, types[i]);
    const int precision = i == 0 ? 0 : (i == 1 ? 2 : 3);
    auto* label = new QLabel(names[i] + QStringLiteral(":"), popup);
    label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    grid->addWidget(label, i, 0);
    auto* value = new QLabel(
        QLocale().toString(width, 'f', precision) + QStringLiteral(" × ") + QLocale().toString(height, 'f', precision),
        popup);
    value->setObjectName(QString("dimensionValue%1").arg(i));
    value->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    grid->addWidget(value, i, 1);
  }
  popup->adjustSize();
  const auto anchor = ui.physSizeLabel->mapToGlobal(QPoint(0, 0));
  QPoint position(anchor.x(), anchor.y() - popup->height() - 4);
  if (auto* screen = QGuiApplication::screenAt(anchor)) {
    const auto area = screen->availableGeometry();
    position.setX(qBound(area.left(), position.x(), qMax(area.left(), area.right() - popup->width() + 1)));
    position.setY(qBound(area.top(), position.y(), qMax(area.top(), area.bottom() - popup->height() + 1)));
  }
  popup->move(position);
  popup->show();
}
