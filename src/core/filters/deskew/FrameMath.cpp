// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "FrameMath.h"

#include <Constants.h>

#include <QImage>
#include <QTransform>
#include <algorithm>
#include <vector>
#include <cmath>

#include "ImageTransformation.h"
#include "BinaryThreshold.h"

namespace deskew {
FrameAngles frameAngles(const ImageTransformation& xform,
                        const QPointF& topLeft,
                        const QPointF& topRight,
                        const QPointF& bottomLeft) {
  // Space in which ImageTransformation applies rotation and then oblique.
  ImageTransformation unrotated(xform);
  unrotated.setPostRotation(0.0);
  unrotated.setPostOblique(0.0);
  const QTransform& toPreRotate = unrotated.transform();
  const QPointF origin(toPreRotate.map(topLeft));
  const QPointF top(toPreRotate.map(topRight) - origin);
  const QPointF side(toPreRotate.map(bottomLeft) - origin);

  // QTransform::rotate(a) maps (1, 0) to (cos a, sin a): rotate the top edge onto the x axis.
  const double rotationRad = -std::atan2(top.y(), top.x());
  const double c = std::cos(rotationRad);
  const double s = std::sin(rotationRad);
  const double sideX = side.x() * c - side.y() * s;
  const double sideY = side.x() * s + side.y() * c;

  // Oblique maps (x, y) to (x - k*y, y) with k = tan(oblique / 2), see
  // ImageTransformation::calcPostRotateXform(). The side becomes vertical for k = sideX / sideY.
  const double k = (sideY != 0.0) ? sideX / sideY : 0.0;
  return {rotationRad * constants::RAD2DEG, 2.0 * std::atan(k) * constants::RAD2DEG};
}

QPolygonF frameForOutputRect(const ImageTransformation& xform, const QRectF& outputRect) {
  const QTransform& back = xform.transformBack();
  QPolygonF frame;
  frame << back.map(outputRect.topLeft()) << back.map(outputRect.topRight()) << back.map(outputRect.bottomRight())
        << back.map(outputRect.bottomLeft());
  return frame;
}
namespace {
// First index from the start where the ink of a run of bins reaches the threshold.
int denseStart(const std::vector<int>& hist, int from, int to, int step, int run, double threshold) {
  for (int i = from; i != to; i += step) {
    double sum = 0.0;
    int n = 0;
    for (int j = 0; j < run; ++j) {
      const int k = i + j * step;
      if ((step > 0 && k >= to) || (step < 0 && k <= to)) {
        break;
      }
      sum += hist[k];
      ++n;
    }
    if (n == run && sum / n >= threshold) {
      return i;
    }
  }
  return -1;
}

// Outer edges of the dense part of a projection, ignoring a margin at both ends.
bool denseRange(const std::vector<int>& hist, int& first, int& last) {
  const int n = static_cast<int>(hist.size());
  const int margin = std::max(1, n / 50);
  if (n < 20) {
    return false;
  }
  std::vector<int> inner(hist.begin() + margin, hist.end() - margin);
  std::sort(inner.begin(), inner.end());
  const double threshold = 0.1 * inner[(inner.size() * 3) / 4];
  if (threshold <= 0.0) {
    return false;
  }
  const int run = std::max(3, n / 60);
  first = denseStart(hist, margin, n - margin, 1, run, threshold);
  last = denseStart(hist, n - margin - 1, margin - 1, -1, run, threshold);
  return first >= 0 && last > first;
}
}  // namespace

QRectF textBlockInOutput(const QImage& image, const ImageTransformation& xform) {
  if (image.isNull()) {
    return QRectF();
  }
  const QImage gray(image.convertToFormat(QImage::Format_Grayscale8));
  const int threshold = imageproc::BinaryThreshold::otsuThreshold(gray);
  const QRectF out(xform.resultingRect());
  if (out.width() < 20 || out.height() < 20) {
    return QRectF();
  }
  const QTransform toOutput(QTransform::fromScale(xform.origRect().width() / image.width(),
                                                  xform.origRect().height() / image.height())
                            * xform.transform());
  const int columns = std::clamp(static_cast<int>(out.width() / 2), 50, 2000);
  const int rows = std::clamp(static_cast<int>(out.height() / 2), 50, 2000);
  std::vector<int> colHist(columns), rowHist(rows);
  for (int y = 0; y < gray.height(); ++y) {
    const uchar* line = gray.constScanLine(y);
    for (int x = 0; x < gray.width(); ++x) {
      if (line[x] >= threshold) {
        continue;
      }
      const QPointF p(toOutput.map(QPointF(x + 0.5, y + 0.5)));
      const int c = static_cast<int>((p.x() - out.left()) / out.width() * columns);
      const int r = static_cast<int>((p.y() - out.top()) / out.height() * rows);
      if (c >= 0 && c < columns && r >= 0 && r < rows) {
        ++colHist[c];
        ++rowHist[r];
      }
    }
  }
  int left = 0, right = 0, top = 0, bottom = 0;
  if (!denseRange(colHist, left, right) || !denseRange(rowHist, top, bottom)) {
    return QRectF();
  }
  return QRectF(out.left() + out.width() * left / columns, out.top() + out.height() * top / rows,
                out.width() * (right + 1 - left) / columns, out.height() * (bottom + 1 - top) / rows);
}

}  // namespace deskew
