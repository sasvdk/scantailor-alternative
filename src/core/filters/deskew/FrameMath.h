// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_DESKEW_FRAMEMATH_H_
#define SCANTAILOR_DESKEW_FRAMEMATH_H_

#include <QPointF>
#include <QPolygonF>
#include <QRectF>

class QImage;

class ImageTransformation;

namespace deskew {
/**
 * Geometry of the Deskew "Frame" view: a parallelogram the user lays over the
 * page so that its top edge follows a text line and its sides
 * follow the column edges.  Rotation plus oblique (shear) turns such a
 * parallelogram into a rectangle, so its shape fully determines both angles.
 * All points are in original image coordinates.
 */
struct FrameAngles {
  double rotationDeg;
  double obliqueDeg;
};

/**
 * The post-rotation and post-oblique angles that make the top edge
 * (topLeft -> topRight) horizontal and the left edge (topLeft -> bottomLeft)
 * vertical.  Only the pre-rotation part of \p xform (orthogonal rotation,
 * DPI equalisation, pre-crop) is used; its own rotation and oblique are ignored.
 * The result is not clamped.
 */
FrameAngles frameAngles(const ImageTransformation& xform,
                        const QPointF& topLeft,
                        const QPointF& topRight,
                        const QPointF& bottomLeft);

/**
 * The parallelogram (top-left, top-right, bottom-right, bottom-left) that
 * \p xform maps onto the axis-aligned \p outputRect, in original image coordinates.
 */
QPolygonF frameForOutputRect(const ImageTransformation& xform, const QRectF& outputRect);
/**
 * The text block of the page: the axis-aligned rectangle in \p xform's output
 * (corrected) coordinates that holds the page's ink, found from dense ink
 * columns and rows so that specks, scan edges and thin margins notes are left
 * out.  \p image may be a downscaled copy of the original image.  Returns an
 * empty rectangle when the page has too little ink to tell.
 */
QRectF textBlockInOutput(const QImage& image, const ImageTransformation& xform);
}  // namespace deskew

#endif  // ifndef SCANTAILOR_DESKEW_FRAMEMATH_H_
