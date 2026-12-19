// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "Transform.h"

#include <QDebug>
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <exception>
#include <stdexcept>
#include <thread>
#include <vector>

#include "BadAllocIfNull.h"
#include "ColorMixer.h"
#include "Grayscale.h"
#include "TransformRows.h"

namespace imageproc {
namespace {
using namespace transform_detail;

template <typename ImageT>
void fixDpiInPlace(ImageT& dst, const QImage& src, const QTransform& xform) {
  QLineF horLine(0, 0, src.dotsPerMeterX(), 0);
  QLineF verLine(0, 0, 0, src.dotsPerMeterY());
  dst.setDotsPerMeterX(qRound(xform.map(horLine).length()));
  dst.setDotsPerMeterY(qRound(xform.map(verLine).length()));
}
}  // namespace

QImage transform(const QImage& src,
                 const QTransform& xform,
                 const QRect& dstRect,
                 const OutsidePixels outsidePixels,
                 const QSizeF& minMappingArea) {
  if (src.isNull() || dstRect.isEmpty()) {
    return QImage();
  }
  if (!xform.isAffine()) {
    throw std::invalid_argument("transform: only affine transformations are supported");
  }
  if (!dstRect.isValid()) {
    throw std::invalid_argument("transform: dstRect is invalid");
  }

  auto isOpaqueGray
      = [](QRgb rgba) { return qAlpha(rgba) == 0xff && qRed(rgba) == qBlue(rgba) && qRed(rgba) == qGreen(rgba); };
  switch (src.format()) {
    case QImage::Format_Invalid:
      return QImage();
    case QImage::Format_Indexed8:
    case QImage::Format_Mono:
    case QImage::Format_MonoLSB:
      if (src.allGray() && isOpaqueGray(outsidePixels.rgba())) {
        // The palette of src may be non-standard, so we create a GrayImage,
        // which is guaranteed to have a standard palette.
        GrayImage graySrc(src);
        GrayImage grayDst(dstRect.size());
        using AccumType = uint32_t;
        transformGeneric<uint8_t, GrayColorMixer<AccumType>>(
            graySrc.data(), graySrc.stride(), src.size(), grayDst.data(), grayDst.stride(), xform, dstRect,
            outsidePixels.grayLevel(), outsidePixels.flags(), minMappingArea);

        fixDpiInPlace(grayDst, src, xform);
        return grayDst;
      }
      // fall through
    default:
      if (!src.hasAlphaChannel() && (qAlpha(outsidePixels.rgba()) == 0xff)) {
        const QImage srcRgb32(src.convertToFormat(QImage::Format_RGB32));
        badAllocIfNull(srcRgb32);
        QImage dst(dstRect.size(), QImage::Format_RGB32);
        badAllocIfNull(dst);

        transformGeneric<uint32_t, RgbMixer>((const uint32_t*) srcRgb32.bits(), srcRgb32.bytesPerLine() / 4,
                                             srcRgb32.size(), (uint32_t*) dst.bits(), dst.bytesPerLine() / 4, xform,
                                             dstRect, outsidePixels.rgb(), outsidePixels.flags(), minMappingArea);

        fixDpiInPlace(dst, src, xform);
        return dst;
      } else {
        const QImage srcArgb32(src.convertToFormat(QImage::Format_ARGB32));
        badAllocIfNull(srcArgb32);
        QImage dst(dstRect.size(), QImage::Format_ARGB32);
        badAllocIfNull(dst);

        using AccumType = float;
        transformGeneric<uint32_t, ArgbColorMixer<AccumType>>(
            (const uint32_t*) srcArgb32.bits(), srcArgb32.bytesPerLine() / 4, srcArgb32.size(), (uint32_t*) dst.bits(),
            dst.bytesPerLine() / 4, xform, dstRect, outsidePixels.rgba(), outsidePixels.flags(), minMappingArea);

        fixDpiInPlace(dst, src, xform);
        return dst;
      }
  }
}  // transform

GrayImage transformToGray(const QImage& src,
                          const QTransform& xform,
                          const QRect& dstRect,
                          const OutsidePixels outsidePixels,
                          const QSizeF& minMappingArea) {
  if (src.isNull() || dstRect.isEmpty()) {
    return GrayImage();
  }
  if (!xform.isAffine()) {
    throw std::invalid_argument("transformToGray: only affine transformations are supported");
  }
  if (!dstRect.isValid()) {
    throw std::invalid_argument("transformToGray: dstRect is invalid");
  }

  const GrayImage graySrc(src);
  GrayImage dst(dstRect.size());

  using AccumType = unsigned;
  transformGeneric<uint8_t, GrayColorMixer<AccumType>>(graySrc.data(), graySrc.stride(), graySrc.size(), dst.data(),
                                                       dst.stride(), xform, dstRect, outsidePixels.grayLevel(),
                                                       outsidePixels.flags(), minMappingArea);

  fixDpiInPlace(dst, src, xform);
  return dst;
}
}  // namespace imageproc
