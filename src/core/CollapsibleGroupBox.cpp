// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "CollapsibleGroupBox.h"

#include <foundation/ScopedIncDec.h>

#include <QtCore/QEvent>
#include <QtGui/QShowEvent>

#include "Accent.h"
#include "ApplicationSettings.h"
#include "IconProvider.h"

CollapsibleGroupBox::CollapsibleGroupBox(QWidget* parent) : QGroupBox(parent) {
  initialize();
}

CollapsibleGroupBox::CollapsibleGroupBox(const QString& title, QWidget* parent) : QGroupBox(title, parent) {
  initialize();
}

void CollapsibleGroupBox::initialize() {
  // Teal chevrons (1.0.40): down while the section is open, right while it is closed.
  m_collapseIcon = accent::chevron(true, accent::text());
  m_expandIcon = accent::chevron(false, accent::text());
  m_collapseButton = new QToolButton(this);
  m_collapseButton->setObjectName("collapseButton");
  m_collapseButton->setAutoRaise(true);
  m_collapseButton->setFixedSize(14, 14);
  m_collapseButton->setIconSize({10, 10});
  m_collapseButton->setIcon(m_collapseIcon);
  m_collapseButton->setToolTip(tr("Expand or collapse section"));
  m_collapseButton->setAccessibleName(tr("Expand or collapse section"));  // icon-only (1.0.65)
  setFocusProxy(m_collapseButton);
  setFocusPolicy(Qt::StrongFocus);

  this->setAlignment(Qt::AlignCenter);

  connect(m_collapseButton, &QAbstractButton::clicked, this, &CollapsibleGroupBox::toggleCollapsed);
  connect(this, &QGroupBox::toggled, this, &CollapsibleGroupBox::checkToggled);
  connect(this, &QGroupBox::clicked, this, &CollapsibleGroupBox::checkClicked);
}

void CollapsibleGroupBox::setCollapsed(const bool collapse) {
  if (!m_collapsible && collapse)
    return;
  const bool changed = (collapse != m_collapsed);

  if (changed) {
    m_collapsed = collapse;
    m_collapseButton->setIcon(collapse ? m_expandIcon : m_collapseIcon);

    updateWidgets();

    emit collapsedStateChanged(isCollapsed());
  }
}

bool CollapsibleGroupBox::isCollapsed() const {
  return m_collapsed;
}

void CollapsibleGroupBox::checkToggled(bool) {
  m_collapseButton->setEnabled(true);
}

void CollapsibleGroupBox::checkClicked(bool checked) {
  if (checked && isCollapsed()) {
    setCollapsed(false);
  } else if (!checked && !isCollapsed()) {
    setCollapsed(true);
  }
}

void CollapsibleGroupBox::toggleCollapsed() {
  // verify if sender is this group box's collapse button
  auto* sender = dynamic_cast<QToolButton*>(QObject::sender());
  const bool isSenderCollapseButton = (sender && (sender == m_collapseButton));

  if (isSenderCollapseButton) {
    setCollapsed(!isCollapsed());
  }
}

void CollapsibleGroupBox::hideForCollapse(QWidget* widget) {
  m_collapsedWidgets.insert(widget);
  widget->hide();
  // Qt ignores setVisible(false) on a widget that was hidden explicitly, and sends no HideToParent.
  // Without the explicit mark, the owner's later setVisible(false) still reaches eventFilter, so a
  // control that the owner hid while the section was closed stays hidden when it opens again.
  widget->setAttribute(Qt::WA_WState_ExplicitShowHide, false);
}

void CollapsibleGroupBox::updateWidgets() {
  const ScopedIncDec<int> guard(m_ignoreVisibilityEvents);

  if (m_collapsed) {
    for (QObject* child : children()) {
      auto* widget = dynamic_cast<QWidget*>(child);
      if (widget && (widget != m_collapseButton) && !widget->isHidden()) {
        hideForCollapse(widget);
      }
    }
  } else {
    for (QObject* child : children()) {
      auto* widget = dynamic_cast<QWidget*>(child);
      if (widget && (widget != m_collapseButton) && (m_collapsedWidgets.find(widget) != m_collapsedWidgets.end())) {
        m_collapsedWidgets.erase(widget);
        widget->show();
      }
    }
  }
}

void CollapsibleGroupBox::restoreState() {
  if (m_shown)
    return;
  m_shown = true;  // the first show then has nothing left to restore
  if (m_collapsible)
    loadState();
}

void CollapsibleGroupBox::showEvent(QShowEvent* event) {
  // initialize widget on first show event only
  if (m_shown) {
    event->accept();
    return;
  }
  m_shown = true;

  if (m_collapsible)
    loadState();

  QWidget::showEvent(event);
}

void CollapsibleGroupBox::changeEvent(QEvent* event) {
  QGroupBox::changeEvent(event);

  if ((event->type() == QEvent::EnabledChange) && isEnabled()) {
    m_collapseButton->setEnabled(true);
  }
}

void CollapsibleGroupBox::childEvent(QChildEvent* event) {
  auto* childWidget = dynamic_cast<QWidget*>(event->child());
  if (childWidget && (event->type() == QEvent::ChildAdded)) {
    if (m_collapsed) {
      if (childWidget->isVisible()) {
        hideForCollapse(childWidget);
      }
    }

    childWidget->installEventFilter(this);
  }

  // Reparented controls belong to their new section, not this collapse state.
  if (childWidget && event->type() == QEvent::ChildRemoved) {
    childWidget->removeEventFilter(this);
    m_collapsedWidgets.erase(childWidget);
  }
  QGroupBox::childEvent(event);
}

bool CollapsibleGroupBox::eventFilter(QObject* watched, QEvent* event) {
  if (m_collapsed && !m_ignoreVisibilityEvents) {
    auto* childWidget = dynamic_cast<QWidget*>(watched);
    if (childWidget && childWidget->parentWidget() == this && childWidget != m_collapseButton) {
      if (event->type() == QEvent::ShowToParent) {
        const ScopedIncDec<int> guard(m_ignoreVisibilityEvents);

        hideForCollapse(childWidget);
      } else if (event->type() == QEvent::HideToParent) {
        m_collapsedWidgets.erase(childWidget);
      }
    }
  }
  return QObject::eventFilter(watched, event);
}

CollapsibleGroupBox::~CollapsibleGroupBox() {
  saveState();
}

void CollapsibleGroupBox::loadState() {
  if (!isEnabled()) {
    return;
  }

  const QString name = objectName();
  if (name.isEmpty()) {
    return;
  }

  setUpdatesEnabled(false);

  ApplicationSettings& settings = ApplicationSettings::getInstance();

  if (isCheckable()) {
    QVariant val = settings.getSectionChecked(name);
    if (!val.isNull()) {
      setChecked(val.toBool());
    }
  }

  {
    QVariant val = settings.getSectionCollapsed(name);
    if (!val.isNull()) {
      setCollapsed(val.toBool());
    }
  }

  setUpdatesEnabled(true);
}

void CollapsibleGroupBox::saveState() {
  if (!m_collapsible || !m_shown || !isEnabled()) {
    return;
  }

  const QString name = objectName();
  if (name.isEmpty()) {
    return;
  }

  ApplicationSettings& settings = ApplicationSettings::getInstance();

  if (isCheckable()) {
    settings.setSectionChecked(name, isChecked());
  }
  settings.setSectionCollapsed(name, isCollapsed());
}

void CollapsibleGroupBox::setCollapsible(bool enabled) {
  if (!enabled)
    setCollapsed(false);
  m_collapsible = enabled;
  m_collapseButton->setVisible(enabled);
  setFocusProxy(enabled ? m_collapseButton : nullptr);
  setFocusPolicy(enabled ? Qt::StrongFocus : Qt::NoFocus);
}
