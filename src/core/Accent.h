// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_ACCENT_H_
#define SCANTAILOR_CORE_ACCENT_H_

#include <algorithm>

#include <QColor>
#include <QGuiApplication>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QString>

#include "ColorSchemeManager.h"

// The teal accent of STA's look (1.0.40), from the colour scheme (dark or light), and the
// small icons drawn in it.
namespace accent {
inline QColor param(const char* name, const QColor& fallback) {
  return ColorSchemeManager::instance().getColorParam(QString::fromLatin1(name), fallback);
}
// Text and thin lines on the window colour (section titles, links, chevrons).
inline QColor text() {
  return param("AccentText", QColor(0x8f, 0xda, 0xda));
}
// Filled marks: checked boxes, the selected stage bar, the Go button, outlines, progress.
inline QColor mark() {
  return param("AccentMark", QColor(0x46, 0xb3, 0xb8));
}
inline QColor markHover() {
  return param("AccentMarkHover", QColor(0x5c, 0xc4, 0xc8));
}
inline QColor markPressed() {
  return param("AccentMarkPressed", QColor(0x3a, 0x9e, 0xa3));
}
// A glyph drawn on a mark (tick, play triangle).
inline QColor onMark() {
  return param("AccentOnMark", QColor(0x12, 0x30, 0x2f));
}
// A selected row or item.
inline QColor tint() {
  return param("AccentTint", QColor(0x3f, 0x5a, 0x5c));
}

// A pixmap pair (1x and 2x) for crisp drawing at any display scale.
template <typename Draw>
void addDrawn(QIcon& icon, const QSize& size, QIcon::Mode mode, Draw draw) {
  for (const qreal scale : {1.0, 2.0}) {
    QPixmap pixmap(size * scale);
    pixmap.setDevicePixelRatio(scale);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    draw(p);
    p.end();
    icon.addPixmap(pixmap, mode);
  }
}
template <typename Draw>
QIcon drawnIcon(const QSize& size, Draw draw) {
  QIcon icon;
  addDrawn(icon, size, QIcon::Normal, draw);
  return icon;
}

// The section chevron: pointing down when the section is open, right when it is closed.
inline QIcon chevron(bool open, const QColor& color, int side = 10) {
  QIcon icon;
  auto drawIn = [&](const QColor& c) {
    return [&, c](QPainter& p) {
      const qreal s = side;
      QPainterPath path;
      if (open) {
        path.moveTo(s * 0.18, s * 0.36);
        path.lineTo(s * 0.5, s * 0.68);
        path.lineTo(s * 0.82, s * 0.36);
      } else {
        path.moveTo(s * 0.36, s * 0.18);
        path.lineTo(s * 0.68, s * 0.5);
        path.lineTo(s * 0.36, s * 0.82);
      }
      p.setPen(QPen(c, std::max<qreal>(1.4, s * 0.15), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      p.setBrush(Qt::NoBrush);
      p.drawPath(path);
    };
  };
  addDrawn(icon, QSize(side, side), QIcon::Normal, drawIn(color));
  // An unavailable section: its chevron in the scheme's grey for disabled text.
  addDrawn(icon, QSize(side, side), QIcon::Disabled,
           drawIn(QGuiApplication::palette().color(QPalette::Disabled, QPalette::WindowText)));
  return icon;
}

// The stage list's Go button: a pill in the accent with a play triangle.
inline QSize goButtonSize() {
  return QSize(26, 18);
}
inline QIcon goIcon(const QColor& fill) {
  const QSize size = goButtonSize();
  const QColor glyph = onMark();
  return drawnIcon(size, [&](QPainter& p) {
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawRoundedRect(QRectF(0.5, 0.5, size.width() - 1.0, size.height() - 1.0), (size.height() - 1.0) / 2,
                      (size.height() - 1.0) / 2);
    QPainterPath triangle;
    const qreal cx = size.width() / 2.0 + 1, cy = size.height() / 2.0;
    triangle.moveTo(cx - 3.5, cy - 4.5);
    triangle.lineTo(cx + 4.0, cy);
    triangle.lineTo(cx - 3.5, cy + 4.5);
    triangle.closeSubpath();
    p.setBrush(glyph);
    p.drawPath(triangle);
  });
}
}  // namespace accent

#endif  // SCANTAILOR_CORE_ACCENT_H_
