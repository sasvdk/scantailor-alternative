// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "ImageView.h"

#include <Constants.h>
#include <core/IconProvider.h>

#include <QAction>
#include <QLineF>
#include <QPainter>
#include <QScrollBar>
#include <QStyle>
#include <QWheelEvent>
#include <algorithm>
#include <boost/bind/bind.hpp>
#include <cmath>
#include <optional>

#include "DefaultParams.h"
#include "DefaultParamsProvider.h"
#include "FrameMath.h"
#include "ImagePresentation.h"

namespace deskew {
const double ImageView::m_maxRotationDeg = 45.0;
const double ImageView::m_maxRotationSin = std::sin(m_maxRotationDeg * constants::DEG2RAD);
const double ImageView::m_maxObliqueDeg = 5.0;
const int ImageView::m_cellSize = 20;

namespace {
// A view chosen in the Deskew options lasts for the session, until the
// default (Default Parameters) changes.
struct SessionFrameView {
  bool frameView;
  bool defaultWhenChosen;
};
std::optional<SessionFrameView> g_sessionFrameView;

bool defaultFrameView() {
  return DefaultParamsProvider::getInstance().getParams().getDeskewParams().isFrameView();
}
// Approximate size of the frame grid cells on screen, in pixels.
const double kFrameCellSize = 40.0;
}  // namespace

bool ImageView::frameViewPreferred() {
  const bool byDefault = defaultFrameView();
  if (g_sessionFrameView && (g_sessionFrameView->defaultWhenChosen == byDefault)) {
    return g_sessionFrameView->frameView;
  }
  return byDefault;
}

void ImageView::setFrameViewPreferred(const bool enabled) {
  g_sessionFrameView = SessionFrameView{enabled, defaultFrameView()};
}

ImagePresentation ImageView::presentationFor(const ImageTransformation& xform, const bool frameView) {
  if (!frameView) {
    return ImagePresentation(xform.transform(), xform.resultingPreCropArea());
  }
  // The frame view shows the page deskewed but without oblique, so the frame's
  // top edge lies level and its sides lean along slanting columns.
  ImageTransformation unsheared(xform);
  unsheared.setPostOblique(0.0);
  return ImagePresentation(unsheared.transform(), unsheared.resultingPreCropArea());
}

ImageView::ImageView(const QImage& image,
                     const QImage& downscaledImage,
                     const ImageTransformation& xform,
                     const QPolygonF& frame)
    : ImageViewBase(image, downscaledImage, presentationFor(xform, frameViewPreferred())),
      m_handlePixmap(IconProvider::getInstance().getIcon("aqua-sphere").pixmap(16, 16)),
      m_dragHandler(*this),
      m_zoomHandler(*this),
      m_xform(xform),
      m_frameView(frameViewPreferred()),
      m_shownRotation(xform.postRotation()) {
  setMouseTracking(true);

  const double hitRadius = std::max<double>(0.5 * m_handlePixmap.width(), 15.0);
  for (int i = 0; i < 4; ++i) {
    m_handles[i].setHitRadius(hitRadius);
    m_handles[i].setPositionCallback(boost::bind(&ImageView::handlePosition, this, i));
    m_handles[i].setMoveRequestCallback(boost::bind(&ImageView::handleMoveRequest, this, i, boost::placeholders::_1));
    m_handles[i].setDragFinishedCallback(boost::bind(&ImageView::dragFinished, this));

    m_handleInteractors[i].setObject(&m_handles[i]);

    makeLastFollower(m_handleInteractors[i]);
  }

  m_zoomHandler.setFocus(ZoomHandler::CENTER);

  rootInteractionHandler().makeLastFollower(*this);
  rootInteractionHandler().makeLastFollower(m_dragHandler);
  rootInteractionHandler().makeLastFollower(m_zoomHandler);

  auto* rotateLeft = new QAction(nullptr);
  rotateLeft->setShortcut(QKeySequence(","));
  connect(rotateLeft, SIGNAL(triggered(bool)), SLOT(doRotateLeft()));
  addAction(rotateLeft);

  auto* rotateRight = new QAction(nullptr);
  rotateRight->setShortcut(QKeySequence("."));
  connect(rotateRight, SIGNAL(triggered(bool)), SLOT(doRotateRight()));
  addAction(rotateRight);

  if (frame.size() == 3) {
    m_frameTopLeft = frame[0];
    m_frameTopRight = frame[1];
    m_frameBottomLeft = frame[2];
    // The angles may have been changed since, e.g. in the grid view.
    syncFrameToAngles();
  } else {
    resetFrame();
    // Put the frame on the text block, so its edges can be compared with the text.
    const QRectF text(textBlockInOutput(downscaledImage.isNull() ? image : downscaledImage, m_xform));
    const QRectF page(m_xform.resultingRect());
    if (text.width() > 0.2 * page.width() && text.height() > 0.2 * page.height()) {
      const QPolygonF placed(frameForOutputRect(m_xform, text));
      m_frameTopLeft = placed[0];
      m_frameTopRight = placed[1];
      m_frameBottomLeft = placed[3];
    }
  }
  updateStatusTips();
}

ImageView::~ImageView() = default;

void ImageView::doRotate(double deg) {
  manualDeskewAngleSetExternally(m_xform.postRotation() + deg);
  emit manualDeskewAngleSet(m_xform.postRotation());
}

void ImageView::doRotateLeft() {
  doRotate(-0.10);
}

void ImageView::doRotateRight() {
  doRotate(0.10);
}

void ImageView::manualDeskewAngleSetExternally(const double degrees) {
  if (m_xform.postRotation() == degrees) {
    return;
  }

  m_xform.setPostRotation(degrees);
  anglesChanged(false);
}

void ImageView::manualObliqueAngleSetExternally(const double degrees) {
  if (m_xform.postOblique() == degrees) {
    return;
  }

  m_xform.setPostOblique(degrees);
  anglesChanged(false);
}

void ImageView::onPaint(QPainter& painter, const InteractionState& interaction) {
  if (m_frameView) {
    paintFrame(painter);
    return;
  }
  painter.setWorldMatrixEnabled(false);
  painter.setRenderHints(QPainter::Antialiasing, false);

  const QRectF contentArea(getContentAreaRect());
  const QPointF center(getImageRotationOrigin());

  // Draw the semi-transparent grid.
  QPen pen(QColor(0, 0, 0xd1, 90));
  pen.setCosmetic(true);
  pen.setWidth(1);
  painter.setPen(pen);
  QVector<QLineF> lines;
  for (double y = center.y(); (y -= m_cellSize) > contentArea.top();) {
    lines.push_back(QLineF(contentArea.left() + 0.5, y, contentArea.right() - 0.5, y));
  }
  for (double y = center.y(); (y += m_cellSize) < contentArea.bottom();) {
    lines.push_back(QLineF(contentArea.left() + 0.5, y, contentArea.right() - 0.5, y));
  }
  for (double x = center.x(); (x -= m_cellSize) > contentArea.left();) {
    lines.push_back(QLineF(x, contentArea.top() + 0.5, x, contentArea.bottom() - 0.5));
  }
  for (double x = center.x(); (x += m_cellSize) < contentArea.right();) {
    lines.push_back(QLineF(x, contentArea.top() + 0.5, x, contentArea.bottom() - 0.5));
  }
  painter.drawLines(lines);

  // Draw the horizontal and vertical line crossing at the center.
  pen.setColor(QColor(0, 0, 0xd1));
  painter.setPen(pen);
  painter.setBrush(Qt::NoBrush);
  painter.drawLine(QPointF(contentArea.left() + 0.5, center.y()), QPointF(contentArea.right() - 0.5, center.y()));
  painter.drawLine(QPointF(center.x(), contentArea.top() + 0.5), QPointF(center.x(), contentArea.bottom() - 0.5));
  // Draw the rotation arcs.
  // Those will look like this (  )
  const QRectF arcSquare(getRotationArcSquare());

  painter.setRenderHints(QPainter::Antialiasing, true);
  pen.setWidthF(1.5);
  painter.setPen(pen);
  painter.setBrush(Qt::NoBrush);
  painter.drawArc(arcSquare, qRound(16 * -m_maxRotationDeg), qRound(16 * 2 * m_maxRotationDeg));
  painter.drawArc(arcSquare, qRound(16 * (180 - m_maxRotationDeg)), qRound(16 * 2 * m_maxRotationDeg));

  const std::pair<QPointF, QPointF> handles(getRotationHandles(arcSquare));

  QRectF rect(m_handlePixmap.rect());
  rect.moveCenter(handles.first);
  painter.drawPixmap(rect.topLeft(), m_handlePixmap);
  rect.moveCenter(handles.second);
  painter.drawPixmap(rect.topLeft(), m_handlePixmap);

  // Vertical arc and handles for oblique (shear).
  const QRectF obliqueArcSquare(getObliqueArcSquare());
  painter.drawArc(obliqueArcSquare, qRound(16 * (90 - m_maxObliqueDeg)), qRound(16 * 2 * m_maxObliqueDeg));
  painter.drawArc(obliqueArcSquare, qRound(16 * (270 - m_maxObliqueDeg)), qRound(16 * 2 * m_maxObliqueDeg));

  const std::pair<QPointF, QPointF> obliqueHandles(getObliqueHandles(obliqueArcSquare));
  rect.moveCenter(obliqueHandles.first);
  painter.drawPixmap(rect.topLeft(), m_handlePixmap);
  rect.moveCenter(obliqueHandles.second);
  painter.drawPixmap(rect.topLeft(), m_handlePixmap);
}  // ImageView::onPaint

void ImageView::onWheelEvent(QWheelEvent* event, InteractionState& interaction) {
  if (interaction.captured()) {
    return;
  }

  double degreeFraction = 0;

  // Alt+wheel rotates (Ctrl+wheel zooms, as in every other stage).
  if (event->modifiers() == Qt::AltModifier) {
    degreeFraction = 0.1;
  } else if (event->modifiers() == (Qt::AltModifier | Qt::ShiftModifier)) {
    degreeFraction = 0.05;
  } else {
    return;
  }

  event->accept();
  // With Alt held, Qt may report the wheel as horizontal; use whichever axis moved.
  const QPoint angle = event->angleDelta();
  const double delta = degreeFraction * (angle.y() != 0 ? angle.y() : angle.x()) / 120;
  double angleDeg = m_xform.postRotation() - delta;
  angleDeg = qBound(-m_maxRotationDeg, angleDeg, m_maxRotationDeg);
  if (angleDeg == m_xform.postRotation()) {
    return;
  }

  m_xform.setPostRotation(angleDeg);
  anglesChanged(true);
  emit manualDeskewAngleSet(m_xform.postRotation());
}  // ImageView::onWheelEvent

QPointF ImageView::handlePosition(int idx) const {
  if (m_frameView) {
    return frameCorner(idx);
  }
  if (idx < 2) {
    const std::pair<QPointF, QPointF> handles(getRotationHandles(getRotationArcSquare()));
    return idx == 0 ? handles.first : handles.second;
  } else {
    const std::pair<QPointF, QPointF> handles(getObliqueHandles(getObliqueArcSquare()));
    return idx == 2 ? handles.first : handles.second;
  }
}

void ImageView::handleMoveRequest(int idx, const QPointF& pos) {
  if (m_frameView) {
    const QPointF p(widgetToImage().map(pos));
    const QPointF oldTopLeft(m_frameTopLeft), oldTopRight(m_frameTopRight), oldBottomLeft(m_frameBottomLeft);
    switch (idx) {
      case 0:
        m_frameTopLeft = p;
        break;
      case 1:
        m_frameTopRight = p;
        break;
      case 2:
        m_frameBottomLeft = p - (m_frameTopRight - m_frameTopLeft);
        break;
      default:
        m_frameBottomLeft = p;
        break;
    }
    // Keep the frame from collapsing: both edges at least a few screen pixels long.
    const QTransform toWidget(imageToWidget());
    if (QLineF(toWidget.map(m_frameTopLeft), toWidget.map(m_frameTopRight)).length() < 8.0
        || QLineF(toWidget.map(m_frameTopLeft), toWidget.map(m_frameBottomLeft)).length() < 8.0) {
      m_frameTopLeft = oldTopLeft;
      m_frameTopRight = oldTopRight;
      m_frameBottomLeft = oldBottomLeft;
      return;
    }
    if (idx < 2) {
      // Top corners only rotate: the sides turn with the top edge, keeping the oblique.
      const FrameAngles angles(frameAngles(m_xform, m_frameTopLeft, m_frameTopRight, m_frameBottomLeft));
      m_xform.setPostRotation(qBound(-m_maxRotationDeg, angles.rotationDeg, m_maxRotationDeg));
      syncFrameToAngles();
    } else {
      applyFrame();
    }
    update();
    return;
  }
  if (idx < 2) {
    const QRectF arcSquare(getRotationArcSquare());
    const double arcRadius = 0.5 * arcSquare.width();
    const double absY = pos.y();
    double relY = absY - arcSquare.center().y();
    relY = qBound(-arcRadius, relY, arcRadius);

    double angleRad = std::asin(relY / arcRadius);
    if (idx == 0) {
      angleRad = -angleRad;
    }
    double angleDeg = angleRad * constants::RAD2DEG;
    angleDeg = qBound(-m_maxRotationDeg, angleDeg, m_maxRotationDeg);
    if (angleDeg == m_xform.postRotation()) {
      return;
    }

    m_xform.setPostRotation(angleDeg);
    anglesChanged(true);
  } else {
    const QRectF arcSquare(getObliqueArcSquare());
    const double arcRadius = 0.5 * arcSquare.height();
    const double absX = pos.x();
    double relX = absX - arcSquare.center().x();
    relX = qBound(-arcRadius, relX, arcRadius);

    double angleRad = std::asin(relX / arcRadius);
    if (idx == 3) {
      angleRad = -angleRad;  // bottom handle: right drag => negative oblique
    }
    double angleDeg = angleRad * constants::RAD2DEG;
    angleDeg = qBound(-m_maxObliqueDeg, angleDeg, m_maxObliqueDeg);
    if (angleDeg == m_xform.postOblique()) {
      return;
    }

    m_xform.setPostOblique(angleDeg);
    anglesChanged(true);
  }
}

void ImageView::dragFinished() {
  if (m_frameView) {
    // Show what was applied, in case an angle hit its limit, and straighten the
    // page to a rotation set by the top corners. Not during the drag: the page
    // would turn under the mouse.
    syncFrameToAngles();
    showFrameRotation(true);
    update();
    emit frameSet(frame());
  }
  emit manualDeskewAngleSet(m_xform.postRotation());
  emit manualObliqueAngleSet(m_xform.postOblique());
}

/**
 * Get the point at the center of the widget content area, in widget coordinates.
 */
QPointF ImageView::getImageRotationOrigin() const {
  const QRectF contentArea(getContentAreaRect());
  return QPointF(std::floor(0.5 * contentArea.width()) + 0.5 + contentArea.x(),
                 std::floor(0.5 * contentArea.height()) + 0.5 + contentArea.y());
}

QRectF ImageView::getContentAreaRect() const {
  const double hMargin
      = 0.5 * m_handlePixmap.width()
        + (verticalScrollBar()->isVisible()
               ? verticalScrollBar()->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, verticalScrollBar())
               : 0.0);
  const double vMargin
      = 0.5 * m_handlePixmap.height()
        + (horizontalScrollBar()->isVisible()
               ? horizontalScrollBar()->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, horizontalScrollBar())
               : 0.0);

  QRectF content(maxViewportRect());
  content.adjust(hMargin, vMargin, -hMargin, -vMargin);
  if (content.isEmpty()) {
    return maxViewportRect();
  }
  return content;
}

/**
 * Get the square in widget coordinates where two rotation arcs will be drawn.
 */
QRectF ImageView::getRotationArcSquare() const {
  const QRectF reducedScreenRect(getContentAreaRect());

  QSizeF arcSize(1.0, m_maxRotationSin);
  arcSize.scale(reducedScreenRect.size(), Qt::KeepAspectRatio);
  arcSize.setHeight(arcSize.width());

  QRectF arcSquare(QPointF(0, 0), arcSize);
  arcSquare.moveCenter(reducedScreenRect.center());
  return arcSquare;
}

std::pair<QPointF, QPointF> ImageView::getRotationHandles(const QRectF& arcSquare) const {
  const double rotSin = m_xform.postRotationSin();
  const double rotCos = m_xform.postRotationCos();
  const double arcRadius = 0.5 * arcSquare.width();
  const QPointF arcCenter(arcSquare.center());
  QPointF leftHandle(-rotCos * arcRadius, -rotSin * arcRadius);
  leftHandle += arcCenter;
  QPointF rightHandle(rotCos * arcRadius, rotSin * arcRadius);
  rightHandle += arcCenter;
  return std::make_pair(leftHandle, rightHandle);
}

QRectF ImageView::getObliqueArcSquare() const {
  const QRectF reducedScreenRect(getContentAreaRect());

  const double obliqueSin = std::sin(m_maxObliqueDeg * constants::DEG2RAD);
  QSizeF arcSize(obliqueSin, 1.0);
  arcSize.scale(reducedScreenRect.size(), Qt::KeepAspectRatio);
  arcSize.setWidth(arcSize.height());

  QRectF arcSquare(QPointF(0, 0), arcSize);
  arcSquare.moveRight(reducedScreenRect.right());
  arcSquare.moveCenter(QPointF(arcSquare.center().x(), reducedScreenRect.center().y()));
  return arcSquare;
}

std::pair<QPointF, QPointF> ImageView::getObliqueHandles(const QRectF& arcSquare) const {
  const double obliqueRad = m_xform.postOblique() * constants::DEG2RAD;
  const double oblSin = std::sin(obliqueRad);
  const double oblCos = std::cos(obliqueRad);
  const double arcRadius = 0.5 * arcSquare.height();
  const QPointF arcCenter(arcSquare.center());
  QPointF topHandle(arcCenter.x() + oblSin * arcRadius, arcCenter.y() - oblCos * arcRadius);
  QPointF bottomHandle(arcCenter.x() - oblSin * arcRadius, arcCenter.y() + oblCos * arcRadius);
  return std::make_pair(topHandle, bottomHandle);
}

QPolygonF ImageView::frame() const {
  QPolygonF frame;
  frame << m_frameTopLeft << m_frameTopRight << m_frameBottomLeft;
  return frame;
}

void ImageView::setFrameView(const bool enabled) {
  if (m_frameView == enabled) {
    return;
  }
  m_frameView = enabled;
  if (enabled) {
    syncFrameToAngles();
  }
  m_shownRotation = m_xform.postRotation();
  updateTransform(presentationFor(m_xform, m_frameView));
  updateStatusTips();
  update();
}

void ImageView::anglesChanged(const bool preserveScale) {
  if (m_frameView) {
    // The page is shown rotated but not sheared: a new rotation re-renders it,
    // a new oblique only leans the frame.
    syncFrameToAngles();
    showFrameRotation(preserveScale);
    update();
    return;
  }
  if (preserveScale) {
    updateTransformPreservingScale(presentationFor(m_xform, false));
  } else {
    updateTransform(presentationFor(m_xform, false));
  }
}

void ImageView::showFrameRotation(const bool preserveScale) {
  if (m_shownRotation == m_xform.postRotation()) {
    return;
  }
  m_shownRotation = m_xform.postRotation();
  if (preserveScale) {
    updateTransformPreservingScale(presentationFor(m_xform, true));
  } else {
    updateTransform(presentationFor(m_xform, true));
  }
}

void ImageView::resetFrame() {
  const QRectF page(m_xform.resultingRect());
  const QRectF inner(page.adjusted(0.1 * page.width(), 0.08 * page.height(), -0.1 * page.width(),
                                   -0.08 * page.height()));
  const QPolygonF frame(frameForOutputRect(m_xform, inner));
  m_frameTopLeft = frame[0];
  m_frameTopRight = frame[1];
  m_frameBottomLeft = frame[3];
}

void ImageView::syncFrameToAngles() {
  const QPolygonF unit(frameForOutputRect(m_xform, QRectF(0.0, 0.0, 1000.0, 1000.0)));
  const QLineF across(unit[0], unit[1]);
  const QLineF down(unit[0], unit[3]);
  if ((across.length() <= 0.0) || (down.length() <= 0.0)) {
    return;
  }
  const double topLength = QLineF(m_frameTopLeft, m_frameTopRight).length();
  const double sideLength = QLineF(m_frameTopLeft, m_frameBottomLeft).length();
  m_frameTopRight = m_frameTopLeft + (unit[1] - unit[0]) * (topLength / across.length());
  m_frameBottomLeft = m_frameTopLeft + (unit[3] - unit[0]) * (sideLength / down.length());
}

void ImageView::applyFrame() {
  const FrameAngles angles(frameAngles(m_xform, m_frameTopLeft, m_frameTopRight, m_frameBottomLeft));
  const double rotation = qBound(-m_maxRotationDeg, angles.rotationDeg, m_maxRotationDeg);
  const double oblique = qBound(-m_maxObliqueDeg, angles.obliqueDeg, m_maxObliqueDeg);
  if (rotation != m_xform.postRotation()) {
    m_xform.setPostRotation(rotation);
  }
  if (oblique != m_xform.postOblique()) {
    m_xform.setPostOblique(oblique);
  }
}

QPointF ImageView::frameCorner(const int idx) const {
  QPointF corner;
  switch (idx) {
    case 0:
      corner = m_frameTopLeft;
      break;
    case 1:
      corner = m_frameTopRight;
      break;
    case 2:
      corner = m_frameTopRight + m_frameBottomLeft - m_frameTopLeft;
      break;
    default:
      corner = m_frameBottomLeft;
      break;
  }
  return imageToWidget().map(corner);
}

void ImageView::paintFrame(QPainter& painter) {
  painter.setWorldMatrixEnabled(false);
  painter.setRenderHints(QPainter::Antialiasing, true);
  painter.setBrush(Qt::NoBrush);

  const QPointF tl(frameCorner(0)), tr(frameCorner(1)), br(frameCorner(2)), bl(frameCorner(3));
  const int columns = std::clamp(static_cast<int>(std::lround(QLineF(tl, tr).length() / kFrameCellSize)), 1, 200);
  const int rows = std::clamp(static_cast<int>(std::lround(QLineF(tl, bl).length() / kFrameCellSize)), 1, 400);

  QPen pen(QColor(0, 0, 0xd1, 130));
  pen.setCosmetic(true);
  pen.setWidthF(1.0);
  painter.setPen(pen);
  QVector<QLineF> lines;
  for (int i = 1; i < columns; ++i) {
    const double t = double(i) / columns;
    lines.push_back(QLineF(tl + (tr - tl) * t, bl + (br - bl) * t));
  }
  for (int i = 1; i < rows; ++i) {
    const double t = double(i) / rows;
    lines.push_back(QLineF(tl + (bl - tl) * t, tr + (br - tr) * t));
  }
  painter.drawLines(lines);

  pen.setColor(QColor(0, 0, 0xd1));
  pen.setWidthF(2.0);
  painter.setPen(pen);
  const QPointF outline[4] = {tl, tr, br, bl};
  painter.drawPolygon(outline, 4);

  QRectF rect(m_handlePixmap.rect());
  for (const QPointF& corner : outline) {
    rect.moveCenter(corner);
    painter.drawPixmap(rect.topLeft(), m_handlePixmap);
  }
}

void ImageView::updateStatusTips() {
  if (m_frameView) {
    interactionState().setDefaultStatusTip(
        tr("The page is shown deskewed. Lay the frame's sides along the column edges to set oblique."));
    for (int i = 0; i < 4; ++i) {
      m_handleInteractors[i].setProximityStatusTip(
          i < 2 ? tr("Drag this corner to rotate: lay the top edge along a text line.")
                : tr("Drag this corner to set oblique: lay the side along a column edge."));
    }
    return;
  }
  interactionState().setDefaultStatusTip(tr("Use Alt+Wheel to rotate or Alt+Shift+Wheel for finer rotation. Ctrl+Wheel zooms."));
  const QString rotationTip(tr("Drag this handle to rotate the image."));
  const QString obliqueTip(tr("Drag this handle to adjust oblique (shear)."));
  for (int i = 0; i < 4; ++i) {
    m_handleInteractors[i].setProximityStatusTip(i < 2 ? rotationTip : obliqueTip);
  }
}
}  // namespace deskew
