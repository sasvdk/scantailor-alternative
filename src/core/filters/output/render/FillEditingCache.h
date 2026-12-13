// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QString>
#include <QSize>
class QFileInfo;
class PageId;
class QPolygonF;
class ImageTransformation;
class ZoneSet;
namespace output {
class OutputImageParams;
class Params;
QString fillEditingCachePath(const QString& outputPath,
                             const OutputImageParams& output,
                             const ZoneSet& pictures,
                             const ZoneSet& fills,
                             const Params& params,
                             const QFileInfo& source,
                             const PageId& page,
                             const ImageTransformation& transform,
                             const QPolygonF& content,
                             int sourceDpmX,
                             int sourceDpmY,
                             bool solidBase,
                             const QString& baseSignature = QString());
bool reusableSolidFillBase(const Params& params,
                           const ZoneSet& fills,
                           const QSize& contentSize,
                           bool allowBackground = false);
bool validateFillEditingCache(const QString& path, const QSize& expectedSize);
void stampFillEditingCache(const QString& path, const QSize& size);
}  // namespace output
