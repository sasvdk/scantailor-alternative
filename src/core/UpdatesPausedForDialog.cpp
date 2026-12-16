// SPDX-License-Identifier: GPL-3.0-or-later

#include "UpdatesPausedForDialog.h"

#include <QCoreApplication>
#include <QEvent>

UpdatesPausedForDialog::UpdatesPausedForDialog(QWidget* widget)
    : m_widget(widget), m_wasEnabled(widget->updatesEnabled()) {
  // Widgets repaint when their window handles a posted UpdateRequest; handle it now.
  QCoreApplication::sendPostedEvents(widget->window(), QEvent::UpdateRequest);
  widget->setUpdatesEnabled(false);
}

UpdatesPausedForDialog::~UpdatesPausedForDialog() {
  if (m_widget && m_wasEnabled) {
    m_widget->setUpdatesEnabled(true);
  }
}
