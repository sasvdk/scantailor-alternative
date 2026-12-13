// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "ProcessingIndicationWidget.h"

#include <ColorInterpolation.h>

#include <QPaintEvent>
#include <QPainter>
#include <QTimerEvent>
#include <QTimer>
#include <QShowEvent>

#include "ColorSchemeManager.h"

using namespace imageproc;

static const double distinctionIncrease = 1.0 / 5.0;
static const double distinctionDecrease = -1.0 / 3.0;

ProcessingIndicationWidget::ProcessingIndicationWidget(QWidget* parent)
    : QWidget(parent), m_animation(10), m_distinction(1.0), m_distinctionDelta(distinctionIncrease), m_timerId(0) {
  m_headColor = ColorSchemeManager::instance().getColorParam("ProcessingIndicationHead",
                                                             palette().color(QPalette::Window).darker(200));
  m_tailColor = ColorSchemeManager::instance().getColorParam("ProcessingIndicationTail",
                                                             palette().color(QPalette::Window).darker(130));
}

void ProcessingIndicationWidget::resetAnimation() {
  m_distinction = 1.0;
  m_distinctionDelta = distinctionIncrease;
}

void ProcessingIndicationWidget::showEvent(QShowEvent* event) {
  QWidget::showEvent(event);
  m_started.start();
  QTimer::singleShot(180, this, [this] { update(); });
}
void ProcessingIndicationWidget::processingRestartedEffect() {
  m_started.restart();
  QTimer::singleShot(180, this, [this] { update(); });
  update();
  m_distinction = 1.0;
  m_distinctionDelta = distinctionDecrease;
}

void ProcessingIndicationWidget::paintEvent(QPaintEvent* event) {
  QPainter painter(this);
  if (!m_backdrop.isNull())
    painter.drawPixmap(0, 0, m_backdrop);
  if (m_started.isValid() && m_started.elapsed() < 180)
    return;
  QRect animationRect(this->animationRect());
  if (!event->rect().contains(animationRect)) {
    update(animationRect);
    return;
  }

  QColor headColor(colorInterpolation(m_tailColor, m_headColor, m_distinction));

  m_distinction += m_distinctionDelta;
  if (m_distinction > 1.0) {
    m_distinction = 1.0;
  } else if (m_distinction <= 0.0) {
    m_distinction = 0.0;
    m_distinctionDelta = distinctionIncrease;
  }

  QColor fadeColor
      = ColorSchemeManager::instance().getColorParam("ProcessingIndicationFade", palette().window().color());
  fadeColor.setAlpha(127);
  // Keep the retained page stable during slower navigation. Only the indicator
  // receives a backing panel; fading the full view creates a visible flash.
  painter.setPen(Qt::NoPen);
  painter.setBrush(fadeColor);
  painter.drawRoundedRect(animationRect, 8, 8);

  m_animation.nextFrame(headColor, m_tailColor, &painter, animationRect);

  if (m_timerId == 0) {
    m_timerId = startTimer(180);
  }
}

void ProcessingIndicationWidget::timerEvent(QTimerEvent* event) {
  killTimer(event->timerId());
  m_timerId = 0;
  update(animationRect());
}

QRect ProcessingIndicationWidget::animationRect() const {
  QRect r(0, 0, 80, 80);
  r.moveCenter(rect().center());
  r &= rect();
  return r;
}
