// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Disabled controls say why (1.0.65, audit UI-023). setDisabledReason() attaches a reason to a
// control; whenever the control itself is disabled (setEnabled(false) on it, Qt's
// WA_ForceDisabled), its tooltip shows the reason, and the normal tooltip comes back when it is
// enabled again. A control that is only grayed out because its parent is disabled keeps its own
// tooltip: the parent's reason applies.
#include <QEvent>
#include <QObject>
#include <QString>
#include <QVariant>
#include <QWidget>

namespace disabled_reason {
inline void apply(QWidget* w) {
  const bool shown = w->property("disabledReasonShown").toBool();
  if (w->testAttribute(Qt::WA_ForceDisabled)) {
    if (!shown)
      w->setProperty("enabledToolTip", w->toolTip());
    w->setProperty("disabledReasonShown", true);
    const QString reason = w->property("disabledReason").toString();
    if (w->toolTip() != reason)
      w->setToolTip(reason);
  } else if (shown) {
    w->setProperty("disabledReasonShown", false);
    w->setToolTip(w->property("enabledToolTip").toString());
  }
}

class Filter : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* watched, QEvent* event) override {
    if (event->type() == QEvent::EnabledChange)
      if (auto* w = qobject_cast<QWidget*>(watched))
        apply(w);
    return QObject::eventFilter(watched, event);
  }
};
}  // namespace disabled_reason

inline void setDisabledReason(QWidget* w, const QString& reason) {
  if (!w)
    return;
  const bool first = !w->property("disabledReason").isValid();
  w->setProperty("disabledReason", reason);
  if (first)
    w->installEventFilter(new disabled_reason::Filter(w));
  disabled_reason::apply(w);
}
