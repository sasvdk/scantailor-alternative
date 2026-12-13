// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QApplication>
#include <QEvent>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <vector>

// Keeps a side panel looking as it will after processing (1.0.91).
// A panel used to disable its controls from the moment a page was opened until processing
// finished, so every stage switch showed them gray and then black. While locked, clicks,
// wheel turns and typing on the controls are ignored but the controls keep their look;
// the gray look appears only when processing takes longer than the delay.
// unlock() does not enable anything: the panel's own update does that, as before.
class PanelInputLock : public QObject {
 public:
  explicit PanelInputLock(QObject* parent, const int delayMs = 400) : QObject(parent) {
    m_timer.setSingleShot(true);
    m_timer.setInterval(delayMs);
    connect(&m_timer, &QTimer::timeout, this, [this] {
      for (const auto& widget : m_widgets) {
        if (widget)
          widget->setEnabled(false);
      }
    });
  }

  ~PanelInputLock() override { unlock(); }

  void lock(std::vector<QWidget*> widgets) {
    unlock();
    for (QWidget* widget : widgets) {
      if (widget)
        m_widgets.emplace_back(widget);
    }
    if (m_widgets.empty())
      return;
    qApp->installEventFilter(this);
    m_locked = true;
    m_timer.start();
  }

  void unlock() {
    m_timer.stop();
    if (m_locked && qApp)
      qApp->removeEventFilter(this);
    m_locked = false;
    m_widgets.clear();
  }

  bool locked() const { return m_locked; }

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override {
    switch (event->type()) {
      case QEvent::MouseButtonPress:
      case QEvent::MouseButtonRelease:
      case QEvent::MouseButtonDblClick:
      case QEvent::Wheel:
      case QEvent::KeyPress:
      case QEvent::KeyRelease:
        break;
      default:
        return false;
    }
    auto* target = qobject_cast<QWidget*>(watched);
    if (!target)
      return false;
    for (const auto& widget : m_widgets) {
      if (widget && widget->isVisible() && (widget == target || widget->isAncestorOf(target)))
        return true;
    }
    return false;
  }

 private:
  std::vector<QPointer<QWidget>> m_widgets;
  QTimer m_timer;
  bool m_locked = false;
};
