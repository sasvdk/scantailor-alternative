// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_SEGMENTBAR_H_
#define SCANTAILOR_APP_SEGMENTBAR_H_

#include <QColor>
#include <QWidget>

// A thin progress bar made of up to three parts: pages that are done, pages that are not up to date and pages that
// failed. The widths come from ProjectInfoLogic::barWidths.
class SegmentBar : public QWidget {
  Q_OBJECT
 public:
  explicit SegmentBar(QWidget* parent = nullptr);

  void setColors(const QColor& track, const QColor& current, const QColor& stale, const QColor& failed);
  void setCounts(int total, int current, int stale, int failed);

  int total() const { return m_total; }
  int current() const { return m_current; }
  int stale() const { return m_stale; }
  int failed() const { return m_failed; }

  QSize sizeHint() const override;
  QSize minimumSizeHint() const override;

 protected:
  void paintEvent(QPaintEvent* event) override;

 private:
  QColor m_track, m_currentColor, m_staleColor, m_failedColor;
  int m_total = 0;
  int m_current = 0;
  int m_stale = 0;
  int m_failed = 0;
};

#endif
