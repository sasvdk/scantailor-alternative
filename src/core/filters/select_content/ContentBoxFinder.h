// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_SELECT_CONTENT_CONTENTBOXFINDER_H_
#define SCANTAILOR_SELECT_CONTENT_CONTENTBOXFINDER_H_

#include <BinaryThreshold.h>
#include <QRectF>

class TaskStatus;
class DebugImages;
class FilterData;
class QImage;
class QRect;
class QRectF;

namespace imageproc {
class BinaryImage;
class ConnComp;

class SEDM;
}  // namespace imageproc

namespace select_content {
class GarbageMap;

class ContentBoxFinder {
 public:
  static QRectF findContentBox(const TaskStatus& status,
                               const FilterData& data,
                               const QRectF& pageRect,
                               DebugImages* dbg = nullptr);

  static void segmentGarbage(const imageproc::BinaryImage& garbage,
                             imageproc::BinaryImage& horGarbage,
                             imageproc::BinaryImage& vertGarbage,
                             DebugImages* dbg);

  static void trimContentBlocksInPlace(const imageproc::BinaryImage& content, imageproc::BinaryImage& contentBlocks);

  static void inPlaceRemoveAreasTouchingBorders(imageproc::BinaryImage& contentBlocks, DebugImages* dbg);

  static imageproc::BinaryImage estimateTextMask(const imageproc::BinaryImage& content,
                                                 const imageproc::BinaryImage& contentBlocks,
                                                 DebugImages* dbg,
                                                 imageproc::BinaryImage* wideLines = nullptr,
                                                 imageproc::BinaryImage* printLines = nullptr);

  static void filterShadows(const TaskStatus& status, imageproc::BinaryImage& shadows, DebugImages* dbg);

  static QRect trimLeft(const imageproc::BinaryImage& content,
                        const imageproc::BinaryImage& contentBlocks,
                        const imageproc::BinaryImage& textMask,
                        const QRect& area,
                        GarbageMap& garbage,
                        DebugImages* dbg);

  static QRect trimRight(const imageproc::BinaryImage& content,
                         const imageproc::BinaryImage& contentBlocks,
                         const imageproc::BinaryImage& textMask,
                         const QRect& area,
                         GarbageMap& garbage,
                         DebugImages* dbg);

  static QRect trimTop(const imageproc::BinaryImage& content,
                       const imageproc::BinaryImage& contentBlocks,
                       const imageproc::BinaryImage& textMask,
                       const QRect& area,
                       GarbageMap& garbage,
                       DebugImages* dbg);

  static QRect trimBottom(const imageproc::BinaryImage& content,
                          const imageproc::BinaryImage& contentBlocks,
                          const imageproc::BinaryImage& textMask,
                          const QRect& area,
                          GarbageMap& garbage,
                          DebugImages* dbg);

  static QRect trim(const imageproc::BinaryImage& content,
                    const imageproc::BinaryImage& contentBlocks,
                    const imageproc::BinaryImage& textMask,
                    const QRect& area,
                    const QRect& newArea,
                    const QRect& removedArea,
                    GarbageMap& garbage,
                    bool& canRetryGrouped,
                    DebugImages* dbg);
};
}  // namespace select_content
#endif  // ifndef SCANTAILOR_SELECT_CONTENT_CONTENTBOXFINDER_H_
