// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>
#include <QPolygonF>
#include <boost/function.hpp>
#include <functional>
#include <vector>
#include "Zone.h"
#include "filters/output/FillColorProperty.h"
class ZoneSet;
namespace output {
// Bulk presets are anchored to the final output canvas, independent of source
// cropping, margin alignment, DPI and dewarping.
inline QPolygonF fillZonePolygon(const Zone& zone,
                                 const boost::function<QPointF(const QPointF&)>& map,
                                 const QSize& size) {
  if (!zone.properties().locateOrDefault<FillColorProperty>()->outputRelative())
    return zone.spline().transformed(map).toPolygon();
  QPolygonF polygon;
  for (auto point : zone.spline().toPolygon())
    polygon << QPointF(point.x() * size.width(), point.y() * size.height());
  return polygon;
}

// Compatibility entry point: repair polygons no longer exclude immutable donor pixels.
QPolygonF findMarginTextureSource(const QImage& image,
                                  const QPolygonF& target,
                                  const std::vector<QPolygonF>& exclusions,
                                  double pixelsPerMM = 0.0);
// All candidates are verified against immutable full-resolution donor pixels.
// missingPaper (optional, same size as image): non-zero where the page has no scanned paper (offcut).
std::vector<QPolygonF> findMarginTextureSources(const QImage& image,
                                                const QPolygonF& target,
                                                double pixelsPerMM = 0.0,
                                                const std::function<void()>& cancel = {},
                                                const QImage& missingPaper = QImage());
QPolygonF findOffcutTextureSource(const QImage&,
                                  const QPolygonF&,
                                  const std::vector<QPolygonF>&,
                                  double,
                                  const std::function<void()>& cancel = {});
bool fillOffcutsFromPaper(QImage& image,
                          const QImage& donorImage,
                          const QImage& offcutMask,
                          const std::vector<QPolygonF>& exclusions,
                          double pixelsPerMM,
                          const std::function<void()>& cancel = {},
                          const std::vector<QPolygonF>& preferredSources = {});
QImage renderFillZonesToSource(const QImage& source, const ZoneSet& zones);
QString textureFillCacheSignature(const ZoneSet& zones);
// All polygons are in output coordinates. A nonzero feather extends OUTSIDE the target.
void validateTextureSource(const QSize& imageSize, const QPolygonF& target, const QPolygonF& source);
// Preview-only, unique RGB32 working canvas. Export keeps its existing path.
QRect applyTextureFillPreview(QImage& image,
                              const QImage& sampleImage,
                              const QPolygonF& target,
                              const QPolygonF& source,
                              quint32 seed,
                              const std::function<void()>& cancel,
                              double featherMM,
                              double pixelsPerMM,
                              const QImage& missingPaperMask,
                              const QImage& evidenceImage,
                              const std::vector<QPolygonF>& extraSources = {},
                              bool grainOnly = false);
void applyTextureFill(QImage& image,
                      const QImage& sampleImage,
                      const QPolygonF& target,
                      const QPolygonF& source,
                      quint32 seed,
                      const std::function<void()>& cancel = {},
                      double featherMM = 0.0,
                      double pixelsPerMM = 0.0,
                      const QImage& missingPaperMask = QImage(),
                      const QImage& evidenceImage = QImage(),
                      bool fillingOffcuts = false,
                      const std::vector<QPolygonF>& extraSources = {},
                      bool grainOnly = false);
}  // namespace output
