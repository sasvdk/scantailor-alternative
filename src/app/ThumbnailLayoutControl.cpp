// SPDX-License-Identifier: GPL-3.0-or-later
#include "ThumbnailLayoutControl.h"

#include <core/IconProvider.h>

#include <QAction>
#include <QBoxLayout>
#include <QFrame>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QToolButton>

FacingPagesPause facingPagesPause(const ThumbnailListing& listing) {
  if (!listing.sortName.isEmpty()) {
    return FacingPagesPause::Sorted;
  }
  if (listing.reversed) {
    return FacingPagesPause::Reversed;
  }
  return listing.hidesPages ? FacingPagesPause::PagesHidden : FacingPagesPause::None;
}

QString facingPagesPauseMessage(const ThumbnailListing& listing) {
  switch (facingPagesPause(listing)) {
    case FacingPagesPause::Sorted:
      return QObject::tr("Facing pages is paused: sort order is \"%1\".").arg(listing.sortName);
    case FacingPagesPause::Reversed:
      return QObject::tr("Facing pages is paused: the list is in reverse order.");
    case FacingPagesPause::PagesHidden:
      return QObject::tr("Facing pages is paused: only some of the pages are shown.");
    case FacingPagesPause::None:
      break;
  }
  return QString();
}

ThumbnailSequence::ViewMode viewModeOf(const ThumbnailLayout layout) {
  switch (layout) {
    case ThumbnailLayout::OneColumn:
      return ThumbnailSequence::SINGLE_COLUMN;
    case ThumbnailLayout::FacingPages:
      return ThumbnailSequence::FACING_PAGES;
    case ThumbnailLayout::Grid:
      break;
  }
  return ThumbnailSequence::MULTI_COLUMN;
}

namespace {
ThumbnailLayout nextLayout(const ThumbnailLayout layout) {
  switch (layout) {
    case ThumbnailLayout::OneColumn:
      return ThumbnailLayout::FacingPages;
    case ThumbnailLayout::FacingPages:
      return ThumbnailLayout::Grid;
    case ThumbnailLayout::Grid:
      break;
  }
  return ThumbnailLayout::OneColumn;
}

const char* iconName(const ThumbnailLayout layout) {
  switch (layout) {
    case ThumbnailLayout::OneColumn:
      return "thumbnail-layout-one-column";
    case ThumbnailLayout::FacingPages:
      return "thumbnail-layout-facing-pages";
    case ThumbnailLayout::Grid:
      break;
  }
  return "thumbnail-layout-grid";
}

// The tooltip names the layout now in use and the one a click brings.
QString buttonText(const ThumbnailLayout layout) {
  switch (layout) {
    case ThumbnailLayout::OneColumn:
      return QObject::tr("Thumbnails: one column. Click for facing pages.");
    case ThumbnailLayout::FacingPages:
      return QObject::tr("Thumbnails: facing pages. Click for a grid.");
    case ThumbnailLayout::Grid:
      break;
  }
  return QObject::tr("Thumbnails: grid. Click for one column.");
}
}  // namespace

ThumbnailLayoutControl::ThumbnailLayoutControl(const Parts& parts, QObject* parent)
    : QObject(parent),
      m_parts(parts),
      m_layout(ApplicationSettings::getInstance().thumbnailLayout()),
      m_facingAction(new QAction(tr("Facing pages"), this)),
      m_bar(new QFrame(parts.view->parentWidget())),
      m_barText(new QLabel(m_bar)),
      m_barButton(new QPushButton(m_bar)) {
  m_facingAction->setObjectName(QStringLiteral("actionFacingPages"));
  m_facingAction->setCheckable(true);
  m_facingAction->setStatusTip(
      tr("Show the pages as a book lies open: page 1 alone, then two pages side by side along a middle line"));
  connect(m_facingAction, &QAction::triggered, this, &ThumbnailLayoutControl::setFacingPages);
  connect(m_parts.button, &QToolButton::clicked, this, &ThumbnailLayoutControl::advance);

  m_bar->setObjectName(QStringLiteral("facingPagesPauseBar"));
  m_bar->setFrameShape(QFrame::StyledPanel);
  m_bar->setAutoFillBackground(true);
  m_bar->setBackgroundRole(QPalette::AlternateBase);
  auto* barLayout = new QHBoxLayout(m_bar);
  barLayout->setContentsMargins(6, 4, 6, 4);
  m_barText->setWordWrap(true);
  m_barText->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  barLayout->addWidget(m_barText, 1);
  barLayout->addWidget(m_barButton);
  m_bar->hide();
  connect(m_barButton, &QPushButton::clicked, this, [this] {
    if (facingPagesPause(m_listing) == FacingPagesPause::PagesHidden) {
      emit allPagesRequested();
    } else {
      emit naturalOrderRequested();
    }
  });
  m_parts.panelLayout->insertWidget(m_parts.panelLayout->indexOf(m_parts.view), m_bar);
  m_parts.view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  if (m_layout == ThumbnailLayout::FacingPages) {
    m_layoutBeforeFacing = ThumbnailLayout::Grid;
  }
  apply();
}

void ThumbnailLayoutControl::addMenuItem(QMenu& menu) {
  menu.addSeparator();
  menu.addAction(m_facingAction);
}

void ThumbnailLayoutControl::listingChanged(const ThumbnailListing& listing) {
  const bool wasActive = m_parts.thumbnails->facingPagesActive();
  m_listing = listing;
  apply();
  if (m_parts.thumbnails->facingPagesActive() != wasActive) {
    keepCurrentPageVisible();
  }
}

void ThumbnailLayoutControl::reloadFromSettings() {
  const ThumbnailLayout saved = ApplicationSettings::getInstance().thumbnailLayout();
  if (saved != m_layout) {
    setLayout(saved, false);
  }
}

void ThumbnailLayoutControl::advance() {
  setLayout(nextLayout(m_layout), true);
}

void ThumbnailLayoutControl::setFacingPages(const bool on) {
  if (on) {
    setLayout(ThumbnailLayout::FacingPages, true);
  } else if (m_layout == ThumbnailLayout::FacingPages) {
    setLayout(m_layoutBeforeFacing, true);
  }
}

void ThumbnailLayoutControl::setLayout(const ThumbnailLayout layout, const bool save) {
  if (layout == m_layout) {
    apply();
    return;
  }
  if (layout == ThumbnailLayout::FacingPages) {
    m_layoutBeforeFacing = m_layout;
  }
  m_layout = layout;
  if (save) {
    ApplicationSettings::getInstance().setThumbnailLayout(layout);
  }
  apply();
  m_parts.thumbnails->updateSceneItemsPos();
  keepCurrentPageVisible();
}

// Gives the list its mode and the button, the menu item and the message bar their look. The list is laid out by
// the caller (a layout change) or by the fill that follows (a change of the listing).
void ThumbnailLayoutControl::apply() {
  ThumbnailSequence& thumbnails = *m_parts.thumbnails;
  thumbnails.setViewMode(viewModeOf(m_layout));
  thumbnails.setRightToLeft(m_listing.rightToLeft);
  thumbnails.setFacingPagesPaused(facingPagesPause(m_listing) != FacingPagesPause::None);
  // Two columns that do not fit the panel are scrolled sideways; the other layouts always fit.
  m_parts.view->setHorizontalScrollBarPolicy(thumbnails.facingPagesActive() ? Qt::ScrollBarAsNeeded
                                                                            : Qt::ScrollBarAlwaysOff);
  updateButton();
  updateMessageBar();
}

void ThumbnailLayoutControl::updateButton() {
  const QString text = buttonText(m_layout);
  m_parts.button->setIcon(IconProvider::getInstance().getIcon(iconName(m_layout)));
  m_parts.button->setToolTip(text);
  m_parts.button->setAccessibleName(text);
  m_facingAction->setChecked(m_layout == ThumbnailLayout::FacingPages);
}

void ThumbnailLayoutControl::updateMessageBar() {
  const FacingPagesPause pause = facingPagesPause(m_listing);
  const bool show = m_layout == ThumbnailLayout::FacingPages && pause != FacingPagesPause::None;
  m_bar->setVisible(show);
  if (!show) {
    return;
  }
  const bool pagesHidden = pause == FacingPagesPause::PagesHidden;
  m_barText->setText(facingPagesPauseMessage(m_listing));
  m_barButton->setText(pagesHidden ? tr("All pages") : tr("Natural order"));
  m_barButton->setToolTip(pagesHidden ? tr("Show every page again, and facing pages with it")
                                      : tr("Sort in natural order again, and show facing pages"));
}

// After the list is laid out again, which may be a moment later: the layout change itself or the fill that follows.
void ThumbnailLayoutControl::keepCurrentPageVisible() {
  const QPointer<QGraphicsView> view = m_parts.view;
  ThumbnailSequence* thumbnails = m_parts.thumbnails;
  QTimer::singleShot(0, this, [view, thumbnails] {
    const QRectF rect = thumbnails->selectionLeaderSceneRect();
    if (view && !rect.isNull()) {
      view->ensureVisible(rect, 20, 20);
    }
  });
}
