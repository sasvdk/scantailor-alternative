// Copyright (C) 2026  ScanTailor Alternative contributors
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "OutputTabBar.h"

#include <QButtonGroup>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

namespace output {
namespace tabbar {
namespace {
// Compact geometry shared by every bar (pixels).
constexpr int kTopMargin = 3;
constexpr int kBottomMargin = 4;
constexpr int kSpacing = 3;
// One style for every Output tab bar. Palette roles keep it right in light and dark schemes.
QString barStyle(const QString& barName) {
  return QStringLiteral(
             "#%1 { background: palette(window); border-bottom: 1px solid palette(mid); }"
             "#%1 QToolButton { padding: 3px 10px; border: 1px solid palette(mid); border-radius: 4px;"
             " background: palette(button); color: palette(button-text); }"
             "#%1 QToolButton:hover { border-color: palette(highlight); }"
             "#%1 QToolButton:checked { background: palette(highlight); color: palette(highlighted-text);"
             " border-color: palette(highlight); }"
             "#%1 QToolButton:disabled { color: palette(mid); }"
             "#%1 QToolButton[segment=\"true\"] { border-radius: 0; }"
             "#%1 QToolButton[segment=\"first\"] { border-top-right-radius: 0; border-bottom-right-radius: 0; }"
             "#%1 QToolButton[segment=\"last\"] { border-top-left-radius: 0; border-bottom-left-radius: 0; }"
             "#%1 QToolButton[popupMode=\"1\"] { padding-right: 22px; }"
             "#%1 QLabel[role=\"hint\"] { color: palette(placeholder-text); }")
      .arg(barName);
}
}  // namespace

Parts create(QWidget* parent,
             const QString& barName,
             const QString& rowName,
             const QString& scrollName,
             const QString& hintName,
             const QString& hint) {
  Parts parts;
  parts.bar = new QWidget(parent);
  parts.bar->setObjectName(barName);
  parts.bar->setAttribute(Qt::WA_StyledBackground, true);
  parts.bar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  parts.bar->setStyleSheet(barStyle(barName));
  auto* layout = new QVBoxLayout(parts.bar);
  layout->setContentsMargins(12, kTopMargin, 12, kBottomMargin);
  layout->setSpacing(kSpacing);

  auto* row = new QWidget(parts.bar);
  row->setObjectName(rowName);
  parts.row = new QHBoxLayout(row);
  parts.row->setContentsMargins(0, 0, 0, 0);
  parts.row->setSpacing(8);
  parts.row->setSizeConstraint(QLayout::SetMinimumSize);
  auto* scroll = new QScrollArea(parts.bar);
  scroll->setObjectName(scrollName);
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setWidgetResizable(true);
  scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  scroll->setWidget(row);
  scroll->setFocusPolicy(
      Qt::NoFocus);  // (1.0.93) the scroll area itself was an empty Tab stop; its buttons scroll into view when focused
  scroll->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  layout->addWidget(scroll);

  parts.hint = new QLabel(hint, parts.bar);
  parts.hint->setObjectName(hintName);
  parts.hint->setProperty("role", "hint");
  parts.hint->setWordWrap(false);
  parts.hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  layout->addWidget(parts.hint);
  return parts;
}

void finish(QWidget* bar) {
  bar->ensurePolished();
  const QFontMetrics metrics(bar->font());
  // Button text plus 3 px padding and a 1 px border above and below.
  const int controlHeight = metrics.height() + 8;
  auto* scroll = bar->findChild<QScrollArea*>();
  QWidget* row = scroll ? scroll->widget() : nullptr;
  if (!scroll || !row || !row->layout()) {
    return;
  }
  QLayout* layout = row->layout();
  for (int i = 0; i < layout->count(); ++i) {
    if (QWidget* widget = layout->itemAt(i)->widget()) {
      widget->setFixedHeight(controlHeight);
      // Segmented groups: their buttons fill the group's height.
      for (auto* button : widget->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly)) {
        button->setFixedHeight(controlHeight);
      }
    }
  }
  row->setFixedHeight(controlHeight);
  layout->invalidate();
  scroll->setFixedHeight(controlHeight);
  int hintHeight = 0;
  for (auto* label : bar->findChildren<QLabel*>(QString(), Qt::FindDirectChildrenOnly)) {
    if (label->property("role").toString() == QLatin1String("hint")) {
      hintHeight = metrics.height() + 2;
      label->setFixedHeight(hintHeight);
    }
  }
  bar->setFixedHeight(kTopMargin + controlHeight + (hintHeight ? kSpacing + hintHeight : 0) + kBottomMargin);
}

QToolButton* button(QWidget* parent, const QString& text, const QString& toolTip) {
  auto* b = new QToolButton(parent);
  b->setText(text);
  b->setToolTip(toolTip);
  b->setToolButtonStyle(Qt::ToolButtonTextOnly);
  b->setCursor(Qt::PointingHandCursor);
  return b;
}

QLabel* caption(QWidget* parent, const QString& text) {
  return new QLabel(text, parent);
}

QWidget* group(QWidget* parent,
               const QStringList& labels,
               const QStringList& toolTips,
               const int current,
               const std::function<void(int)>& chosen,
               std::vector<QToolButton*>* buttons) {
  auto* box = new QWidget(parent);
  auto* layout = new QHBoxLayout(box);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  auto* exclusive = new QButtonGroup(box);
  for (int i = 0; i < labels.size(); ++i) {
    QToolButton* b = button(box, labels[i], i < toolTips.size() ? toolTips[i] : QString());
    b->setCheckable(true);
    b->setChecked(i == current);
    b->setProperty("segment", labels.size() == 1       ? "single"
                              : i == 0                 ? "first"
                              : i == labels.size() - 1 ? "last"
                                                       : "true");
    exclusive->addButton(b, i);
    layout->addWidget(b);
    if (buttons) {
      buttons->push_back(b);
    }
  }
  QObject::connect(exclusive, &QButtonGroup::idClicked, box, [chosen](int id) {
    if (chosen) {
      chosen(id);
    }
  });
  return box;
}
}  // namespace tabbar
}  // namespace output
