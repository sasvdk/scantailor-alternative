// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
// A rewound polygon uses opposite copies of an edge to bridge a hole.
// Such edges have no area and must not appear as editable outlines.
inline bool zoneBridgeEdge(const QPolygonF& polygon, const QPointF& a, const QPointF& b) {
  for (int i = 0; i + 1 < polygon.size(); ++i)
    if (polygon[i] == b && polygon[i + 1] == a)
      return true;
  return false;
}
inline void drawZonePolyline(QPainter& painter, const QPolygonF& points, const QPolygonF& polygon) {
  QPainterPath outline;
  for (int i = 0; i + 1 < points.size(); ++i)
    if (!zoneBridgeEdge(polygon, points[i], points[i + 1])) {
      outline.moveTo(points[i]);
      outline.lineTo(points[i + 1]);
    }
  painter.drawPath(outline);
}
inline QPainterPath zoneAreaPath(const QPolygonF& polygon) {
  QPainterPath path;
  path.setFillRule(Qt::WindingFill);
  path.addPolygon(polygon);
  path.closeSubpath();
  return path.simplified();
}
