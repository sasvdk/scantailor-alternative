// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_DESKEW_IMAGEVIEW_H_
#define SCANTAILOR_DESKEW_IMAGEVIEW_H_

#include <QPixmap>
#include <QPoint>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QString>
#include <utility>

#include "DragHandler.h"
#include "DraggablePoint.h"
#include "ImageTransformation.h"
#include "ImageViewBase.h"
#include "ObjectDragHandler.h"
#include "ZoomHandler.h"

class QRect;
class ImagePresentation;

namespace deskew {
class ImageView : public ImageViewBase, private InteractionHandler {
  Q_OBJECT
 public:
  /** \p frame: the page's stored frame (top-left, top-right, bottom-left), or empty. */
  ImageView(const QImage& image,
            const QImage& downscaledImage,
            const ImageTransformation& xform,
            const QPolygonF& frame = QPolygonF());

  /** The frame: top-left, top-right, bottom-left, in original image coordinates. */
  QPolygonF frame() const;

  ~ImageView() override;

 signals:

  void manualDeskewAngleSet(double degrees);

  void manualObliqueAngleSet(double degrees);

  /** The user placed the frame (top-left, top-right, bottom-left). */
  void frameSet(const QPolygonF& frame);

 public slots:

  void manualDeskewAngleSetExternally(double degrees);

  void manualObliqueAngleSetExternally(double degrees);

  void doRotateLeft();

  void doRotateRight();

  /** Switches between the grid view and the frame view (see onPaint()). */
  void setFrameView(bool enabled);

 public:
  /** The view the Deskew stage opens in: the last one chosen this session, else the default. */
  static bool frameViewPreferred();

  static void setFrameViewPreferred(bool enabled);

 protected:
  void onPaint(QPainter& painter, const InteractionState& interaction) override;

  void onWheelEvent(QWheelEvent* event, InteractionState& interaction) override;

  void doRotate(double deg);

 private:
  QPointF handlePosition(int idx) const;

  void handleMoveRequest(int idx, const QPointF& pos);

  virtual void dragFinished();

  QPointF getImageRotationOrigin() const;

  /** Viewport area inset for scroll bars and handle pixmap margins. */
  QRectF getContentAreaRect() const;

  QRectF getRotationArcSquare() const;

  std::pair<QPointF, QPointF> getRotationHandles(const QRectF& arcSquare) const;

  QRectF getObliqueArcSquare() const;

  std::pair<QPointF, QPointF> getObliqueHandles(const QRectF& arcSquare) const;

  static ImagePresentation presentationFor(const ImageTransformation& xform, bool frameView);

  /** Shows the current angles: re-renders the corrected page, or re-aligns the frame. */
  void anglesChanged(bool preserveScale);

  /** Places the frame around the middle of the page, aligned to the current angles. */
  void resetFrame();

  /** Turns the frame to the current angles, keeping its top-left corner and edge lengths. */
  void syncFrameToAngles();

  /** Frame view: re-renders the page if its rotation changed since it was last shown. */
  void showFrameRotation(bool preserveScale);

  /** Sets rotation and oblique from the frame. */
  void applyFrame();

  /** Frame corner in widget coordinates: 0 top-left, 1 top-right, 2 bottom-right, 3 bottom-left. */
  QPointF frameCorner(int idx) const;

  void paintFrame(QPainter& painter);

  void updateStatusTips();

  static const int m_cellSize;
  static const double m_maxRotationDeg;
  static const double m_maxRotationSin;
  static const double m_maxObliqueDeg;

  QPixmap m_handlePixmap;
  DraggablePoint m_handles[4];  // 0,1: rotation; 2,3: oblique
  ObjectDragHandler m_handleInteractors[4];
  DragHandler m_dragHandler;
  ZoomHandler m_zoomHandler;
  ImageTransformation m_xform;
  bool m_frameView;
  // Frame view: the rotation the page is currently shown with.
  double m_shownRotation;
  // Frame view: a parallelogram in original image coordinates; the
  // bottom-right corner is topRight + bottomLeft - topLeft.
  QPointF m_frameTopLeft;
  QPointF m_frameTopRight;
  QPointF m_frameBottomLeft;
};
}  // namespace deskew
#endif  // ifndef SCANTAILOR_DESKEW_IMAGEVIEW_H_
