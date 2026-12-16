// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SCANTAILOR_CORE_UPDATESPAUSEDFORDIALOG_H_
#define SCANTAILOR_CORE_UPDATESPAUSEDFORDIALOG_H_

#include <QPointer>
#include <QWidget>

/**
 * Keeps a slow-painting widget from delaying a modal dialog's first paint.
 *
 * Qt handles the widget's pending repaint before the new dialog's first paint. When that repaint
 * takes long (a full page with fill zones), the dialog's window is on screen but not yet painted,
 * so it shows see-through for a moment. This paints what is pending now, before the dialog opens,
 * and pauses the widget's updates while the dialog is open. Nothing on the widget changes then;
 * it repaints once when the pause ends.
 */
class UpdatesPausedForDialog {
 public:
  explicit UpdatesPausedForDialog(QWidget* widget);

  ~UpdatesPausedForDialog();

  UpdatesPausedForDialog(const UpdatesPausedForDialog&) = delete;

  UpdatesPausedForDialog& operator=(const UpdatesPausedForDialog&) = delete;

 private:
  QPointer<QWidget> m_widget;
  bool m_wasEnabled;
};

#endif  // SCANTAILOR_CORE_UPDATESPAUSEDFORDIALOG_H_
