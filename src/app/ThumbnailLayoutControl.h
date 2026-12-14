// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_THUMBNAILLAYOUTCONTROL_H_
#define SCANTAILOR_APP_THUMBNAILLAYOUTCONTROL_H_

#include <core/ApplicationSettings.h>

#include <QObject>
#include <QString>

#include "ThumbnailSequence.h"

class QAction;
class QBoxLayout;
class QFrame;
class QGraphicsView;
class QLabel;
class QMenu;
class QPushButton;
class QToolButton;

// How the thumbnail list is ordered and filtered right now, as far as "Facing pages" cares. The window fills it
// from its sort controls; the rule that follows from it is in plain functions below.
struct ThumbnailListing {
  QString sortName;          // the sort option in force; empty for natural order or while sorting is paused
  bool reversed = false;     // natural order turned around by the sort direction button
  bool hidesPages = false;   // a filter shows only some of the pages
  bool rightToLeft = false;  // the project's reading direction
};

// Why facing pages cannot be shown: the pairs only mean something when the list is the book in order.
enum class FacingPagesPause { None, Sorted, Reversed, PagesHidden };

FacingPagesPause facingPagesPause(const ThumbnailListing& listing);

QString facingPagesPauseMessage(const ThumbnailListing& listing);

ThumbnailSequence::ViewMode viewModeOf(ThumbnailLayout layout);

// The thumbnail layout choice: the toolbar button that steps through the three layouts, the "Facing pages" item
// the two thumbnail menus end with, the message bar shown while facing pages is paused, and the saved setting.
// The window creates it, calls listingChanged() whenever it fills the list, and adds the item to its menus.
class ThumbnailLayoutControl : public QObject {
  Q_OBJECT
 public:
  struct Parts {
    QToolButton* button = nullptr;
    QGraphicsView* view = nullptr;
    QBoxLayout* panelLayout = nullptr;  // the message bar goes in front of the view
    ThumbnailSequence* thumbnails = nullptr;
  };

  ThumbnailLayoutControl(const Parts& parts, QObject* parent);

  ThumbnailLayout layout() const { return m_layout; }

  // The end of a thumbnail context menu: a separator and the checkable "Facing pages" item.
  void addMenuItem(QMenu& menu);

  // Call before the list is filled again, with the order the new fill uses.
  void listingChanged(const ThumbnailListing& listing);

  // The Settings dialog may have changed the saved layout.
  void reloadFromSettings();

  // Steps to the next layout, as a click on the button does.
  void advance();

  // Ticks or unticks the menu item.
  void setFacingPages(bool on);

 signals:
  void naturalOrderRequested();
  void allPagesRequested();

 private:
  void setLayout(ThumbnailLayout layout, bool save);
  void apply();
  void updateButton();
  void updateMessageBar();
  void keepCurrentPageVisible();

  Parts m_parts;
  ThumbnailLayout m_layout;
  ThumbnailLayout m_layoutBeforeFacing = ThumbnailLayout::Grid;
  ThumbnailListing m_listing;
  QAction* m_facingAction;
  QFrame* m_bar;
  QLabel* m_barText;
  QPushButton* m_barButton;
};

#endif  // SCANTAILOR_APP_THUMBNAILLAYOUTCONTROL_H_
