// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Long tooltips as short lines (1.0.66). Qt shows a plain-text tooltip on one line, however long.
// This app-wide filter shows a long plain tooltip (a widget's or a tab's) broken at word
// boundaries into lines of about 60 characters. The tooltip strings themselves are unchanged.
#include <QApplication>
#include <QHelpEvent>
#include <QTabBar>
#include <QToolTip>
#include <QWidget>

namespace wrapped_tooltips {
constexpr int kLongTip = 70;  // plain tooltips with a line longer than this are wrapped
constexpr int kLine = 60;     // target line length

// Breaks each line of the plain text at word boundaries; existing line breaks are kept.
inline QString wrapped(const QString& plain) {
  QStringList out;
  for (const QString& paragraph : plain.split(QLatin1Char('\n'))) {
    QString line;
    for (const QString& word : paragraph.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
      if (!line.isEmpty() && line.size() + 1 + word.size() > kLine) {
        out << line;
        line.clear();
      }
      line += (line.isEmpty() ? QString() : QStringLiteral(" ")) + word;
    }
    out << line;
  }
  return out.join(QLatin1Char('\n'));
}

inline bool tooLong(const QString& text) {
  for (const QString& line : text.split(QLatin1Char('\n')))
    if (line.size() > kLongTip)
      return true;
  return false;
}

class Filter : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* watched, QEvent* event) override {
    if (event->type() != QEvent::ToolTip)
      return QObject::eventFilter(watched, event);
    auto* widget = qobject_cast<QWidget*>(watched);
    if (!widget)
      return false;
    auto* help = static_cast<QHelpEvent*>(event);
    QString text = widget->toolTip();
    QRect area;
    if (auto* tabs = qobject_cast<QTabBar*>(widget)) {
      const int tab = tabs->tabAt(help->pos());
      if (tab < 0)
        return false;
      text = tabs->tabToolTip(tab);
      area = tabs->tabRect(tab);
    }
    if (!tooLong(text) || Qt::mightBeRichText(text))
      return false;  // Qt's own handling
    QToolTip::showText(help->globalPos(), wrapped(text), widget, area, widget->toolTipDuration());
    return true;
  }
};

// Installs the filter once for the whole application.
inline void install() {
  static bool done = false;
  if (done || !qApp)
    return;
  done = true;
  qApp->installEventFilter(new Filter(qApp));
}
}  // namespace wrapped_tooltips
