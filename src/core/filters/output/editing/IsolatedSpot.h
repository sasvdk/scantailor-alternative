// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>
#include <QPolygonF>
namespace output {
// Conservative local component detection; throws rather than guessing.
QPolygonF isolatedSpotZone(const QImage&, QPointF, double pixelsPerMM, double clickRadiusPixels = 0);
}  // namespace output
