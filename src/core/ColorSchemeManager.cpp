// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "ColorSchemeManager.h"

#include <QApplication>
#include <QAbstractSpinBox>
#include <QMenu>
#include <QPaintEvent>
#include <QPainter>
#include <QProxyStyle>
#include <QWidget>
#include <cmath>

namespace {
// Shift (not Qt's default Ctrl) makes a spin box arrow click, wheel notch or Up/Down key move ten steps (1.0.70).
class ShiftStepStyle : public QProxyStyle {
 public:
  using QProxyStyle::QProxyStyle;

  int styleHint(StyleHint hint,
                const QStyleOption* option,
                const QWidget* widget,
                QStyleHintReturn* returnData) const override {
    if (hint == SH_SpinBox_StepModifier) {
      return Qt::ShiftModifier;
    }
    return QProxyStyle::styleHint(hint, option, widget, returnData);
  }

  using QProxyStyle::polish;

  // Menu dividers (1.0.94): see MenuDividers below.
  void polish(QWidget* widget) override;
  void unpolish(QWidget* widget) override;
  using QProxyStyle::unpolish;
};

// Menu dividers (1.0.94). The style sheet filled a 1 px high box, which at 125 % or 150 % display
// scaling covers 1 or 2 screen pixels depending on where the divider sits, so one divider in the
// File menu looked thicker. Qt's style sheet code draws dividers itself and does not ask the app
// style, so the sheet now only sizes the divider and this paints the line after the menu has drawn:
// exactly one screen pixel high, on a whole screen pixel, in the scheme's divider color.
class MenuDividers : public QObject {
 public:
  static MenuDividers& instance() {
    static MenuDividers dividers;
    return dividers;
  }

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override {
    auto* menu = qobject_cast<QMenu*>(watched);
    if (!menu || event->type() != QEvent::Paint || m_painting)
      return false;
    if (!qApp->styleSheet().contains(QLatin1String("QMenu::separator")))
      return false;
    m_painting = true;
    QCoreApplication::sendEvent(menu, event);  // the menu draws itself first
    m_painting = false;
    const QColor window = menu->palette().color(QPalette::Window);
    const QColor line = window.lightness() > 128 ? QColor(0xbf, 0xbf, 0xbf) : QColor(0x38, 0x38, 0x38);
    const qreal ratio = menu->devicePixelRatioF();
    QPainter painter(menu);
    painter.setClipRegion(static_cast<QPaintEvent*>(event)->region());
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(QPen(line, 0));  // cosmetic: one screen pixel at any scale
    for (QAction* action : menu->actions()) {
      if (!action->isSeparator() || !action->isVisible())
        continue;
      const QRectF r = QRectF(menu->actionGeometry(action)).adjusted(5, 0, -5, 0);
      if (r.isEmpty() && r.height() <= 0)
        continue;
      const qreal y = (std::floor((r.top() + r.height() / 2) * ratio) + 0.5) / ratio;
      painter.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    }
    return true;
  }

 private:
  bool m_painting = false;
};

// A spin box reads the step modifier only on a style change, which not every box receives.
void ShiftStepStyle::polish(QWidget* widget) {
  QProxyStyle::polish(widget);
  if (qobject_cast<QAbstractSpinBox*>(widget)) {
    QEvent styleChange(QEvent::StyleChange);
    QCoreApplication::sendEvent(widget, &styleChange);
  }
  if (qobject_cast<QMenu*>(widget))
    widget->installEventFilter(&MenuDividers::instance());
}

void ShiftStepStyle::unpolish(QWidget* widget) {
  if (qobject_cast<QMenu*>(widget))
    widget->removeEventFilter(&MenuDividers::instance());
  QProxyStyle::unpolish(widget);
}
}  // namespace

ColorSchemeManager& ColorSchemeManager::instance() {
  static ColorSchemeManager instance;
  return instance;
}

bool ColorSchemeManager::isDarkPalette(const QPalette& palette) {
  return palette.color(QPalette::Window).lightness() < 128;
}

void ColorSchemeManager::setColorScheme(const ColorScheme& colorScheme) {
  // The proxy takes ownership of the scheme's style; without one it wraps the platform default.
  qApp->setStyle(new ShiftStepStyle(colorScheme.getStyle()));
  if (const QPalette* palette = colorScheme.getPalette()) {
    qApp->setPalette(*palette);
  }
  if (const QString* styleSheet = colorScheme.getStyleSheet()) {
    qApp->setStyleSheet(*styleSheet);
  }
  if (const ColorScheme::ColorParams* colorParams = colorScheme.getColorParams()) {
    m_colorParams = std::make_unique<ColorScheme::ColorParams>(*colorParams);
  }
}

QBrush ColorSchemeManager::getColorParam(const QString& colorParam, const QBrush& defaultBrush) const {
  if (!m_colorParams) {
    return defaultBrush;
  }

  const auto it = m_colorParams->find(colorParam);
  if (it != m_colorParams->end()) {
    return QBrush(it->second, defaultBrush.style());
  } else {
    return defaultBrush;
  }
}

QColor ColorSchemeManager::getColorParam(const QString& colorParam, const QColor& defaultColor) const {
  if (!m_colorParams) {
    return defaultColor;
  }

  const auto it = m_colorParams->find(colorParam);
  if (it != m_colorParams->end()) {
    return it->second;
  } else {
    return defaultColor;
  }
}
