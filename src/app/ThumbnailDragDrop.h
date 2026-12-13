// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_THUMBNAILDRAGDROP_H_
#define SCANTAILOR_APP_THUMBNAILDRAGDROP_H_

#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QStringList>
#include <QLineF>
#include <QElapsedTimer>
#include <QTimer>
#include <functional>
#include <vector>

#include "BeforeOrAfter.h"
#include "ImageId.h"
#include "PageInfo.h"
#include "PageId.h"

class QFrame;
class QGraphicsView;
class QDropEvent;
class QMimeData;
class ThumbnailSequence;

// Drag and drop in the thumbnails (1.0.81): drag a thumbnail to the gap between two others to
// move that scan there, or drop image files from outside into a gap to insert them there.
// A drop on a thumbnail itself is refused (the "no" cursor); a gap shows a line and the move
// or copy cursor.
class ThumbnailDragDrop : public QObject {
 public:
  struct Hooks {
    std::function<QString()> refusal;  // empty when pages can be moved and inserted now
    std::function<void(const std::vector<ImageId>&, const ImageId& before)> move;  // null before: to the end
    std::function<void(const QStringList&, const ImageId& before)> insert;
    std::function<std::vector<PageId>()> selection;
    std::function<bool(const QString&)> inProject;
    std::function<void(const QString&)> status;
  };

  // A place between two thumbnails: the scan it goes in front of (null: at the end), and
  // where to draw the line, in scene coordinates.
  struct Gap {
    bool valid = false;
    int index = -1;  // the thumbnail it goes in front of (count: after the last)
    ImageId before;
    QLineF line;
  };

  ThumbnailDragDrop(QGraphicsView* view, ThumbnailSequence& thumbs, Hooks hooks);

  // The gap at a scene position, or invalid (on a thumbnail, beside the list, inside a split scan).
  Gap gapAt(const QPointF& scenePos) const;

  static QStringList imageFiles(const QMimeData* mime);

  // A dragged page for the comic book covers (1.0.82).
  static QByteArray pageMimeData(const PageId& page);
  static PageId pageFromMimeData(const QByteArray& data);

  // Checks only: act as if these scans were being dragged (a real drag needs a screen).
  void setDraggingForTest(const std::vector<ImageId>& images) {
    m_dragImages = images;
    m_dragging = !images.empty();
  }

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void startDrag();
  bool acceptsAt(QDropEvent* event, Gap* gap);
  void showLine(const Gap& gap);
  void hideLine();
  void autoScroll(int y);

  QGraphicsView* m_view;
  ThumbnailSequence& m_thumbs;
  Hooks m_hooks;
  class DropLine;
  QWidget* m_line;
  QTimer m_scroll;
  int m_scrollStep = 0;
  int m_scrollDir = 0;         // -1 up, 1 down, 0 none
  double m_scrollDepth = 0;    // how deep the pointer is in the edge band, 0..1
  QElapsedTimer m_scrollTime;  // how long it has been scrolling this way
  QPoint m_pressPos;
  PageId m_pressed;
  bool m_dragging = false;
  std::vector<ImageId> m_dragImages;
};

#endif  // SCANTAILOR_APP_THUMBNAILDRAGDROP_H_
