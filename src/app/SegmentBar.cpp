// SPDX-License-Identifier: GPL-3.0-or-later
#include "SegmentBar.h"

#include <QPainter>
#include <QPainterPath>

#include "ProjectInfoLogic.h"

namespace {
const int kBarHeight = 8;
}

SegmentBar::SegmentBar(QWidget* parent) : QWidget(parent) {
  setFixedHeight(kBarHeight);
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void SegmentBar::setColors(const QColor& track, const QColor& current, const QColor& stale, const QColor& failed) {
  m_track = track;
  m_currentColor = current;
  m_staleColor = stale;
  m_failedColor = failed;
  update();
}

void SegmentBar::setCounts(const int total, const int current, const int stale, const int failed) {
  m_total = total;
  m_current = current;
  m_stale = stale;
  m_failed = failed;
  update();
}

QSize SegmentBar::sizeHint() const {
  return QSize(100, kBarHeight);
}

QSize SegmentBar::minimumSizeHint() const {
  return QSize(20, kBarHeight);
}

void SegmentBar::paintEvent(QPaintEvent*) {
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing);
  const qreal radius = height() / 2.0;
  QPainterPath track;
  track.addRoundedRect(QRectF(rect()), radius, radius);
  painter.fillPath(track, m_track);

  // The parts are cut square inside the rounded track.
  painter.setClipPath(track);
  const ProjectInfoLogic::BarWidths widths
      = ProjectInfoLogic::barWidths(m_total, m_current, m_stale, m_failed, width());
  int left = 0;
  const auto fillPart = [&](const int partWidth, const QColor& color) {
    if (partWidth > 0) {
      painter.fillRect(QRect(left, 0, partWidth, height()), color);
      left += partWidth;
    }
  };
  fillPart(widths.current, m_currentColor);
  fillPart(widths.stale, m_staleColor);
  fillPart(widths.failed, m_failedColor);
}
