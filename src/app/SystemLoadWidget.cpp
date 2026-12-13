// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "SystemLoadWidget.h"

#include <core/ApplicationSettings.h>
#include <core/IconProvider.h>
#include <core/WorkerThreadPool.h>

#include <QToolTip>

SystemLoadWidget::SystemLoadWidget(QWidget* parent)
    : QWidget(parent),
      m_maxThreads(WorkerThreadPool::maxThreadsOfThisPc()),
      m_defaultThreads(WorkerThreadPool::defaultThreadsOfThisPc()) {
  ui.setupUi(this);
  setupIcons();

  int numThreads
      = std::min<int>(m_maxThreads, ApplicationSettings::getInstance().getBatchProcessingThreads(m_defaultThreads));

  ui.slider->setRange(1, m_maxThreads);
  ui.slider->setValue(numThreads);

  connect(ui.slider, SIGNAL(sliderPressed()), SLOT(sliderPressed()));
  connect(ui.slider, SIGNAL(sliderMoved(int)), SLOT(sliderMoved(int)));
  connect(ui.slider, SIGNAL(valueChanged(int)), SLOT(valueChanged(int)));
  connect(ui.minusBtn, SIGNAL(clicked()), SLOT(decreaseLoad()));
  connect(ui.plusBtn, SIGNAL(clicked()), SLOT(increaseLoad()));
}

void SystemLoadWidget::sliderPressed() {
  showHideToolTip(ui.slider->value());
}

void SystemLoadWidget::sliderMoved(int threads) {
  showHideToolTip(threads);
}

void SystemLoadWidget::valueChanged(int threads) {
  ApplicationSettings& settings = ApplicationSettings::getInstance();
  if (threads == m_defaultThreads) {
    settings.resetBatchProcessingThreads();
  } else {
    settings.setBatchProcessingThreads(threads);
  }
}

void SystemLoadWidget::decreaseLoad() {
  ui.slider->setValue(ui.slider->value() - 1);
  showHideToolTip(ui.slider->value());
}

void SystemLoadWidget::increaseLoad() {
  ui.slider->setValue(ui.slider->value() + 1);
  showHideToolTip(ui.slider->value());
}

void SystemLoadWidget::showHideToolTip(int threads) {
  // Show the tooltip immediately.
  const QPoint center(ui.slider->rect().center());
  QPoint tooltipPos(ui.slider->mapFromGlobal(QCursor::pos()));
  if ((tooltipPos.x() < 0) || (tooltipPos.x() >= ui.slider->width())) {
    tooltipPos.setX(center.x());
  }
  if ((tooltipPos.y() < 0) || (tooltipPos.y() >= ui.slider->height())) {
    tooltipPos.setY(center.y());
  }
  tooltipPos = ui.slider->mapToGlobal(tooltipPos);
  QToolTip::showText(tooltipPos, QString("%1/%2").arg(threads).arg(m_maxThreads), ui.slider);
}

void SystemLoadWidget::setupIcons() {
  ui.minusBtn->setIcon(IconProvider::getInstance().getIcon("minus"));
  ui.plusBtn->setIcon(IconProvider::getInstance().getIcon("plus"));
}
