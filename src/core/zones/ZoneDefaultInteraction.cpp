// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "ZoneDefaultInteraction.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include "ZoneOutline.h"
#include <QShortcut>


#include "ImageViewBase.h"
#include "SerializableSpline.h"
#include "ZoneInteractionContext.h"

ZoneDefaultInteraction::ZoneDefaultInteraction(ZoneInteractionContext& context)
    : m_context(context), m_dragHandler(context.imageView()), m_dragWatcher(m_dragHandler) {
  makeLastFollower(m_dragHandler);
  m_dragHandler.makeFirstFollower(m_dragWatcher);

  m_vertexProximity.setProximityStatusTip(
      tr("Drag the vertex. Hold Ctrl to make the vertex angle right. Press D to delete the vertex."));
  m_segmentProximity.setProximityStatusTip(tr("Click to create a new vertex here."));
  m_zoneAreaProximity.setProximityStatusTip(
      tr("Right click to edit zone properties. Hold Shift to drag the zone or "
         "Shift+Ctrl to copy. Press Del to delete this zone."));
  m_zoneAreaDragProximity.setProximityStatusTip(tr("Hold left mouse button to drag the zone."));
  m_zoneAreaDragProximity.setProximityCursor(Qt::DragMoveCursor);
  m_zoneAreaDragCopyProximity.setProximityStatusTip(tr("Hold left mouse button to copy and drag the zone."));
  m_zoneAreaDragCopyProximity.setProximityCursor(Qt::DragCopyCursor);
  m_context.imageView().interactionState().setDefaultStatusTip(
      tr("Click to start creating a new zone. Ctrl+Alt+Click to copy the latest created zone. Use Z, X and C keys to "
         "switch zone creation mode."));
  if (m_context.rectangleDragEnabled())
    m_context.imageView().interactionState().setDefaultStatusTip(
        tr("Shift-drag for a rectangle. Ctrl+Shift-drag outside a zone fills everything outside the rectangle. Click "
           "to draw a polygon. Shift+Ctrl-drag on a zone copies it. Esc, Del or Backspace right after creating a zone "
           "removes it."));

  m_rectangleCapture.setInteractionCursor(Qt::CrossCursor);
  m_rectangleCapture.setInteractionStatusTip(
      tr("Drag to resize the fill rectangle. Release to finish. Escape cancels."));
  if (m_context.rectangleDragEnabled()) {
    m_zoneAreaProximity.setProximityStatusTip(
        tr("Right click to edit this zone. Shift-drag creates a rectangle; Shift+Ctrl-drag copies this zone. Del "
           "deletes it."));
    m_zoneAreaDragProximity.setProximityStatusTip(tr("Shift-drag to create a rectangular fill zone."));
    m_zoneAreaDragProximity.setProximityCursor(Qt::CrossCursor);
  }
  m_removeZoneShortcut = std::make_unique<QShortcut>(Qt::Key_Delete, &m_context.imageView());
  m_removeVertexShortcut = std::make_unique<QShortcut>(Qt::Key_D, &m_context.imageView());
  QObject::connect(m_removeZoneShortcut.get(), &QShortcut::activated, &m_context.imageView(),
                   std::bind(&ZoneDefaultInteraction::removeZoneUnderMouse, this));
  QObject::connect(m_removeVertexShortcut.get(), &QShortcut::activated, &m_context.imageView(),
                   std::bind(&ZoneDefaultInteraction::removeVertexUnderMouse, this));
}

void ZoneDefaultInteraction::onPaint(QPainter& painter, const InteractionState& interaction) {
  painter.setWorldMatrixEnabled(false);
  painter.setRenderHint(QPainter::Antialiasing);

  if (m_rectangleActive) {
    const QRectF rect = QRectF(m_rectangleStart, m_rectangleEnd).normalized();
    painter.setPen(QPen(QColor(255, 170, 0), 1, Qt::DashLine));
    if (m_inverseRectangle && m_context.pageAreaProvider) {
      // Shade what will be filled: the page outside the rectangle.
      QPainterPath outside;
      outside.addPolygon(m_context.imageView().imageToWidget().map(QPolygonF(m_context.pageAreaProvider())));
      QPainterPath inside;
      inside.addRect(rect);
      painter.fillPath(outside.subtracted(inside), QColor(255, 170, 0, 60));
      painter.setBrush(Qt::NoBrush);
    } else {
      painter.setBrush(QColor(255, 170, 0, 35));
    }
    painter.drawRect(rect);
  }
  const QTransform toScreen(m_context.imageView().imageToWidget());

  for (const EditableZoneSet::Zone& zone : m_context.zones()) {
    const EditableSpline::Ptr& spline = zone.spline();
    if (m_context.isOutlineHidden(spline))
      continue;
    m_visualizer.prepareForSpline(painter, spline);
    QPolygonF points;

    if (!interaction.captured() && interaction.proximityLeader(m_vertexProximity)
        && (spline == m_nearestVertexSpline)) {
      SplineVertex::Ptr vertex(m_nearestVertex->next(SplineVertex::LOOP));
      for (; vertex != m_nearestVertex; vertex = vertex->next(SplineVertex::LOOP)) {
        points.push_back(toScreen.map(vertex->point()));
      }
      drawZonePolyline(painter, points, toScreen.map(spline->toPolygon()));
    } else if (!interaction.captured() && interaction.proximityLeader(m_segmentProximity)
               && (spline == m_nearestSegmentSpline)) {
      SplineVertex::Ptr vertex(m_nearestSegment.prev);
      do {
        vertex = vertex->next(SplineVertex::LOOP);
        points.push_back(toScreen.map(vertex->point()));
      } while (vertex != m_nearestSegment.prev);
      drawZonePolyline(painter, points, toScreen.map(spline->toPolygon()));
    } else {
      m_visualizer.drawSpline(painter, toScreen, spline);
    }
  }

  if (interaction.proximityLeader(m_vertexProximity)) {
    // Draw the two adjacent edges in gradient red-to-orange.
    QLinearGradient gradient;  // From inactive to active point.
    gradient.setColorAt(0.0, m_visualizer.solidColor());
    gradient.setColorAt(1.0, m_visualizer.highlightDarkColor());

    QPen pen(painter.pen());

    const QPointF prev(toScreen.map(m_nearestVertex->prev(SplineVertex::LOOP)->point()));
    const QPointF pt(toScreen.map(m_nearestVertex->point()));
    const QPointF next(toScreen.map(m_nearestVertex->next(SplineVertex::LOOP)->point()));

    gradient.setStart(prev);
    gradient.setFinalStop(pt);
    pen.setBrush(gradient);
    painter.setPen(pen);
    if (!zoneBridgeEdge(toScreen.map(m_nearestVertexSpline->toPolygon()), prev, pt))
      painter.drawLine(prev, pt);

    gradient.setStart(next);
    pen.setBrush(gradient);
    painter.setPen(pen);
    if (!zoneBridgeEdge(toScreen.map(m_nearestVertexSpline->toPolygon()), next, pt))
      painter.drawLine(next, pt);

    // Visualize the highlighted vertex.
    const QPointF screenVertex(toScreen.map(m_nearestVertex->point()));
    m_visualizer.drawVertex(painter, screenVertex, m_visualizer.highlightBrightColor());
  } else if (interaction.proximityLeader(m_segmentProximity)) {
    const QLineF line(toScreen.map(m_nearestSegment.toLine()));
    // Draw the highlighted edge in orange.
    QPen pen(painter.pen());
    pen.setColor(m_visualizer.highlightDarkColor());
    painter.setPen(pen);
    painter.drawLine(line);

    m_visualizer.drawVertex(painter, m_screenPointOnSegment, m_visualizer.highlightBrightColor());
  } else if (!interaction.captured()) {
    m_visualizer.drawVertex(painter, m_screenMousePos, m_visualizer.solidColor());
  }
}  // ZoneDefaultInteraction::onPaint

void ZoneDefaultInteraction::onProximityUpdate(const QPointF& mousePos, InteractionState& interaction) {
  m_screenMousePos = mousePos;

  const QTransform toScreen(m_context.imageView().imageToWidget());
  const QTransform fromScreen(m_context.imageView().widgetToImage());
  const QPointF imageMousePos(fromScreen.map(mousePos));

  m_nearestVertex.reset();
  m_nearestVertexSpline.reset();
  m_nearestSegment = SplineSegment();
  m_nearestSegmentSpline.reset();
  m_splineUnderMouse.reset();

  Proximity bestVertexProximity;
  Proximity bestSegmentProximity;

  for (const EditableZoneSet::Zone& zone : m_context.zones()) {
    const EditableSpline::Ptr& spline = zone.spline();
    if (m_context.isOutlineHidden(spline))
      continue;

    if (spline->toPolygon().containsPoint(imageMousePos, Qt::WindingFill)) {
      m_splineUnderMouse = spline;
    }

    // Process vertices.
    for (SplineVertex::Ptr vert(spline->firstVertex()); vert; vert = vert->next(SplineVertex::NO_LOOP)) {
      const Proximity proximity(mousePos, toScreen.map(vert->point()));
      if (proximity < bestVertexProximity) {
        m_nearestVertex = vert;
        m_nearestVertexSpline = spline;
        bestVertexProximity = proximity;
      }
    }
    // Process segments.
    for (EditableSpline::SegmentIterator it(*spline); it.hasNext();) {
      const SplineSegment segment(it.next());
      if (zoneBridgeEdge(spline->toPolygon(), segment.toLine().p1(), segment.toLine().p2()))
        continue;
      const QLineF line(toScreen.map(segment.toLine()));
      QPointF pointOnSegment;
      const Proximity proximity(Proximity::pointAndLineSegment(mousePos, line, &pointOnSegment));
      if (proximity < bestSegmentProximity) {
        m_nearestSegment = segment;
        m_nearestSegmentSpline = spline;
        bestSegmentProximity = proximity;
        m_screenPointOnSegment = pointOnSegment;
      }
    }
  }

  interaction.updateProximity(m_vertexProximity, bestVertexProximity, 2);
  interaction.updateProximity(m_segmentProximity, bestSegmentProximity, 1);

  if (m_splineUnderMouse) {
    const Proximity zoneAreaProximity(std::min(bestVertexProximity, bestSegmentProximity));
    interaction.updateProximity(m_zoneAreaProximity, zoneAreaProximity, -1, zoneAreaProximity);
    if (interaction.keyboardModifiers() == Qt::ShiftModifier) {
      interaction.updateProximity(m_zoneAreaDragProximity, Proximity::fromSqDist(0), 0);
    } else if (interaction.keyboardModifiers() == (Qt::ShiftModifier | Qt::ControlModifier)) {
      interaction.updateProximity(m_zoneAreaDragCopyProximity, Proximity::fromSqDist(0), 0);
    }
  }
}  // ZoneDefaultInteraction::onProximityUpdate

void ZoneDefaultInteraction::onMousePressEvent(QMouseEvent* event, InteractionState& interaction) {
  if (m_rectangleActive && event->button() == Qt::RightButton) {
    m_rectangleActive = false;
    m_rectangleCapture.release();
    event->accept();
    m_context.imageView().update();
    return;
  }
  if (interaction.captured()) {
    return;
  }
  const bool inverse = event->modifiers() == (Qt::ShiftModifier | Qt::ControlModifier)
                       && m_context.inverseRectangleCommand && !m_splineUnderMouse;
  if (m_context.rectangleDragEnabled() && event->button() == Qt::LeftButton
      && (event->modifiers() == Qt::ShiftModifier || inverse)) {
    m_inverseRectangle = inverse;
    m_rectangleStart = m_rectangleEnd = event->position();
    m_rectangleActive = true;
    interaction.capture(m_rectangleCapture);
    event->accept();
    m_context.imageView().update();
    return;
  }
  if (event->button() != Qt::LeftButton) {
    return;
  }

  if (interaction.proximityLeader(m_vertexProximity)) {
    makePeerPreceeder(*m_context.createVertexDragInteraction(interaction, m_nearestVertexSpline, m_nearestVertex));
    delete this;
    event->accept();
  } else if (interaction.proximityLeader(m_segmentProximity)) {
    const QTransform fromScreen(m_context.imageView().widgetToImage());
    SplineVertex::Ptr vertex(m_nearestSegment.splitAt(fromScreen.map(m_screenPointOnSegment)));
    makePeerPreceeder(*m_context.createVertexDragInteraction(interaction, m_nearestSegmentSpline, vertex));
    delete this;
    event->accept();
  } else if (interaction.proximityLeader(m_zoneAreaDragProximity)) {
    makePeerPreceeder(*m_context.createZoneDragInteraction(interaction, m_splineUnderMouse));
    delete this;
    event->accept();
  } else if (interaction.proximityLeader(m_zoneAreaDragCopyProximity)) {
    auto newSpline = std::make_shared<EditableSpline>(SerializableSpline(*m_splineUnderMouse));
    m_context.zones().addZone(newSpline, *m_context.zones().propertiesFor(m_splineUnderMouse));
    makePeerPreceeder(*m_context.createZoneDragInteraction(interaction, newSpline));
    delete this;
    event->accept();
  } else if ((m_context.getZoneCreationMode() == ZoneCreationMode::LASSO) && (event->modifiers() == Qt::NoModifier)) {
    makePeerPreceeder(*m_context.createZoneCreationInteraction(interaction));
    delete this;
    event->accept();
  }
}

void ZoneDefaultInteraction::onMouseReleaseEvent(QMouseEvent* event, InteractionState& interaction) {
  if (m_rectangleActive && event->button() == Qt::LeftButton) {
    m_rectangleEnd = event->position();
    QRectF rect = QRectF(m_rectangleStart, m_rectangleEnd).normalized();
    m_rectangleActive = false;
    m_rectangleCapture.release();
    if (rect.width() >= 4 && rect.height() >= 4) {
      QPolygonF points{rect.topLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()};
      points = m_context.imageView().widgetToImage().map(points);
      if (m_inverseRectangle)
        m_context.inverseRectangleCommand(points);
      else {
        auto spline = std::make_shared<EditableSpline>(SerializableSpline(points));
        if (m_context.newZoneProperties)
          m_context.zones().addZone(spline, m_context.newZoneProperties(points));
        else
          m_context.zones().addZone(spline);
        m_context.zones().commit();
      }
    }
    event->accept();
    m_context.imageView().update();
    return;
  }
  if (event->button() != Qt::LeftButton) {
    return;
  }

  if (!interaction.captured()) {
    return;
  }
  if (!m_dragHandler.isActive() || m_dragWatcher.haveSignificantDrag()) {
    return;
  }

  if (interaction.keyboardModifiers() == (Qt::ControlModifier | Qt::AltModifier)) {
    const QTransform fromScreen(m_context.imageView().widgetToImage());

    EditableZoneSet::const_iterator latestZone = --m_context.zones().end();
    if (latestZone != m_context.zones().end()) {
      SerializableSpline serializableSpline(*(*latestZone).spline());

      const QPointF oldCenter = serializableSpline.toPolygon().boundingRect().center();
      const QPointF newCenter = fromScreen.map(event->pos() + QPointF(0.5, 0.5));
      const QPointF shift = newCenter - oldCenter;

      serializableSpline = serializableSpline.transformed(QTransform().translate(shift.x(), shift.y()));

      auto newSpline = std::make_shared<EditableSpline>(serializableSpline);
      m_context.zones().addZone(newSpline, *(*latestZone).properties());
      m_context.zones().commit();
    }

    m_context.imageView().update();
    return;
  }

  makePeerPreceeder(*m_context.createZoneCreationInteraction(interaction));
  delete this;
  event->accept();
}

void ZoneDefaultInteraction::onMouseMoveEvent(QMouseEvent* event, InteractionState& interaction) {
  if (m_rectangleActive) {
    m_rectangleEnd = event->position();
    event->accept();
    m_context.imageView().update();
    return;
  }
  const QTransform toScreen(m_context.imageView().imageToWidget());

  m_screenMousePos = toScreen.map(event->pos() + QPointF(0.5, 0.5));
  m_context.imageView().update();
}

void ZoneDefaultInteraction::onKeyPressEvent(QKeyEvent* event, InteractionState& interaction) {
  if (m_rectangleActive && event->key() == Qt::Key_Escape) {
    m_rectangleActive = false;
    m_rectangleCapture.release();
    event->accept();
    m_context.imageView().update();
    return;
  }
  if (!m_rectangleActive && !interaction.captured() && event->modifiers() == Qt::NoModifier
      && (event->key() == Qt::Key_Escape || event->key() == Qt::Key_Backspace) && m_context.removeLastCreatedZone
      && m_context.removeLastCreatedZone()) {
    event->accept();
    m_context.imageView().update();
  }
}

void ZoneDefaultInteraction::onKeyReleaseEvent(QKeyEvent* event, InteractionState& interaction) {}

void ZoneDefaultInteraction::onContextMenuEvent(QContextMenuEvent* event, InteractionState& interaction) {
  if (m_rectangleActive) {
    m_rectangleActive = false;
    m_rectangleCapture.release();
    event->accept();
    m_context.imageView().update();
    return;
  }
  event->accept();
  m_context.setLastContextMenuScreenPos(event->globalPos());  // Multi-monitor: use event position (issue #75).

  InteractionHandler* cmInteraction = m_context.createContextMenuInteraction(interaction);
  if (!cmInteraction) {
    return;
  }

  makePeerPreceeder(*cmInteraction);
  delete this;
}

void ZoneDefaultInteraction::removeZoneUnderMouse() {
  // Right after creating a zone, Del removes that zone wherever the mouse is.
  if (!m_rectangleActive && m_context.removeLastCreatedZone && m_context.removeLastCreatedZone()) {
    m_context.imageView().update();
    return;
  }
  if (m_splineUnderMouse) {
    m_context.zones().removeZone(m_splineUnderMouse);
    m_context.zones().commit();
    m_context.imageView().update();
  }
}

void ZoneDefaultInteraction::removeVertexUnderMouse() {
  if ((m_nearestVertex && m_nearestVertexSpline) && m_nearestVertexSpline->hasAtLeastSegments(4)
      && m_context.imageView().interactionState().proximityLeader(m_vertexProximity)) {
    m_nearestVertex->remove();
    m_context.zones().commit();
    m_context.imageView().update();
  }
}
