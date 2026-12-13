// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "CollapsibleGroupBox.h"
#include <QTimer>
#include <QApplication>
#include <QCoreApplication>
#include <QGuiApplication>
#include <functional>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QAbstractSpinBox>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QEvent>
#include <algorithm>
#include <vector>

namespace output_section {
// A click on the section title opens or closes the section, like its chevron.
class TitleClick : public QObject {
 public:
  TitleClick(QToolButton* toggle, QObject* parent) : QObject(parent), m_toggle(toggle) {}

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override {
    if (event->type() == QEvent::MouseButtonRelease && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton
        && m_toggle && m_toggle->isVisible() && m_toggle->isEnabled()) {
      m_toggle->click();
      return true;
    }
    return QObject::eventFilter(watched, event);
  }

 private:
  QToolButton* m_toggle;
};

// A section title that may wrap on a narrow panel. Its height hint is for its real width, so a
// title that fits on one line never makes its header taller than the others (1.0.56).
class Title : public QLabel {
 public:
  using QLabel::QLabel;
  QSize sizeHint() const override {
    const QSize hint = QLabel::sizeHint();
    return width() > 0 ? QSize(hint.width(), heightForWidth(width())) : QSize(hint.width(), minimumSizeHint().height());
  }

 protected:
  void resizeEvent(QResizeEvent* event) override {
    QLabel::resizeEvent(event);
    if (heightForWidth(width()) != m_lastHeight) {
      m_lastHeight = heightForWidth(width());
      updateGeometry();
    }
  }

 private:
  int m_lastHeight = -1;
};
}  // namespace output_section

inline QWidget* outputSectionHeader(CollapsibleGroupBox* body, QPushButton* action, QWidget* parent) {
  // The saved open/closed state is restored here, not on the first show: a section that starts
  // closed is first shown by the click that opens it, and restoring then closed it again (1.0.60).
  body->restoreState();
  auto* shell = new QWidget(parent);
  shell->setObjectName(body->objectName() + "Section");
  shell->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
  shell->setStyleSheet(QString("#%1 { border-top: 1px solid palette(mid); }").arg(shell->objectName()));
  auto* vertical = new QVBoxLayout(shell);
  vertical->setContentsMargins(0, 0, 0, 0);
  vertical->setSpacing(0);
  auto* heading = new QWidget(shell);
  heading->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
  auto* row = new QHBoxLayout(heading);
  row->setContentsMargins(2, 3, 2, 3);
  row->setSpacing(5);
  // A section without an Apply to… button gets the same header height as one with it (1.0.60).
  {
    QPushButton probe(QObject::tr("Apply to…"));
    heading->setMinimumHeight(probe.sizeHint().height() + 6);
  }
  // The section's own chevron (teal, down when open, right when closed; 1.0.40) and a teal title.
  auto* collapse = body->findChild<QToolButton*>("collapseButton");
  if (collapse) {
    collapse->setParent(heading);
    row->addWidget(collapse);
    collapse->setToolTip(QObject::tr("Expand or collapse section"));
    collapse->setAccessibleName(QObject::tr("Expand or collapse %1").arg(body->title()));
    collapse->show();
    body->setFocusProxy(nullptr);
    body->setFocusPolicy(Qt::NoFocus); /* (1.0.93) the framed body was an empty Tab stop; the chevron is the stop */
  }
  auto* label = new output_section::Title(body->title(), heading);
  label->setObjectName("outputSectionTitle");
  label->setWordWrap(true);
  label->setMinimumWidth(0);
  row->addWidget(label, 1);
  if (collapse) {
    label->setCursor(Qt::PointingHandCursor);
    label->installEventFilter(new output_section::TitleClick(collapse, label));
  }
  if (action) {
    action->setParent(heading);
    action->setText(QObject::tr("Apply to…"));
    action->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    row->addWidget(action);
    action->show();
  }
  vertical->addWidget(heading);
  body->setParent(shell);
  body->setTitle(QString());
  body->setFlat(true);
  body->setStyleSheet("QGroupBox { border: none; }");
  if (body->layout())
    body->layout()->setContentsMargins(9, 3, 9, 7);
  vertical->addWidget(body);
  // The section's Apply to… button shows only while the section is open (1.0.56). Its space is kept,
  // so a closed section's header is as tall as an open one and nothing jumps.
  if (action) {
    QSizePolicy keep = action->sizePolicy();
    keep.setRetainSizeWhenHidden(true);
    action->setSizePolicy(keep);
  }
  QObject::connect(body, &CollapsibleGroupBox::collapsedStateChanged, shell, [body, action, shell](bool collapsed) {
    body->setVisible(!collapsed);
    if (action)
      action->setVisible(!collapsed);
    // Re-run the panel layout now, so a closed section shrinks to its header at once instead of
    // keeping its open height as empty space (1.0.56).
    shell->updateGeometry();
    if (auto* panel = shell->parentWidget())
      if (auto* layout = panel->layout()) {
        layout->invalidate();
        layout->activate();
      }
  });
  body->setVisible(!body->isCollapsed());
  if (action)
    action->setVisible(!body->isCollapsed());
  return shell;
}

namespace output_section {
inline bool onlySpacers(QLayout* layout) {
  for (int i = 0; i < layout->count(); ++i)
    if (!layout->itemAt(i)->spacerItem())
      return false;
  return true;
}
// The layout directly holding \p widget, and that layout's own parent layout.
inline QLayout* layoutHolding(QLayout* layout, QWidget* widget, QLayout** parentOut) {
  if (layout->indexOf(widget) >= 0)
    return layout;
  for (int i = 0; i < layout->count(); ++i)
    if (auto* child = layout->itemAt(i)->layout())
      if (auto* found = layoutHolding(child, widget, parentOut)) {
        if (found == child && !*parentOut)
          *parentOut = layout;
        return found;
      }
  return nullptr;
}
}  // namespace output_section

// Turns a framed CollapsibleGroupBox of an older panel into a section like Output's, in the same
// place: teal title and chevron, divider, and \p action (may be null) as its Apply to… button
// (1.0.60). Returns the section.
inline QWidget* convertToSection(CollapsibleGroupBox* group, QPushButton* action) {
  QWidget* parent = group->parentWidget();
  auto* layout = parent ? qobject_cast<QBoxLayout*>(parent->layout()) : nullptr;
  const int at = layout ? layout->indexOf(group) : -1;
  if (action && action->parentWidget() && action->parentWidget()->layout()) {
    QLayout* top = action->parentWidget()->layout();
    // Take the button out; a row that then holds only spacers goes too, so no gap is left.
    QLayout* holderParent = nullptr;
    if (QLayout* holder = output_section::layoutHolding(top, action, &holderParent)) {
      holder->removeWidget(action);
      if (holderParent && output_section::onlySpacers(holder)) {
        const int i = holderParent->indexOf(holder);
        if (i >= 0)
          delete holderParent->takeAt(i);
      }
    }
  }
  QWidget* shell = outputSectionHeader(group, action, parent);
  if (layout && at >= 0)
    layout->insertWidget(at, shell);
  return shell;
}

// Compact buttons (1.0.63/1.0.64): the given buttons and fields get one width, the widest natural
// button width minus `less` px, but never less than the longest button text needs. Measured at the host's first show,
// when the style sheet has given the controls their real size; the buttons opt out of the style sheet's button minimum,
// which would put them back at the next polish. rows/maxRow (1.0.72): a row of these controls that would be wider than
// maxRow px (a long translation) puts its controls one above the other instead of widening the whole side panel. Sent
// by settleCompactWidths: measure now instead of after the next paint (1.0.92).
inline QEvent::Type settleCompactWidthsEvent() {
  static const int type = QEvent::registerEventType();
  return QEvent::Type(type);
}
inline void compactEqualWidths(QWidget* host,
                               std::vector<QWidget*> controls,
                               int less = 20,
                               std::vector<QBoxLayout*> rows = {},
                               int maxRow = 320) {
  struct EqualWidths : QObject {
    std::vector<QWidget*> controls;
    std::vector<QBoxLayout*> rows;
    int maxRow = 320;
    int less = 20;
    int width = 0;
    bool busy = false;
    using QObject::QObject;
    void stackWideRows() {
      for (QBoxLayout* row : rows) {
        std::vector<QWidget*> items;
        for (int k = 0; k < row->count(); ++k)
          if (QWidget* w = row->itemAt(k)->widget())
            items.push_back(w);
        const int gap = row->spacing() >= 0 ? row->spacing() : 6;
        const int n = int(items.size());
        if (n < 2 || n * width + (n - 1) * gap <= maxRow)
          continue;
        row->setDirection(QBoxLayout::TopToBottom);
        for (QWidget* w : items)
          row->setAlignment(w, Qt::AlignHCenter);
      }
    }
    void measure() {
      if (busy)
        return;  // restyling the buttons can send events back here
      busy = true;
      width = 0;
      for (QBoxLayout* row : rows)
        row->setDirection(QBoxLayout::LeftToRight);
      for (QWidget* w : controls) {
        if (qobject_cast<QPushButton*>(w))
          w->setStyleSheet(QString());
        w->ensurePolished();
        w->setMinimumWidth(0);
        w->setMaximumWidth(QWIDGETSIZE_MAX);
        width = std::max(width, w->sizeHint().width());
      }
      width -= less;
      // Never narrower than a button's text needs (long labels such as Auto oblique).
      for (QWidget* w : controls)
        if (qobject_cast<QPushButton*>(w)) {
          w->setStyleSheet(QStringLiteral("QPushButton { min-width: 0px; }"));
          width = std::max(width, w->sizeHint().width());
        }
      stackWideRows();
      for (QWidget* w : controls)
        w->setFixedWidth(width);
      busy = false;
    }
    bool eventFilter(QObject* watched, QEvent* event) override {
      const auto type = event->type();
      if (type == settleCompactWidthsEvent()) {
        if ((pending || width == 0) && !busy) {
          pending = false;
          measure();
        }
        return true;
      }
      // Polish too (1.0.73): the main window measures panels that were never shown yet.
      if ((type == QEvent::Show || type == QEvent::Polish) && width == 0)
        measure();
      // A style or font change (a panel measured outside the side panel, then moved into it):
      // measure again once the children have their new style too.
      else if (width > 0 && (type == QEvent::StyleChange || type == QEvent::FontChange) && !busy && !pending) {
        pending = true;
        QTimer::singleShot(0, this, [this] {
          if (!pending)
            return;
          pending = false;
          measure();
        });
      }
      return QObject::eventFilter(watched, event);
    }
    bool pending = false;
  };
  auto* equal = new EqualWidths(host);
  equal->controls = std::move(controls);
  equal->less = less;
  equal->rows = std::move(rows);
  equal->maxRow = maxRow;
  host->installEventFilter(equal);
}
// A panel just moved into the side panel measures its equal-width buttons at once, so its
// first paint already shows them in place (1.0.92); they were measured after that paint.
inline void settleCompactWidths(QWidget* root) {
  if (!root)
    return;
  QEvent settle(settleCompactWidthsEvent());
  QCoreApplication::sendEvent(root, &settle);
  for (QWidget* w : root->findChildren<QWidget*>()) {
    QEvent each(settleCompactWidthsEvent());
    QCoreApplication::sendEvent(w, &each);
  }
}

namespace output_section {
// Alt turns a section's Apply to… button into Reset (1.0.75), like Alt in Photoshop dialogs: while
// Alt alone is held the button reads Reset, and a click runs \p reset instead of the dialog.
class AltReset : public QObject {
 public:
  AltReset(QPushButton* button, std::function<void()> reset)
      : QObject(button), m_button(button), m_reset(std::move(reset)) {
    qApp->installEventFilter(this);
    button->installEventFilter(this);
    const QString tip
        = QCoreApplication::translate("AltReset", "Alt+click: reset this section to the default settings.");
    button->setToolTip(button->toolTip().isEmpty() ? tip : button->toolTip() + "\n" + tip);
  }
  bool resetShown() const { return m_shown; }

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override {
    const auto type = event->type();
    if (watched == m_button && m_shown && type == QEvent::MouseButtonRelease) {
      const auto* mouse = static_cast<QMouseEvent*>(event);
      if (mouse->button() == Qt::LeftButton && m_button->rect().contains(mouse->position().toPoint())) {
        m_button->setDown(false);
        m_reset();
        return true;
      }
    }
    if (type == QEvent::KeyPress || type == QEvent::KeyRelease) {
      // Whether a modifier's own press/release is in modifiers() differs by platform: set it here.
      const auto* key = static_cast<QKeyEvent*>(event);
      Qt::KeyboardModifiers mods = key->modifiers();
      if (key->key() == Qt::Key_Alt)
        mods.setFlag(Qt::AltModifier, type == QEvent::KeyPress);
      show(mods == Qt::AltModifier);
    } else if (type == QEvent::ApplicationStateChange || type == QEvent::WindowDeactivate) {
      show(QGuiApplication::queryKeyboardModifiers() == Qt::AltModifier
           && QGuiApplication::applicationState() == Qt::ApplicationActive);
    }
    return false;
  }

 private:
  void show(bool reset) {
    if (reset == m_shown)
      return;
    m_shown = reset;
    if (reset) {
      m_apply = m_button->text();
      m_minimum = m_button->minimumWidth();
      m_button->setMinimumWidth(std::max(m_minimum, m_button->width()));  // no jump in width
      m_button->setText(QCoreApplication::translate("AltReset", "Reset"));
    } else {
      m_button->setText(m_apply);
      m_button->setMinimumWidth(m_minimum);
    }
  }

  QPushButton* m_button;
  std::function<void()> m_reset;
  QString m_apply;
  int m_minimum = 0;
  bool m_shown = false;
};
}  // namespace output_section

namespace output_section {
// A triple click in a value box (a double click and one more click at the same spot, quickly)
// runs \p action (1.0.75; the same as Deskew's fields). Qt has no triple-click event.
class TripleClick : public QObject {
 public:
  TripleClick(QWidget* target, std::function<void()> action) : QObject(target), m_action(std::move(action)) {
    target->installEventFilter(this);
  }

 protected:
  bool eventFilter(QObject*, QEvent* event) override {
    if (event->type() == QEvent::MouseButtonDblClick) {
      const auto* mouse = static_cast<QMouseEvent*>(event);
      if (mouse->button() == Qt::LeftButton) {
        m_doubleClick.start();
        m_pos = mouse->position().toPoint();
      }
    } else if (event->type() == QEvent::MouseButtonPress) {
      const auto* mouse = static_cast<QMouseEvent*>(event);
      if (mouse->button() == Qt::LeftButton && m_doubleClick.isValid()
          && m_doubleClick.elapsed() <= QApplication::doubleClickInterval()
          && (mouse->position().toPoint() - m_pos).manhattanLength() <= 2 * QApplication::startDragDistance()) {
        m_doubleClick.invalidate();
        m_action();
        return true;
      }
    }
    return false;
  }

 private:
  std::function<void()> m_action;
  QElapsedTimer m_doubleClick;
  QPoint m_pos;
};

// Mouse events go to the spin box's line edit, not to the spin box itself.
inline void installTripleClick(QAbstractSpinBox* box, std::function<void()> action, const QString& tip) {
  if (auto* edit = box->findChild<QLineEdit*>())
    new TripleClick(edit, std::move(action));
  box->setToolTip(box->toolTip().isEmpty() ? tip : box->toolTip() + "\n" + tip);
}
}  // namespace output_section

inline void installAltReset(QPushButton* button, std::function<void()> reset) {
  if (button)
    new output_section::AltReset(button, std::move(reset));
}

// A centred row holding the given widgets (1.0.64).
inline QHBoxLayout* centredRow(std::initializer_list<QWidget*> widgets) {
  auto* row = new QHBoxLayout();
  row->addStretch(1);
  for (QWidget* w : widgets)
    row->addWidget(w);
  row->addStretch(1);
  return row;
}
