// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_FACINGPAGESLAYOUT_H_
#define SCANTAILOR_APP_FACINGPAGESLAYOUT_H_

#include <QPointF>
#include <QSizeF>
#include <vector>

// Places the thumbnails of the "Facing pages" list: a spine runs down the middle, page 1 stands alone on the
// right of it (the left in a right-to-left project), then the pages go in pairs, each pair a spread whose two
// pages touch the spine. An even page count ends with the last page alone on the left. No widgets: the thumbnail
// list gives sizes and takes positions, so the arithmetic can be checked on its own.
class FacingPagesLayout {
 public:
  struct Input {
    // One per page, in reading order: the width of the page itself, and the height its row needs (the page with
    // its label and the frame that marks a selection).
    std::vector<QSizeF> sizes;
    double panelWidth = 0;  // the visible width of the list
    double spacing = 0;     // between rows
    double edgeMargin = 0;  // between the outer page edges and the edges of the list
    double gutter = 0;      // the space between the two pages of a spread, with the spine line in it
    bool rightToLeft = false;
  };

  // The spine is drawn beside spreads only: a vertical span from top to bottom.
  struct SpineSegment {
    double top = 0;
    double bottom = 0;
  };

  struct Result {
    std::vector<QPointF> positions;  // the top left corner of each page
    std::vector<SpineSegment> spine;
    double spineX = 0;  // the middle of the spine line
    QSizeF sceneSize;   // at least the panel width: wider when two columns do not fit
  };

  static Result compute(const Input& input);
};

#endif  // SCANTAILOR_APP_FACINGPAGESLAYOUT_H_
