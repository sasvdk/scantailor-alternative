// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "ContentBoxFinder.h"

#include <Binarize.h>
#include <BinaryImage.h>
#include <ConnComp.h>
#include <ConnCompEraserExt.h>
#include <Connectivity.h>
#include <ConnectivityMap.h>
#include <GrayRasterOp.h>
#include <InfluenceMap.h>
#include <MaxWhitespaceFinder.h>
#include <Morphology.h>
#include <PolygonRasterizer.h>
#include <RasterOp.h>
#include <SEDM.h>
#include <SeedFill.h>
#include <SlicedHistogram.h>
#include <StripDistance.h>
#include <Transform.h>

#include <QDebug>
#include <QPainter>
#include <QPen>
#include <QPainterPath>
#include <QVector>
#include <algorithm>
#include <cmath>
#include <queue>

#include "DebugImages.h"
#include "Despeckle.h"
#include "FilterData.h"
#include "GarbageMap.h"
#include "PerformanceDiagnostics.h"
#include "TaskStatus.h"

namespace select_content {
using namespace imageproc;


namespace {
BinaryImage binarizeWolfTimed(const QImage& gray150) {
  PerformanceDiagnostics::StageTimer timer("select_content.wolf");
  return binarizeWolf(gray150, QSize(51, 51), 50);
}

struct PreferHorizontal {
  bool operator()(const QRect& lhs, const QRect& rhs) const {
    return lhs.width() * lhs.width() * lhs.height() < rhs.width() * rhs.width() * rhs.height();
  }
};

struct PreferVertical {
  bool operator()(const QRect& lhs, const QRect& rhs) const {
    return lhs.width() * lhs.height() * lhs.height() < rhs.width() * rhs.height() * rhs.height();
  }
};

// Dimensions are in the detector's 150 DPI working image. A side speck can
// influence the box only if it is separated from all the ink farther in by
// a vertical strip of whitespace.
// Top and bottom trims (1.0.52): a narrow "text line" (one or two characters' worth)
// counts as text only if it holds a glyph-like mark: upright (taller than wide) and
// between 0.75 and 2.5 times the median letter height. Page numbers pass (digits are
// upright, capital height); round dots and squat stains do not.
BinaryImage printLikeNarrowLines(const BinaryImage& content, const BinaryImage& wide, const BinaryImage& narrow) {
  BinaryImage result(content.size(), WHITE);
  BinaryImage letters(content);
  rasterOp<RopAnd<RopSrc, RopDst>>(letters, wide);
  std::vector<int> heights;
  {
    ConnCompEraser eraser(letters, CONN8);
    for (ConnComp c; !(c = eraser.nextConnComp()).isNull();) {
      if (c.height() >= 5 && c.height() <= 24 && c.width() >= 2 && c.width() <= 2 * c.height() && c.pixCount() >= 10) {
        heights.push_back(c.height());
      }
    }
  }
  if (heights.size() < 30) {
    return narrow;  // Too little text to judge: keep the old behaviour.
  }
  auto median = heights.begin() + heights.size() / 2;
  std::nth_element(heights.begin(), median, heights.end());
  const double letter = *median;
  ConnCompEraser lines(narrow, CONN8);
  for (ConnComp line; !(line = lines.nextConnComp()).isNull();) {
    const QRect rect = line.rect();
    BinaryImage ink(rect.size(), WHITE);
    rasterOp<RopSrc>(ink, ink.rect(), content, rect.topLeft());
    rasterOp<RopAnd<RopSrc, RopDst>>(ink, ink.rect(), narrow, rect.topLeft());
    ConnCompEraser marks(ink, CONN8);
    bool glyph = false;
    for (ConnComp m; !glyph && !(m = marks.nextConnComp()).isNull();) {
      glyph = m.height() >= 0.75 * letter && m.height() <= 2.5 * letter && m.height() >= 1.15 * m.width();
    }
    if (glyph) {
      rasterOp<RopOr<RopSrc, RopDst>>(result, rect, narrow, rect.topLeft());
    }
  }
  return result;
}

int marginSpeckInset(const BinaryImage& ink, const BinaryImage& content, const QRect& area, bool fromLeft) {
  constexpr int maxSpeckExtent = 10;
  constexpr int minGap = 5;
  constexpr int largeSpeckGap = 18;
  constexpr int maxSpeckPixels = 48;
  const int searchWidth = qMin(area.width() / 8, 96);
  if (searchWidth <= maxSpeckExtent + minGap) {
    return 0;
  }

  const int edge = fromLeft ? area.left() : area.right();
  const int step = fromLeft ? 1 : -1;
  const QRect strip(fromLeft ? area.left() : area.right() - searchWidth + 1, area.top(), searchWidth, area.height());
  const SlicedHistogram columns(ink, strip, SlicedHistogram::COLS);
  int lastInk = -1;
  int pixels = 0;
  for (int offset = 0; offset < searchWidth; ++offset) {
    const int count = columns[fromLeft ? offset : searchWidth - 1 - offset];
    if (!count) {
      continue;
    }
    const int gap = offset - lastInk - 1;
    if (lastInk >= 0 && gap >= minGap) {
      const QRect markArea(fromLeft ? edge : edge - lastInk, area.top(), lastInk + 1, area.height());
      BinaryImage mark(markArea.size(), WHITE);
      rasterOp<RopSrc>(mark, mark.rect(), ink, markArea.topLeft());
      const QRect bounds = mark.contentBoundingBox().translated(markArea.topLeft());
      if (bounds.height() > maxSpeckExtent || bounds.top() - area.top() < maxSpeckExtent
          || area.bottom() - bounds.bottom() < maxSpeckExtent) {
        return 0;
      }
      const bool tiny = bounds.width() <= 3 && bounds.height() <= 3 && pixels <= 8;
      if (!tiny && gap < largeSpeckGap) {
        return 0;
      }

      // Protect nearby punctuation and the edges of illustrations. Use the
      // original content mask here so ink outside the detected blocks counts.
      const int markEdge = fromLeft ? bounds.right() : bounds.left();
      const auto hasInwardInk = [&](int reach, int verticalPad) {
        const QRect nearby(QPoint(markEdge + step, bounds.top() - verticalPad),
                           QPoint(markEdge + step * reach, bounds.bottom() + verticalPad));
        return content.countBlackPixels(nearby.normalized().intersected(area)) != 0;
      };
      return hasInwardInk(10, 10) || hasInwardInk(24, 2) ? 0 : offset;
    }
    lastInk = offset;
    pixels += count;
    if (offset >= maxSpeckExtent || pixels > maxSpeckPixels) {
      return 0;
    }
  }
  return 0;
}

bool followsSheetEdge(const QRect& box, const QRect& area, const QPolygonF& outline, int glyphHeight) {
  const bool vertical = box.height() >= area.height() / 5 && box.width() <= glyphHeight;
  const bool horizontal = box.width() >= area.width() / 5 && box.height() <= glyphHeight;
  if (!vertical && !horizontal) {
    return false;
  }
  const QPointF first = vertical ? QPointF(box.center().x(), box.top()) : QPointF(box.left(), box.center().y());
  const QPointF last = vertical ? QPointF(box.center().x(), box.bottom()) : QPointF(box.right(), box.center().y());
  for (int i = 0; i < outline.size(); ++i) {
    const QPointF a = outline[i];
    const QPointF delta = outline[(i + 1) % outline.size()] - a;
    const double length2 = QPointF::dotProduct(delta, delta);
    if (length2 <= 0) {
      continue;
    }
    const auto near = [&](const QPointF& point) {
      const double along = qBound(0.0, QPointF::dotProduct(point - a, delta) / length2, 1.0);
      const QPointF offset = point - (a + delta * along);
      return QPointF::dotProduct(offset, offset) <= 36.0;
    };
    if (near(first) && near(last)) {
      return true;
    }
  }
  return false;
}

bool isFaintEdgeMark(const QImage& gray, const BinaryImage& content, const QRect& box, int glyph, bool allowMedian) {
  const QRect sample = box.adjusted(-2 * glyph, -glyph, 2 * glyph, glyph).intersected(gray.rect());
  int darkestMark = 255;
  std::vector<uint8_t> mark;
  std::vector<uint8_t> paper;
  std::vector<uint8_t> print;
  for (int y = sample.top(); y <= sample.bottom(); ++y) {
    const auto* row = gray.constScanLine(y);
    for (int x = sample.left(); x <= sample.right(); ++x) {
      if (box.contains(x, y)) {
        darkestMark = qMin(darkestMark, int(row[x]));
        if (allowMedian && content.getPixel(x, y) == BLACK) {
          mark.push_back(row[x]);
        }
      } else if (content.getPixel(x, y) == BLACK) {
        print.push_back(row[x]);
      } else {
        paper.push_back(row[x]);
      }
    }
  }
  if (paper.size() < 32 || print.size() < 24) {
    return false;
  }

  const auto paperMedian = paper.begin() + paper.size() / 2;
  const auto darkPrint = print.begin() + print.size() / 4;
  std::nth_element(paper.begin(), paperMedian, paper.end());
  std::nth_element(print.begin(), darkPrint, print.end());
  const int printContrast = *paperMedian - *darkPrint;
  const int markContrast = *paperMedian - darkestMark;
  // A clear difference from local print can override the binary proximity
  // rule. Keep the mark when the local print reference itself is weak.
  if (printContrast < 48) {
    return false;
  }
  if (100 * markContrast <= 55 * printContrast) {
    return true;
  }
  if (mark.empty()) {
    return false;
  }
  const auto markMedian = mark.begin() + mark.size() / 2;
  std::nth_element(mark.begin(), markMedian, mark.end());
  return 100 * (*paperMedian - *markMedian) <= 75 * printContrast;
}

bool separatedSideMark(const QImage& gray, const BinaryImage& content, const QRect& box, const QRect& area, int glyph) {
  if (box.top() < area.top() + 2 * glyph || box.bottom() > area.bottom() - 2 * glyph || box.width() > 3 * glyph / 4
      || box.height() > 3 * glyph / 4) {
    return false;
  }
  const bool atLeft = box.left() - area.left() <= 2 * glyph;
  const bool atRight = area.right() - box.right() <= 2 * glyph;
  if (atLeft == atRight) {
    return false;
  }

  // Look for a strip of paper toward the printed area. Test across a
  // line-height window so a gap inside a damaged letter cannot qualify.
  const int gapWidth = glyph / 2;
  const int gapX = atLeft ? box.right() + 1 : box.left() - gapWidth;
  const QRect gap(gapX, box.top() - glyph / 2, gapWidth, box.height() + 2 * (glyph / 2));
  if (content.countBlackPixels(gap) == 0 && isFaintEdgeMark(gray, content, box, glyph, true)) {
    return true;
  }

  // Short, very faint lateral streaks can be closer to print. Still require
  // two clear columns and keep the stricter darkest-pixel contrast test.
  const QRect narrowGap(atLeft ? box.right() + 1 : box.left() - 2, gap.top(), 2, gap.height());
  return box.height() <= glyph / 3 && box.width() <= 3 * glyph / 5 && content.countBlackPixels(narrowGap) == 0
         && isFaintEdgeMark(gray, content, box, glyph, false);
}

bool hasPhysicalDamageEvidence(const QImage& gray,
                               const BinaryImage& ink,
                               const QRect& mark,
                               const QRect& area,
                               int glyph,
                               bool checkHoleRim = false) {
  const bool nearCorner = mark.top() < area.top() + 3 * glyph || mark.bottom() > area.bottom() - 3 * glyph;
  if (mark.height() > 2 * glyph || mark.width() > (nearCorner ? 5 : 2) * glyph) {
    return false;
  }
  const int radius = nearCorner ? 2 * glyph : glyph;
  const QRect sample = mark.adjusted(-radius, -radius, radius, radius).intersected(gray.rect());
  std::vector<uint8_t> paper;
  std::vector<uint8_t> dark;
  for (int y = sample.top(); y <= sample.bottom(); ++y) {
    const auto* row = gray.constScanLine(y);
    for (int x = sample.left(); x <= sample.right(); ++x) {
      if (mark.contains(x, y) && ink.getPixel(x, y) == BLACK) {
        dark.push_back(row[x]);
      } else if (row[x] >= 130 && row[x] < 210) {
        paper.push_back(row[x]);
      }
    }
  }
  if (paper.size() < 32 || dark.empty()) {
    return false;
  }
  const auto paperMedian = paper.begin() + paper.size() / 2;
  const auto darkQuartile = dark.begin() + dark.size() / 4;
  std::nth_element(paper.begin(), paperMedian, paper.end());
  std::nth_element(dark.begin(), darkQuartile, dark.end());
  if (checkHoleRim && !nearCorner && *paperMedian < 200 && mark.width() <= 3 * glyph / 2 && mark.height() <= glyph) {
    // A small hole can have a dark rim and only a few exposed bright
    // pixels. Require the highlight right beside the shadow.
    const int radius = mark.width() <= 2 && mark.height() <= 2 ? qMax(3, glyph / 2) : 3;
    const QRect rim = mark.adjusted(-radius, -radius, radius, radius).intersected(gray.rect());
    const int rimThreshold = qMax(205, *paperMedian + 28);
    int bright = 0;
    for (int y = rim.top(); y <= rim.bottom(); ++y) {
      const auto* row = gray.constScanLine(y);
      for (int x = rim.left(); x <= rim.right(); ++x) {
        if (row[x] >= rimThreshold && ++bright >= qMax(4, glyph / 3)) {
          return true;
        }
      }
    }
  }
  if (*paperMedian - *darkQuartile > (nearCorner ? 38 : 80)) {
    return false;
  }

  // A bright opening near the shadow corroborates a hole. At a corner,
  // require a larger bright patch and a much weaker shadow for a tear.
  const int threshold = qMax(210, *paperMedian + 25);
  const int minBright = nearCorner ? glyph * glyph / 2 : qMax(4, glyph / 2);
  int bright = 0;
  for (int y = sample.top(); y <= sample.bottom(); ++y) {
    const auto* row = gray.constScanLine(y);
    for (int x = sample.left(); x <= sample.right(); ++x) {
      if (row[x] >= threshold && ++bright >= minBright) {
        return true;
      }
    }
  }
  return false;
}

int lastOccupiedColumn(const BinaryImage& ink, const QRect& result, int edge, int glyph) {
  // Scan the full retained height, including the header and footer that
  // can be outside the body used to find the lateral anchor.
  const int limit = qMax(result.left(), edge - glyph + 1);
  while (edge > limit && !ink.countBlackPixels(QRect(edge, result.top(), 1, result.height()))) {
    --edge;
  }
  return edge;
}

void trimDamagedSides(const TaskStatus& status,
                      const QImage& gray,
                      const BinaryImage& ink,
                      const QRect& area,
                      const std::vector<ConnComp>& marks,
                      int glyph,
                      QRect& result,
                      QVector<QRect>& rejected) {
  // Tears may cross the paper gap at the corners. Keep those rows out of
  // gap discovery, then require evidence for every mark there as well.
  const QRect body = result.adjusted(0, 3 * glyph, 0, -3 * glyph);
  if (body.height() < 24 * glyph) {
    return;
  }
  for (bool left : {true, false}) {
    const int outer = left ? result.left() : result.right();
    const int direction = left ? 1 : -1;
    for (int inset = 2 * glyph; inset <= area.width() / 8; ++inset) {
      status.throwIfCancelled();
      const int edge = outer + direction * inset;
      const int gapX = left ? edge - glyph : edge + 1;
      const QRect gap(gapX, body.top(), glyph, body.height());
      if (ink.countBlackPixels(gap)) {
        continue;
      }
      // A recurring edge in several bands provides an independent print
      // anchor. A gap beside a solitary mark cannot establish a column.
      const int anchorX = left ? edge : edge - glyph + 1;
      int bands = 0;
      for (int band = 0; band < 8; ++band) {
        const int y = body.top() + band * body.height() / 8;
        const int h = body.top() + (band + 1) * body.height() / 8 - y;
        bands += ink.countBlackPixels(QRect(anchorX, y, glyph, h)) >= glyph;
      }
      if (bands < 4) {
        continue;
      }
      QVector<QRect> damage;
      bool protectedPrint = false;
      for (size_t i = 0; i < marks.size(); ++i) {
        if ((i & 255) == 0) {
          status.throwIfCancelled();
        }
        const QRect mark = marks[i].rect().translated(area.topLeft());
        if (!result.intersects(mark) || (left ? mark.left() >= edge : mark.right() <= edge)) {
          continue;
        }
        if (!hasPhysicalDamageEvidence(gray, ink, mark, area, glyph, true)) {
          protectedPrint = true;
          break;
        }
        damage.push_back(mark);
      }
      if (!protectedPrint && !damage.isEmpty()) {
        if (left) {
          result.setLeft(edge - 1);
        } else {
          result.setRight(lastOccupiedColumn(ink, result, edge, glyph) + 1);
        }
        rejected.append(damage);
      }
      // This is the outermost supported column edge. An uncertain mark
      // beyond it must veto this pass.
      break;
    }
  }
}

bool looksLikeStain(const QImage& gray,
                    const BinaryImage& ink,
                    const QRect& mark,
                    int printDark,
                    int glyph,
                    int contrastMargin = 14,
                    int contrastPercent = 83,
                    bool lateralStreak = false) {
  const int maxWidth = lateralStreak ? 2 * glyph : 3 * glyph / 2;
  if (mark.width() > maxWidth || mark.height() > 3 * glyph / 2) {
    return false;
  }
  const QRect patch = mark.adjusted(-glyph, -glyph, glyph, glyph).intersected(gray.rect());
  std::vector<uint8_t> paper;
  std::vector<uint8_t> markPixels;
  for (int y = patch.top(); y <= patch.bottom(); ++y) {
    const auto* row = gray.constScanLine(y);
    for (int x = patch.left(); x <= patch.right(); ++x) {
      if (ink.getPixel(x, y) == WHITE) {
        paper.push_back(row[x]);
      } else if (mark.contains(x, y)) {
        markPixels.push_back(row[x]);
      }
    }
  }
  if (paper.size() < 32 || markPixels.empty()) {
    return false;
  }
  const auto paperMedian = paper.begin() + paper.size() / 2;
  const auto markDark = markPixels.begin() + markPixels.size() / 4;
  std::nth_element(paper.begin(), paperMedian, paper.end());
  std::nth_element(markPixels.begin(), markDark, markPixels.end());
  const int printContrast = *paperMedian - printDark;
  return printContrast >= 48 && *markDark >= printDark + contrastMargin
         && 100 * (*paperMedian - *markDark) <= contrastPercent * printContrast;
}

bool looksLikeScratch(const QImage& gray, const BinaryImage& ink, const QRect& mark, int printDark, int glyph) {
  const bool vertical = mark.height() >= mark.width();
  const int length = vertical ? mark.height() : mark.width();
  const int width = vertical ? mark.width() : mark.height();
  if (width < 3 || width > (glyph + 2) / 2 || length > 2 * glyph || length < width * 3 / 2) {
    return false;
  }
  // A scratch shifts across its short axis from one end to the other.
  // A straight stroke such as a lone printed "1" should remain protected.
  const auto meanOffset = [&](int first, int last) {
    int count = 0;
    int sum = 0;
    for (int i = first; i < last; ++i) {
      for (int j = 0; j < width; ++j) {
        if (ink.getPixel(mark.left() + (vertical ? j : i), mark.top() + (vertical ? i : j)) == BLACK) {
          sum += j;
          ++count;
        }
      }
    }
    return count > 0 ? double(sum) / count : -1.0;
  };
  const double a = meanOffset(0, length / 3);
  const double b = meanOffset(length - length / 3, length);
  return a >= 0 && b >= 0 && std::abs(a - b) >= 0.45 * (width - 1)
         && (2 * length >= 5 * width || looksLikeStain(gray, ink, mark, printDark, glyph, 9, 90));
}

QVector<QRect> findTearShadows(const TaskStatus& status,
                               const QImage& gray,
                               const BinaryImage& ink,
                               const QRect& area,
                               const QPolygonF& sheet,
                               const std::vector<ConnComp>& marks,
                               int glyph) {
  // Flood only bright regions connected to the scan perimeter. Isolated
  // white areas inside illustrations cannot corroborate a tear.
  BinaryImage bright(gray, BinaryThreshold(220));
  bright.invert();
  BinaryImage perimeter(gray.size(), WHITE);
  PolygonRasterizer::fillExcept(perimeter, BLACK, sheet, Qt::WindingFill);
  perimeter.fillFrame(perimeter.rect(), perimeter.rect().adjusted(2, 2, -2, -2), BLACK);
  status.throwIfCancelled();
  const BinaryImage exposed = seedFill(dilateBrick(perimeter, QSize(5, 5), WHITE), bright, CONN8);
  const int exposedPixels = exposed.countBlackPixels();
  if (exposedPixels < glyph * glyph || exposedPixels > gray.width() * qint64(gray.height()) / 10) {
    return {};
  }
  const BinaryImage nearExposed = dilateBrick(exposed, QSize(2 * glyph + 1, 2 * glyph + 1), WHITE);
  QVector<QRect> shadows;
  const QRect interior = area.adjusted(6 * glyph, 6 * glyph, -6 * glyph, -6 * glyph);
  for (size_t i = 0; i < marks.size(); ++i) {
    if ((i & 127) == 0) {
      status.throwIfCancelled();
    }
    const QRect mark = marks[i].rect().translated(area.topLeft());
    if (interior.contains(mark) || mark.width() > 16 * glyph || mark.height() > 16 * glyph) {
      continue;
    }
    const QRect patch = mark.adjusted(-glyph, -glyph, glyph, glyph).intersected(gray.rect());
    if (exposed.countBlackPixels(patch) < glyph * glyph) {
      continue;
    }
    std::vector<uint8_t> paper;
    std::vector<uint8_t> dark;
    int adjacent = 0;
    for (int y = patch.top(); y <= patch.bottom(); ++y) {
      const auto* row = gray.constScanLine(y);
      for (int x = patch.left(); x <= patch.right(); ++x) {
        if (mark.contains(x, y) && ink.getPixel(x, y) == BLACK) {
          dark.push_back(row[x]);
          adjacent += nearExposed.getPixel(x, y) == BLACK;
        } else if (row[x] >= 130 && row[x] < 210) {
          paper.push_back(row[x]);
        }
      }
    }
    if (paper.size() < 32 || dark.empty() || 3 * size_t(adjacent) < 2 * dark.size()) {
      continue;
    }
    const auto paperMedian = paper.begin() + paper.size() / 2;
    const auto darkQuartile = dark.begin() + dark.size() / 4;
    std::nth_element(paper.begin(), paperMedian, paper.end());
    std::nth_element(dark.begin(), darkQuartile, dark.end());
    const QRect rim = mark.adjusted(-2, -2, 2, 2).intersected(gray.rect());
    const bool embedded = mark.width() <= glyph && mark.height() <= glyph
                          && 2 * exposed.countBlackPixels(rim) >= rim.width() * rim.height();
    if (*paperMedian - *darkQuartile <= (embedded ? 80 : 38)) {
      shadows.push_back(mark);
    }
  }
  return shadows;
}

void trimSeparatedOutliers(const TaskStatus& status,
                           const QImage& gray,
                           const BinaryImage& ink,
                           const QRect& area,
                           const std::vector<ConnComp>& marks,
                           int glyph,
                           QRect& result,
                           QVector<QRect>& rejected,
                           const QVector<QRect>& tears = {}) {
  BinaryImage gapMask = ink;
  for (const QRect& tear : tears) {
    gapMask.fill(tear, WHITE);
  }
  enum Edge { Top, Left, Right, Bottom };
  for (const Edge side : {Top, Left, Right, Bottom}) {
    const bool horizontal = side == Top || side == Bottom;
    const bool forward = side == Top || side == Left;
    const auto strip = [&](int pos, int width) {
      return horizontal ? QRect(result.left(), pos, result.width(), width)
                        : QRect(pos, result.top(), width, result.height());
    };
    const int outer
        = horizontal ? (forward ? result.top() : result.bottom()) : (forward ? result.left() : result.right());
    const int extent = horizontal ? area.height() : area.width();
    const int minInset = side == Top ? glyph / 2 : glyph;
    for (int inset = minInset; inset <= extent / 8; ++inset) {
      status.throwIfCancelled();
      int edge = outer + (forward ? inset : -inset);
      const QRect gap = strip(forward ? edge - glyph : edge + 1, glyph).intersected(result);
      // Sparse marks may share a margin strip. Each still needs independent
      // damage or stain evidence before it can be excluded.
      const int gapBudget = side == Top ? qMax(1, glyph * glyph / 12) : 0;
      const int gapInk = gapMask.countBlackPixels(gap);
      const int shortWidth = glyph / 2;
      const bool narrowGap
          = !horizontal && tears.isEmpty() && gapInk > 0
            && !gapMask.countBlackPixels(strip(forward ? edge - shortWidth : edge + 1, shortWidth).intersected(result));
      if (gapInk > gapBudget && !narrowGap) {
        continue;
      }

      // Anchor the candidate to recurring lateral print or a header with
      // support in multiple parts of the page width.
      const QRect anchor = strip(forward ? edge : edge - glyph + 1, glyph);
      int bands = 0;
      for (int i = 0; i < 8; ++i) {
        const int a = i * (horizontal ? anchor.width() : anchor.height()) / 8;
        const int b = (i + 1) * (horizontal ? anchor.width() : anchor.height()) / 8;
        const QRect band = horizontal ? QRect(anchor.left() + a, anchor.top(), b - a, anchor.height())
                                      : QRect(anchor.left(), anchor.top() + a, anchor.width(), b - a);
        bands += gapMask.countBlackPixels(band) >= glyph;
      }
      // A footer can consist of just a page number. On the tear pass,
      // let it anchor the bottom if it also passes the print and outlier checks.
      const int requiredBands = !horizontal ? 4 : (side == Bottom && !tears.isEmpty() ? 1 : 2);
      if (bands < requiredBands) {
        continue;
      }

      const QRect reference = strip(forward ? edge : edge - 3 * glyph + 1, 3 * glyph);
      std::vector<uint8_t> print;
      for (int y = reference.top(); y <= reference.bottom(); ++y) {
        const auto* row = gray.constScanLine(y);
        for (int x = reference.left(); x <= reference.right(); ++x) {
          if (ink.getPixel(x, y) == BLACK) {
            print.push_back(row[x]);
          }
        }
      }
      if (print.size() < size_t(8 * glyph)) {
        break;
      }
      const auto printDark = print.begin() + print.size() / 4;
      std::nth_element(print.begin(), printDark, print.end());

      if (side == Top && gapInk > 0) {
        int firstPrint = edge;
        while (firstPrint < anchor.bottom() && ink.countBlackPixels(strip(firstPrint, 1)) < glyph) {
          ++firstPrint;
        }
        // Skip weak satellite specks inside the window, but stop at the
        // first component that could be part of the print.
        for (const auto& component : marks) {
          const QRect mark = component.rect().translated(area.topLeft());
          if (mark.top() >= edge && mark.top() < firstPrint && result.intersects(mark)
              && (mark.bottom() + 2 >= firstPrint || mark.width() > glyph / 3 || mark.height() > glyph / 3
                  || !looksLikeStain(gray, ink, mark, *printDark, glyph))) {
            firstPrint = mark.top();
          }
        }
        edge = firstPrint;
      }

      QRect cluster;
      QVector<QRect> outliers;
      QRect lastScratch;
      bool uncertain = false;
      QRect tearBounds;
      for (size_t i = 0; i < marks.size(); ++i) {
        if ((i & 255) == 0) {
          status.throwIfCancelled();
        }
        const QRect mark = marks[i].rect().translated(area.topLeft());
        const bool beyond = horizontal ? (forward ? mark.top() < edge : mark.bottom() > edge)
                            : forward  ? mark.left() < edge
                                       : mark.right() > edge;
        if (!beyond) {
          continue;
        }
        const bool alreadyRejected = rejected.contains(mark);
        if (!alreadyRejected && !result.intersects(mark)) {
          continue;
        }
        if (tears.contains(mark)) {
          tearBounds |= mark;
          continue;
        }
        if (!alreadyRejected && horizontal && (forward ? mark.bottom() >= edge : mark.top() <= edge)) {
          uncertain = true;
          break;
        }
        const bool bottomScratch = side == Bottom && looksLikeScratch(gray, ink, mark, *printDark, glyph);
        // A crease can break into a diagonal mark followed by a narrow stroke.
        // Require both to be well below print and away from usual folio positions.
        const int fromCenter = std::abs(mark.center().x() - result.center().x());
        const bool scratchFragment
            = lastScratch.isValid() && mark.top() - edge > 2 * glyph && fromCenter > result.width() / 10
              && fromCenter < result.width() / 3 && mark.width() <= glyph / 3 && mark.height() <= glyph + 2
              && lastScratch.adjusted(-glyph / 2, -glyph / 2, glyph / 2, glyph / 2).intersects(mark);
        if (bottomScratch) {
          lastScratch = mark;
        }
        const bool weakFragment = side == Bottom && mark.width() <= 2 && mark.height() <= 3 * glyph / 4
                                  && looksLikeStain(gray, ink, mark, *printDark, glyph, 9, 92);
        const bool lateralStreak = !horizontal && mark.height() <= glyph / 2 && mark.width() >= 3 * mark.height()
                                   && looksLikeStain(gray, ink, mark, *printDark, glyph, 25, 72, true);
        const bool possibleFolio = side == Bottom && mark.width() >= 3 && mark.height() >= glyph / 2;
        if (narrowGap && !alreadyRejected && !lateralStreak) {
          uncertain = true;
          break;
        }
        if (!alreadyRejected && !lateralStreak && !bottomScratch && !scratchFragment && !weakFragment
            && (possibleFolio || !looksLikeStain(gray, ink, mark, *printDark, glyph))
            && (side == Bottom || !hasPhysicalDamageEvidence(gray, ink, mark, area, glyph))) {
          uncertain = true;
          break;
        }
        cluster |= mark;
        if (!alreadyRejected) {
          outliers.push_back(mark);
        }
      }
      // A single compact blemish may consist of several disconnected marks.
      // Preserve widely separated marks, which may be genuine layout.
      const bool compactCluster = cluster.width() <= 5 * glyph && cluster.height() <= 5 * glyph;
      const bool nearTear = tearBounds.isValid()
                            && (!cluster.isValid()
                                || tearBounds.adjusted(-2 * glyph, -2 * glyph, 2 * glyph, 2 * glyph).contains(cluster));
      if (!uncertain && (tears.isEmpty() ? cluster.isValid() && (side == Bottom || compactCluster) : nearTear)) {
        switch (side) {
          case Top: {
            // The anchor window can reach the header before its leading
            // row does. Use the first occupied row and keep the padding.
            int firstRow = edge;
            while (firstRow < anchor.bottom() && !ink.countBlackPixels(strip(firstRow, 1))) {
              ++firstRow;
            }
            result.setTop(firstRow - 1);
            break;
          }
          case Left:
            result.setLeft(edge - 1);
            break;
          case Right:
            result.setRight(lastOccupiedColumn(ink, result, edge, glyph) + 1);
            break;
          case Bottom: {
            int lastRow = edge;
            while (lastRow > anchor.top() && !ink.countBlackPixels(strip(lastRow, 1))) {
              --lastRow;
            }
            result.setBottom(lastRow + 1);
            break;
          }
        }
        rejected.append(outliers);
        break;
      }
      if (!narrowGap) {
        break;
      }
    }
  }
}

QRect structuredContentBox(const TaskStatus& status,
                           const QImage& gray,
                           const BinaryImage& ink,
                           const BinaryImage& content,
                           const QRect& area,
                           const QPolygonF& sheet) {
  BinaryImage clipped(area.size(), WHITE);
  rasterOp<RopSrc>(clipped, clipped.rect(), ink, area.topLeft());
  ConnCompEraser components(clipped.release(), CONN8);
  std::vector<ConnComp> marks;
  std::vector<int> heights;
  for (ConnComp mark; !(mark = components.nextConnComp()).isNull();) {
    marks.push_back(mark);
    if ((marks.size() & 255) == 0) {
      status.throwIfCancelled();
    }
    if (mark.height() >= 5 && mark.height() <= 24 && mark.width() >= 2 && mark.width() <= 2 * mark.height()
        && mark.pixCount() >= 10) {
      heights.push_back(mark.height());
    }
  }
  status.throwIfCancelled();
  // Without enough letter-sized components, preserve the existing box.
  if (heights.size() < 30) {
    return area;
  }
  auto median = heights.begin() + heights.size() / 2;
  std::nth_element(heights.begin(), median, heights.end());
  const int glyph = *median;
  const int near = qMax(3, (glyph + 1) / 2);
  QRect supported;
  QVector<QRect> uncertain;
  for (size_t i = 0; i < marks.size(); ++i) {
    if ((i & 255) == 0) {
      status.throwIfCancelled();
    }
    const auto& mark = marks[i];
    const QRect box = mark.rect().translated(area.topLeft());
    const bool compact
        = mark.width() <= 1.25 * glyph && mark.height() <= 1.25 * glyph && mark.pixCount() <= 0.42 * glyph * glyph;
    const bool plausibleGlyph
        = mark.height() >= 0.72 * glyph && mark.width() >= 0.32 * glyph && mark.pixCount() >= 0.18 * glyph * glyph;
    if (compact && !plausibleGlyph && separatedSideMark(gray, content, box, area, glyph)) {
      uncertain.push_back(box);
      continue;
    }
    if (area.adjusted(glyph, glyph, -glyph, -glyph).contains(box)) {
      supported |= box;
      continue;
    }
    const bool edgeTrace = followsSheetEdge(box, area, sheet, glyph);
    if ((!compact || plausibleGlyph) && !edgeTrace) {
      supported |= box;
      continue;
    }
    // Nearby strokes protect punctuation, detached glyph fragments and
    // illustration details. A second, wider window checks line alignment.
    const QRect neighbours = box.adjusted(-near, -near, near, near).intersected(content.rect());
    const QRect line = box.adjusted(-glyph * 3 / 2, -near / 2, glyph * 3 / 2, near / 2).intersected(content.rect());
    const bool nearPrint = content.countBlackPixels(neighbours) > mark.pixCount()
                           || content.countBlackPixels(line) - mark.pixCount() >= qMax(5, glyph * glyph / 5);
    const bool tiny = box.width() <= glyph / 2 && box.height() <= glyph / 2;
    if (nearPrint && !(tiny && isFaintEdgeMark(gray, content, box, glyph, false))) {
      supported |= box;
    } else {
      uncertain.push_back(box);
    }
  }
  if (!supported.isValid()) {
    return area;
  }
  // Leave one analysis pixel for faint ink and antialiased stroke edges.
  const QRect padded = supported.adjusted(-1, -1, 1, 1).intersected(area);
  QRect result = area;
  const auto canInset
      = [glyph](int inset, int extent) { return inset > 0 && inset <= extent / 8 && inset >= qMax(2, glyph / 4); };
  // Move a side only when an excluded region actually extends past the
  // supported print on that side. Retain the original side on large changes.
  for (const QRect& mark : uncertain) {
    if (mark.right() < padded.left() && canInset(padded.left() - area.left(), area.width())) {
      result.setLeft(padded.left());
    }
    if (mark.left() > padded.right() && canInset(area.right() - padded.right(), area.width())) {
      result.setRight(padded.right());
    }
    if (mark.bottom() < padded.top() && canInset(padded.top() - area.top(), area.height())) {
      result.setTop(padded.top());
    }
    if (mark.top() > padded.bottom() && canInset(area.bottom() - padded.bottom(), area.height())) {
      result.setBottom(padded.bottom());
    }
  }
  QVector<QRect> rejected;
  for (const QRect& mark : uncertain) {
    if (!result.contains(mark)) {
      rejected.push_back(mark);
    }
  }
  trimDamagedSides(status, gray, ink, area, marks, glyph, result, rejected);
  trimSeparatedOutliers(status, gray, ink, area, marks, glyph, result, rejected);
  const auto tears = findTearShadows(status, gray, ink, area, sheet, marks, glyph);
  if (!tears.isEmpty()) {
    trimSeparatedOutliers(status, gray, ink, area, marks, glyph, result, rejected, tears);
  }
  return result;
}

// Faint marks beyond the text column (1.0.53): on the left and right, the text edge is the
// outermost column where ink on text rows appears in at least 4 of 8 height bands. Beyond it,
// letter-shaped pieces (page numbers, drop caps) are print and keep the box. If every other
// piece out there is faint (its darkest pixel under 65% of the print's darkness against the
// paper) and the strip is sparse (at most 4 ink pixels per 1000), the side moves in to the
// text or the outermost letter-shaped piece. Any darker piece (a hyphen, a quote, a picture)
// leaves the side as it is.
QRect trimFaintSideMarks(const TaskStatus& status,
                         const QImage& gray,
                         const BinaryImage& content,
                         const BinaryImage& textLines,
                         const QRect& area) {
  if (area.width() < 64 || area.height() < 64
      || gray.format() != QImage::Format_Grayscale8 && gray.format() != QImage::Format_Indexed8) {
    return area;
  }
  // Text rows: rows where the wide-line text mask has ink.
  std::vector<char> textRow(area.height(), 0);
  for (int y = 0; y < area.height(); ++y) {
    textRow[y] = textLines.countBlackPixels(QRect(area.left(), area.top() + y, area.width(), 1)) > 0;
  }
  // Letter height, print darkness and paper.
  std::vector<int> heights;
  {
    BinaryImage clipped(area.size(), WHITE);
    rasterOp<RopSrc>(clipped, clipped.rect(), content, area.topLeft());
    ConnCompEraser eraser(clipped, CONN8);
    for (ConnComp c; !(c = eraser.nextConnComp()).isNull();) {
      if (c.height() >= 5 && c.height() <= 24 && c.width() >= 2 && c.width() <= 2 * c.height() && c.pixCount() >= 10) {
        heights.push_back(c.height());
      }
    }
  }
  if (heights.size() < 30) {
    return area;
  }
  std::nth_element(heights.begin(), heights.begin() + heights.size() / 2, heights.end());
  const double glyph = heights[heights.size() / 2];
  std::vector<uint8_t> printPx, paperPx;
  for (int y = area.top(); y <= area.bottom(); ++y) {
    const uint8_t* row = gray.constScanLine(y);
    const bool onText = textRow[y - area.top()];
    for (int x = area.left(); x <= area.right(); ++x) {
      if (content.getPixel(x, y) == BLACK) {
        if (onText)
          printPx.push_back(row[x]);
      } else if (((x + y) & 3) == 0) {
        paperPx.push_back(row[x]);
      }
    }
  }
  status.throwIfCancelled();
  if (printPx.size() < 500 || paperPx.size() < 500) {
    return area;
  }
  std::nth_element(printPx.begin(), printPx.begin() + printPx.size() / 10, printPx.end());
  std::nth_element(paperPx.begin(), paperPx.begin() + paperPx.size() / 2, paperPx.end());
  const int printDark = printPx[printPx.size() / 10];
  const int paper = paperPx[paperPx.size() / 2];
  if (paper - printDark < 40) {
    return area;
  }
  QRect result = area;
  for (const bool left : {true, false}) {
    // Text edge E.
    int edgeCol = -1;
    for (int i = 0; i < area.width() / 4 && edgeCol < 0; ++i) {
      const int x = left ? area.left() + i : area.right() - i;
      int bands = 0;
      for (int b = 0; b < 8; ++b) {
        const int y0 = area.top() + b * area.height() / 8;
        const int y1 = area.top() + (b + 1) * area.height() / 8;
        for (int y = y0; y < y1; ++y) {
          if (textRow[y - area.top()] && content.getPixel(x, y) == BLACK) {
            ++bands;
            break;
          }
        }
      }
      if (bands >= 4) {
        edgeCol = x;
      }
    }
    if (edgeCol < 0) {
      continue;
    }
    const int depth = left ? edgeCol - area.left() : area.right() - edgeCol;
    if (depth < 3) {
      continue;
    }
    const QRect strip = left ? QRect(area.left(), area.top(), depth, area.height())
                             : QRect(edgeCol + 1, area.top(), depth, area.height());
    BinaryImage outside(strip.size(), WHITE);
    rasterOp<RopSrc>(outside, outside.rect(), content, strip.topLeft());
    const int outsidePx = outside.countBlackPixels();
    if (outsidePx == 0 || outsidePx * 1000 > 4 * depth * area.height()) {
      continue;
    }
    int keep = edgeCol;  // Outermost print column.
    int marks = 0;
    bool darkPiece = false;
    ConnCompEraserExt pieces(outside, CONN8);
    for (ConnComp piece; !darkPiece && !(piece = pieces.nextConnComp()).isNull();) {
      const QRect r = piece.rect().translated(strip.topLeft());
      if (piece.height() >= 0.75 * glyph && piece.height() <= 2.5 * glyph && piece.height() >= 1.15 * piece.width()) {
        keep = left ? std::min(keep, r.left()) : std::max(keep, r.right());
        continue;
      }
      const BinaryImage pixels = pieces.computeConnCompImage();
      int darkest = 255;
      for (int y = 0; y < pixels.height(); ++y) {
        const uint8_t* row = gray.constScanLine(r.top() + y);
        for (int x = 0; x < pixels.width(); ++x) {
          if (pixels.getPixel(x, y) == BLACK)
            darkest = std::min(darkest, int(row[r.left() + x]));
        }
      }
      if (100 * (paper - darkest) >= 65 * (paper - printDark)) {
        darkPiece = true;
      } else {
        ++marks;
      }
    }
    status.throwIfCancelled();
    if (darkPiece || marks == 0) {
      continue;
    }
    // One analysis pixel of padding, as for the supported print.
    if (left) {
      result.setLeft(std::max(area.left(), keep - 1));
    } else {
      result.setRight(std::min(area.right(), keep + 1));
    }
  }
  return result;
}

/**
 * The page box, which is in the coordinates of \p xform, in those of the 150 dpi working
 * image. The mapping is the inverse of the one findContentBox() uses for its result, so
 * it covers the place of the page box in the image, the resolution of each axis and the
 * rotation.
 */
QRectF pageBoxAt150Dpi(const QRectF& pageRect,
                       const ImageTransformation& xform,
                       const ImageTransformation& xform150dpi) {
  const QTransform to150Dpi(xform.transform().inverted() * xform150dpi.transform());
  // About 1 mm more on every side: everything outside is painted black, and the shadow
  // filter takes print that touches black for part of a shadow.
  const double marginAt150Dpi = 6.0;
  return to150Dpi.mapRect(pageRect).adjusted(-marginAt150Dpi, -marginAt150Dpi, marginAt150Dpi, marginAt150Dpi);
}
}  // namespace

QRectF ContentBoxFinder::findContentBox(const TaskStatus& status,
                                        const FilterData& data,
                                        const QRectF& pageRect,
                                        DebugImages* dbg) {
  ImageTransformation xform150dpi(data.xform());
  xform150dpi.preScaleToDpi(Dpi(150, 150));

  if (xform150dpi.resultingRect().toRect().isEmpty()) {
    return QRectF();
  }

  const GrayImage dataGrayImage = data.grayImageBlackOnWhite();
  const uint8_t darkestGrayLevel = imageproc::darkestGrayLevel(dataGrayImage);
  const QColor outsideColor(darkestGrayLevel, darkestGrayLevel, darkestGrayLevel);

  QImage gray150(transformToGray(dataGrayImage, xform150dpi.transform(), xform150dpi.resultingRect().toRect(),
                                 OutsidePixels::assumeColor(outsideColor)));
  // Note that we fill new areas that appear as a result of
  // rotation with black, not white.  Filling them with white
  // may be bad for detecting the shadow around the page.
  if (dbg) {
    dbg->add(gray150, "gray150");
  }

  BinaryImage bw150(binarizeWolfTimed(gray150));
  if (dbg) {
    dbg->add(bw150, "bw150");
  }

  PolygonRasterizer::fillExcept(bw150, BLACK, pageBoxAt150Dpi(pageRect, data.xform(), xform150dpi), Qt::WindingFill);

  PolygonRasterizer::fillExcept(bw150, BLACK, xform150dpi.resultingPreCropArea(), Qt::WindingFill);
  if (dbg) {
    dbg->add(bw150, "page_mask_applied");
  }

  BinaryImage horShadowsSeed(openBrick(bw150, QSize(200, 14), BLACK));
  if (dbg) {
    dbg->add(horShadowsSeed, "horShadowsSeed");
  }

  status.throwIfCancelled();

  BinaryImage verShadowsSeed(openBrick(bw150, QSize(14, 300), BLACK));
  if (dbg) {
    dbg->add(verShadowsSeed, "verShadowsSeed");
  }

  status.throwIfCancelled();

  BinaryImage shadowsSeed(horShadowsSeed.release());
  rasterOp<RopOr<RopSrc, RopDst>>(shadowsSeed, verShadowsSeed);
  verShadowsSeed.release();
  if (dbg) {
    dbg->add(shadowsSeed, "shadowsSeed");
  }

  status.throwIfCancelled();

  BinaryImage dilated(dilateBrick(bw150, QSize(3, 3)));
  if (dbg) {
    dbg->add(dilated, "dilated");
  }

  status.throwIfCancelled();

  BinaryImage shadowsDilated(seedFill(shadowsSeed, dilated, CONN8));
  dilated.release();
  if (dbg) {
    dbg->add(shadowsDilated, "shadowsDilated");
  }

  status.throwIfCancelled();

  rasterOp<RopAnd<RopSrc, RopDst>>(shadowsDilated, bw150);
  BinaryImage garbage(shadowsDilated.release());
  if (dbg) {
    dbg->add(garbage, "shadows");
  }

  status.throwIfCancelled();

  filterShadows(status, garbage, dbg);
  if (dbg) {
    dbg->add(garbage, "filtered_shadows");
  }

  status.throwIfCancelled();

  BinaryImage content(bw150.release());
  rasterOp<RopSubtract<RopDst, RopSrc>>(content, garbage);
  if (dbg) {
    dbg->add(content, "content");
  }

  status.throwIfCancelled();

  Despeckle::Level despeckleLevel = Despeckle::NORMAL;

  BinaryImage despeckled(Despeckle::despeckle(content, Dpi(150, 150), despeckleLevel, status, dbg));
  if (dbg) {
    dbg->add(despeckled, "despeckled");
  }

  status.throwIfCancelled();

  BinaryImage contentBlocks(content.size(), BLACK);
  const int areaThreshold = std::min(content.width(), content.height());

  {
    MaxWhitespaceFinder horWsFinder(PreferHorizontal(), despeckled);

    for (int i = 0; i < 80; ++i) {
      QRect ws(horWsFinder.next(horWsFinder.MANUAL_OBSTACLES));
      if (ws.isNull()) {
        break;
      }
      if (ws.width() * ws.height() < areaThreshold) {
        break;
      }
      contentBlocks.fill(ws, WHITE);
      const int heightFraction = ws.height() / 5;
      ws.setTop(ws.top() + heightFraction);
      ws.setBottom(ws.bottom() - heightFraction);
      horWsFinder.addObstacle(ws);
    }
  }

  {
    MaxWhitespaceFinder vertWsFinder(PreferVertical(), despeckled);

    for (int i = 0; i < 40; ++i) {
      QRect ws(vertWsFinder.next(vertWsFinder.MANUAL_OBSTACLES));
      if (ws.isNull()) {
        break;
      }
      if (ws.width() * ws.height() < areaThreshold) {
        break;
      }
      contentBlocks.fill(ws, WHITE);
      const int widthFraction = ws.width() / 5;
      ws.setLeft(ws.left() + widthFraction);
      ws.setRight(ws.right() - widthFraction);
      vertWsFinder.addObstacle(ws);
    }
  }

  if (dbg) {
    dbg->add(contentBlocks, "contentBlocks");
  }

  trimContentBlocksInPlace(despeckled, contentBlocks);
  if (dbg) {
    dbg->add(contentBlocks, "initial_trimming");
  }

  // Do some more whitespace finding.  This should help us separate
  // blocks that don't belong together.
  {
    BinaryImage tmp(content);
    rasterOp<RopOr<RopNot<RopSrc>, RopDst>>(tmp, contentBlocks);
    MaxWhitespaceFinder wsFinder(tmp.release(), QSize(4, 4));

    for (int i = 0; i < 10; ++i) {
      QRect ws(wsFinder.next());
      if (ws.isNull()) {
        break;
      }
      if (ws.width() * ws.height() < areaThreshold) {
        break;
      }
      contentBlocks.fill(ws, WHITE);
    }
  }
  if (dbg) {
    dbg->add(contentBlocks, "more_whitespace");
  }

  trimContentBlocksInPlace(despeckled, contentBlocks);
  if (dbg) {
    dbg->add(contentBlocks, "more_trimming");
  }

  despeckled.release();

  inPlaceRemoveAreasTouchingBorders(contentBlocks, dbg);
  if (dbg) {
    dbg->add(contentBlocks, "except_bordering");
  }

  // For left and right cuts, text counts only on lines at least twice as wide as tall.
  // A single letter-sized block in the side margin, such as a binding hole, also passes
  // the text line test; counted as text it kept hole marks inside the box although they
  // lie next to the page edge (1.0.51).
  // For top and bottom cuts, narrow lines count only when they hold a glyph-like mark
  // (a page number), not a dot or stain (1.0.52).
  BinaryImage lateralTextMask;
  BinaryImage endTextMask;
  BinaryImage textMask(estimateTextMask(content, contentBlocks, dbg, &lateralTextMask, &endTextMask));
  if (dbg) {
    dbg->add(lateralTextMask, "lateralTextMask");
    BinaryImage narrow(textMask);
    rasterOp<RopSubtract<RopDst, RopSrc>>(narrow, lateralTextMask);
    dbg->add(narrow, "narrowTextLines");
    dbg->add(endTextMask, "endTextMask");
  }
  if (dbg) {
    QImage textMaskVisualized(content.size(), QImage::Format_ARGB32_Premultiplied);
    textMaskVisualized.fill(0xffffffff);  // Opaque white.
    QPainter painter(&textMaskVisualized);

    QImage tmp(content.size(), QImage::Format_ARGB32_Premultiplied);
    tmp.fill(0xff64dd62);  // Opaque light green.
    tmp.setAlphaChannel(textMask.inverted().toQImage());
    painter.drawImage(QPoint(0, 0), tmp);

    tmp.fill(0xe0000000);  // Mostly transparent black.
    tmp.setAlphaChannel(content.inverted().toQImage());
    painter.drawImage(QPoint(0, 0), tmp);

    painter.end();

    dbg->add(textMaskVisualized, "textMask");
  }

  // Make textMask strore the actual content pixels that are text.
  rasterOp<RopAnd<RopSrc, RopDst>>(textMask, content);
  rasterOp<RopAnd<RopSrc, RopDst>>(lateralTextMask, content);
  rasterOp<RopAnd<RopSrc, RopDst>>(endTextMask, content);

  QRect contentRect(contentBlocks.contentBoundingBox());
  // Temporarily reuse horShadowsSeed and verShadowsSeed.
  // It's OK they are null.
  segmentGarbage(garbage, horShadowsSeed, verShadowsSeed, dbg);
  garbage.release();

  if (dbg) {
    dbg->add(horShadowsSeed, "initial_hor_garbage");
    dbg->add(verShadowsSeed, "initial_vert_garbage");
  }

  GarbageMap horGarbage(GarbageMap::HOR, horShadowsSeed.release());
  GarbageMap vertGarbage(GarbageMap::VERT, verShadowsSeed.release());

  enum Side { LEFT = 1, RIGHT = 2, TOP = 4, BOTTOM = 8 };

  int sideMask = LEFT | RIGHT | TOP | BOTTOM;

  while (sideMask && !contentRect.isEmpty()) {
    QRect oldContentRect;

    if (sideMask & LEFT) {
      sideMask &= ~LEFT;
      oldContentRect = contentRect;
      contentRect = trimLeft(content, contentBlocks, lateralTextMask, contentRect, vertGarbage, dbg);

      status.throwIfCancelled();

      if (contentRect.isEmpty()) {
        break;
      }
      if (oldContentRect != contentRect) {
        sideMask |= LEFT | TOP | BOTTOM;
      }
    }

    if (sideMask & RIGHT) {
      sideMask &= ~RIGHT;
      oldContentRect = contentRect;
      contentRect = trimRight(content, contentBlocks, lateralTextMask, contentRect, vertGarbage, dbg);

      status.throwIfCancelled();

      if (contentRect.isEmpty()) {
        break;
      }
      if (oldContentRect != contentRect) {
        sideMask |= RIGHT | TOP | BOTTOM;
      }
    }

    if (sideMask & TOP) {
      sideMask &= ~TOP;
      oldContentRect = contentRect;
      contentRect = trimTop(content, contentBlocks, endTextMask, contentRect, horGarbage, dbg);

      status.throwIfCancelled();

      if (contentRect.isEmpty()) {
        break;
      }
      if (oldContentRect != contentRect) {
        sideMask |= TOP | LEFT | RIGHT;
      }
    }

    if (sideMask & BOTTOM) {
      sideMask &= ~BOTTOM;
      oldContentRect = contentRect;
      contentRect = trimBottom(content, contentBlocks, endTextMask, contentRect, horGarbage, dbg);

      status.throwIfCancelled();

      if (contentRect.isEmpty()) {
        break;
      }
      if (oldContentRect != contentRect) {
        sideMask |= BOTTOM | LEFT | RIGHT;
      }
    }

    if ((contentRect.width() < 8) || (contentRect.height() < 8)) {
      contentRect = QRect();
      break;
    } else if ((contentRect.width() < 30) && (contentRect.height() > contentRect.width() * 20)) {
      contentRect = QRect();
      break;
    }
  }

  // Debug only: the box at each later stage, drawn on the working image.
  const auto showBox = [&](const QRect& box, const char* label) {
    if (!dbg) {
      return;
    }
    QImage canvas = gray150.convertToFormat(QImage::Format_RGB32);
    QPainter painter(&canvas);
    painter.setPen(QPen(Qt::red, 2));
    painter.drawRect(box);
    painter.end();
    dbg->add(canvas,
             QStringLiteral("%1 %2,%3 %4x%5").arg(label).arg(box.x()).arg(box.y()).arg(box.width()).arg(box.height()));
  };
  showBox(contentRect, "box_after_trimming");
  if (!contentRect.isEmpty()) {
    status.throwIfCancelled();
    BinaryImage ink(content);
    rasterOp<RopAnd<RopSrc, RopDst>>(ink, contentBlocks);
    const int left = marginSpeckInset(ink, content, contentRect, true);
    const int right = marginSpeckInset(ink, content, contentRect, false);
    contentRect.adjust(left, 0, -right, 0);
    showBox(contentRect, "box_after_speck_inset");
    if (dbg) {
      dbg->add(ink, "ink");
    }
    contentRect = structuredContentBox(status, gray150, ink, content, contentRect, xform150dpi.resultingPreCropArea());
    showBox(contentRect, "box_after_structured");
    contentRect = trimFaintSideMarks(status, gray150, content, lateralTextMask, contentRect);
    showBox(contentRect, "box_after_faint_marks");
  }

  // Increase the content rect due to cutting off the content at edges because of rescaling made.
  if (!contentRect.isEmpty()) {
    contentRect.adjust(-1, -1, 1, 1);
  }

  // Transform back from 150dpi.
  QTransform combinedXform(xform150dpi.transform().inverted());
  combinedXform *= data.xform().transform();
  return combinedXform.mapRect(QRectF(contentRect)).intersected(data.xform().resultingRect());
}  // ContentBoxFinder::findContentBox

namespace {
struct Bounds {
  // All are inclusive.
  int left;
  int right;
  int top;
  int bottom;

  Bounds() : left(INT_MAX), right(INT_MIN), top(INT_MAX), bottom(INT_MIN) {}

  bool isInside(int x, int y) const {
    if (x < left) {
      return false;
    } else if (x > right) {
      return false;
    } else if (y < top) {
      return false;
    } else if (y > bottom) {
      return false;
    } else {
      return true;
    }
  }

  void forceInside(int x, int y) {
    if (x < left) {
      left = x;
    }
    if (x > right) {
      right = x;
    }
    if (y < top) {
      top = y;
    }
    if (y > bottom) {
      bottom = y;
    }
  }
};
}  // namespace

void ContentBoxFinder::trimContentBlocksInPlace(const imageproc::BinaryImage& content,
                                                imageproc::BinaryImage& contentBlocks) {
  const ConnectivityMap cmap(contentBlocks, CONN4);
  std::vector<Bounds> bounds(cmap.maxLabel() + 1);

  int width = content.width();
  int height = content.height();
  const uint32_t msb = uint32_t(1) << 31;

  const uint32_t* contentLine = content.data();
  const int contentStride = content.wordsPerLine();
  const uint32_t* cmapLine = cmap.data();
  const int cmapStride = cmap.stride();
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const uint32_t label = cmapLine[x];
      if (label == 0) {
        continue;
      }
      if (contentLine[x >> 5] & (msb >> (x & 31))) {
        bounds[label].forceInside(x, y);
      }
    }
    cmapLine += cmapStride;
    contentLine += contentStride;
  }

  uint32_t* cbLine = contentBlocks.data();
  const int cbStride = contentBlocks.wordsPerLine();
  cmapLine = cmap.data();
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const uint32_t label = cmapLine[x];
      if (label == 0) {
        continue;
      }
      if (!bounds[label].isInside(x, y)) {
        cbLine[x >> 5] &= ~(msb >> (x & 31));
      }
    }
    cmapLine += cmapStride;
    cbLine += cbStride;
  }
}  // ContentBoxFinder::trimContentBlocksInPlace

void ContentBoxFinder::inPlaceRemoveAreasTouchingBorders(imageproc::BinaryImage& contentBlocks, DebugImages* dbg) {
  // We could just do a seed fill from borders, but that
  // has the potential to remove too much.  Instead, we
  // do something similar to a seed fill, but with a limited
  // spread distance.


  const int width = contentBlocks.width();
  const int height = contentBlocks.height();

  const auto maxSpreadDist = static_cast<uint16_t>(std::min(width, height) / 4);

  std::vector<uint16_t> map((width + 2) * (height + 2), ~uint16_t(0));

  uint32_t* cbLine = contentBlocks.data();
  const int cbStride = contentBlocks.wordsPerLine();
  uint16_t* mapLine = &map[0] + width + 3;
  const int mapStride = width + 2;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      uint32_t mask = cbLine[x >> 5] >> (31 - (x & 31));
      mask &= uint32_t(1);
      --mask;

      // WHITE -> max, BLACK -> 0
      mapLine[x] = static_cast<uint16_t>(mask);
    }
    mapLine += mapStride;
    cbLine += cbStride;
  }

  std::queue<uint16_t*> queue;
  // Initialize border seeds.
  mapLine = &map[0] + width + 3;
  for (int x = 0; x < width; ++x) {
    if (mapLine[x] == 0) {
      mapLine[x] = maxSpreadDist;
      queue.push(&mapLine[x]);
    }
  }
  for (int y = 1; y < height - 1; ++y) {
    if (mapLine[0] == 0) {
      mapLine[0] = maxSpreadDist;
      queue.push(&mapLine[0]);
    }
    if (mapLine[width - 1] == 0) {
      mapLine[width - 1] = maxSpreadDist;
      queue.push(&mapLine[width - 1]);
    }
    mapLine += mapStride;
  }
  for (int x = 0; x < width; ++x) {
    if (mapLine[x] == 0) {
      mapLine[x] = maxSpreadDist;
      queue.push(&mapLine[x]);
    }
  }

  if (queue.empty()) {
    // Common case optimization.
    return;
  }

  while (!queue.empty()) {
    uint16_t* cell = queue.front();
    queue.pop();

    assert(*cell != 0);
    const auto newDist = static_cast<uint16_t>(*cell - 1);

    uint16_t* nbh = cell - mapStride;
    if (newDist > *nbh) {
      *nbh = newDist;
      queue.push(nbh);
    }

    nbh = cell - 1;
    if (newDist > *nbh) {
      *nbh = newDist;
      queue.push(nbh);
    }

    nbh = cell + 1;
    if (newDist > *nbh) {
      *nbh = newDist;
      queue.push(nbh);
    }

    nbh = cell + mapStride;
    if (newDist > *nbh) {
      *nbh = newDist;
      queue.push(nbh);
    }
  }

  cbLine = contentBlocks.data();
  mapLine = &map[0] + width + 3;
  const uint32_t msb = uint32_t(1) << 31;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      if (mapLine[x] + 1 > 1) {  // If not 0 or ~uint16_t(0)
        cbLine[x >> 5] &= ~(msb >> (x & 31));
      }
    }
    mapLine += mapStride;
    cbLine += cbStride;
  }
}  // ContentBoxFinder::inPlaceRemoveAreasTouchingBorders

void ContentBoxFinder::segmentGarbage(const imageproc::BinaryImage& garbage,
                                      imageproc::BinaryImage& horGarbage,
                                      imageproc::BinaryImage& vertGarbage,
                                      DebugImages* dbg) {
  horGarbage = openBrick(garbage, QSize(200, 1), WHITE);

  QRect rect(garbage.rect());
  rect.setHeight(1);
  rasterOp<RopOr<RopSrc, RopDst>>(horGarbage, rect, garbage, rect.topLeft());
  rect.moveBottom(garbage.rect().bottom());
  rasterOp<RopOr<RopSrc, RopDst>>(horGarbage, rect, garbage, rect.topLeft());

  vertGarbage = openBrick(garbage, QSize(1, 200), WHITE);

  rect = garbage.rect();
  rect.setWidth(1);
  rasterOp<RopOr<RopSrc, RopDst>>(vertGarbage, rect, garbage, rect.topLeft());
  rect.moveRight(garbage.rect().right());
  rasterOp<RopOr<RopSrc, RopDst>>(vertGarbage, rect, garbage, rect.topLeft());

  ConnectivityMap cmap(garbage.size());

  cmap.addComponent(vertGarbage);
  vertGarbage.fill(WHITE);
  cmap.addComponent(horGarbage);
  horGarbage.fill(WHITE);

  InfluenceMap imap(cmap, garbage);
  cmap = ConnectivityMap();

  const int width = garbage.width();
  const int height = garbage.height();

  InfluenceMap::Cell* imapLine = imap.data();
  const int imapStride = imap.stride();

  uint32_t* vgLine = vertGarbage.data();
  const int vgStride = vertGarbage.wordsPerLine();
  uint32_t* hgLine = horGarbage.data();
  const int hgStride = horGarbage.wordsPerLine();

  const uint32_t msb = uint32_t(1) << 31;

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      switch (imapLine[x].label) {
        case 1:
          vgLine[x >> 5] |= msb >> (x & 31);
          break;
        case 2:
          hgLine[x >> 5] |= msb >> (x & 31);
          break;
        default:
          break;
      }
    }
    imapLine += imapStride;
    vgLine += vgStride;
    hgLine += hgStride;
  }

  BinaryImage unconnectedGarbage(garbage);
  rasterOp<RopSubtract<RopDst, RopSrc>>(unconnectedGarbage, horGarbage);
  rasterOp<RopSubtract<RopDst, RopSrc>>(unconnectedGarbage, vertGarbage);

  rasterOp<RopOr<RopSrc, RopDst>>(horGarbage, unconnectedGarbage);
  rasterOp<RopOr<RopSrc, RopDst>>(vertGarbage, unconnectedGarbage);
}  // ContentBoxFinder::segmentGarbage

imageproc::BinaryImage ContentBoxFinder::estimateTextMask(const imageproc::BinaryImage& content,
                                                          const imageproc::BinaryImage& contentBlocks,
                                                          DebugImages* dbg,
                                                          imageproc::BinaryImage* wideLines,
                                                          imageproc::BinaryImage* printLines) {
  // We differentiate between a text line and a slightly skewed straight
  // line (which may have a fill factor similar to that of text) by the
  // presence of ultimate eroded points.

  PerformanceDiagnostics::StageTimer timer("select_content.text_mask");
  const BinaryImage ueps(SEDM(content, SEDM::DIST_TO_BLACK, SEDM::DIST_TO_NO_BORDERS).findPeaksDestructive());
  if (dbg) {
    QImage canvas(contentBlocks.toQImage().convertToFormat(QImage::Format_ARGB32_Premultiplied));
    QPainter painter;
    painter.begin(&canvas);
    QImage overlay(canvas.size(), canvas.format());
    overlay.fill(0xff0000ff);  // opaque blue
    overlay.setAlphaChannel(content.inverted().toQImage());
    painter.drawImage(QPoint(0, 0), overlay);

    BinaryImage uepsOnContentBlocks(contentBlocks);
    rasterOp<RopAnd<RopSrc, RopDst>>(uepsOnContentBlocks, ueps);

    overlay.fill(0xffffff00);  // opaque yellow
    overlay.setAlphaChannel(uepsOnContentBlocks.inverted().toQImage());
    painter.drawImage(QPoint(0, 0), overlay);

    painter.end();
    dbg->add(canvas, "ueps");
  }

  BinaryImage textMask(content.size(), WHITE);
  BinaryImage wide(content.size(), WHITE);
  BinaryImage narrow(content.size(), WHITE);

  const int minTextHeight = 6;

  ConnCompEraserExt eraser(contentBlocks, CONN4);
  while (true) {
    const ConnComp cc(eraser.nextConnComp());
    if (cc.isNull()) {
      break;
    }

    BinaryImage ccImg(eraser.computeConnCompImage());
    BinaryImage contentImg(ccImg.size());
    rasterOp<RopSrc>(contentImg, contentImg.rect(), content, cc.rect().topLeft());

    // Note that some content may actually be not masked
    // by contentBlocks, because we build contentBlocks
    // based on despeckled content image.
    rasterOp<RopAnd<RopSrc, RopDst>>(contentImg, ccImg);

    const SlicedHistogram hist(contentImg, SlicedHistogram::ROWS);
    const SlicedHistogram blockHist(ccImg, SlicedHistogram::ROWS);

    assert(hist.size() != 0);

    using Range = std::pair<const int*, const int*>;
    std::vector<Range> ranges;
    std::vector<Range> splittableRanges;
    splittableRanges.emplace_back(&hist[0], &hist[hist.size() - 1]);

    std::vector<int> maxForward(hist.size());
    std::vector<int> maxBackwards(hist.size());

    // Try splitting text lines.
    while (!splittableRanges.empty()) {
      const int* const first = splittableRanges.back().first;
      const int* const last = splittableRanges.back().second;
      splittableRanges.pop_back();

      if (last - first < minTextHeight - 1) {
        // Just ignore such a small segment.
        continue;
      }
      // Fill maxForward and maxBackwards.
      {
        int prev = *first;
        for (int i = 0; i <= last - first; ++i) {
          prev = std::max(prev, first[i]);
          maxForward[i] = prev;
        }
        prev = *last;
        for (int i = 0; i <= last - first; ++i) {
          prev = std::max(prev, last[-i]);
          maxBackwards[i] = prev;
        }
      }

      int bestMagnitude = std::numeric_limits<int>::min();
      const int* bestSplitPos = nullptr;
      assert(first != last);
      for (const int* p = first + 1; p != last; ++p) {
        const int peak1 = maxForward[p - (first + 1)];
        const int peak2 = maxBackwards[(last - 1) - p];
        if (*p * 3.5 > 0.5 * (peak1 + peak2)) {
          continue;
        }
        const int shoulder1 = peak1 - *p;
        const int shoulder2 = peak2 - *p;
        if ((shoulder1 <= 0) || (shoulder2 <= 0)) {
          continue;
        }
        if (std::min(shoulder1, shoulder2) * 20 < std::max(shoulder1, shoulder2)) {
          continue;
        }

        const int magnitude = shoulder1 + shoulder2;
        if (magnitude > bestMagnitude) {
          bestMagnitude = magnitude;
          bestSplitPos = p;
        }
      }

      if (bestSplitPos) {
        splittableRanges.emplace_back(first, bestSplitPos - 1);
        splittableRanges.emplace_back(bestSplitPos + 1, last);
      } else {
        ranges.emplace_back(first, last);
      }
    }

    for (const Range& range : qAsConst(ranges)) {
      const auto first = static_cast<int>(range.first - &hist[0]);
      const auto last = static_cast<int>(range.second - &hist[0]);
      if (last - first < minTextHeight - 1) {
        continue;
      }

      int64_t weightedY = 0;
      int totalWeight = 0;
      for (int i = first; i <= last; ++i) {
        const int val = hist[i];
        weightedY += val * i;
        totalWeight += val;
      }

      if (totalWeight == 0) {
        // qDebug() << "no black pixels at all";
        continue;
      }

      const double minFillFactor = 0.22;
      const double maxFillFactor = 0.65;

      const auto centerY = static_cast<int>((weightedY + totalWeight / 2) / totalWeight);
      int top = centerY - minTextHeight / 2;
      int bottom = top + minTextHeight - 1;
      int numBlack = 0;
      int numTotal = 0;
      int maxWidth = 0;
      if ((top < first) || (bottom > last)) {
        continue;
      }
      for (int i = top; i <= bottom; ++i) {
        numBlack += hist[i];
        numTotal += blockHist[i];
        maxWidth = std::max(maxWidth, blockHist[i]);
      }
      if (numBlack < numTotal * minFillFactor) {
        // qDebug() << "initial fill factor too low";
        continue;
      }
      if (numBlack > numTotal * maxFillFactor) {
        // qDebug() << "initial fill factor too high";
        continue;
      }

      // Extend the top and bottom of the text line.
      while ((top > first || bottom < last) && std::abs((centerY - top) - (bottom - centerY)) <= 1) {
        const int newTop = (top > first) ? top - 1 : top;
        const int newBottom = (bottom < last) ? bottom + 1 : bottom;
        numBlack += hist[newTop] + hist[newBottom];
        numTotal += blockHist[newTop] + blockHist[newBottom];
        if (numBlack < numTotal * minFillFactor) {
          break;
        }
        maxWidth = std::max(maxWidth, blockHist[newTop]);
        maxWidth = std::max(maxWidth, blockHist[newBottom]);
        top = newTop;
        bottom = newBottom;
      }

      if (numBlack > numTotal * maxFillFactor) {
        // qDebug() << "final fill factor too high";
        continue;
      }

      if (maxWidth < (bottom - top + 1) * 0.6) {
        // qDebug() << "aspect ratio too low";
        continue;
      }

      QRect lineRect(cc.rect());
      lineRect.setTop(cc.rect().top() + top);
      lineRect.setBottom(cc.rect().top() + bottom);

      // Check if there are enough ultimate eroded points on the line.
      auto uepsTodo = int(0.4 * lineRect.width() / lineRect.height());
      if (uepsTodo) {
        BinaryImage lineUeps(lineRect.size());
        rasterOp<RopSrc>(lineUeps, lineUeps.rect(), contentBlocks, lineRect.topLeft());
        rasterOp<RopAnd<RopSrc, RopDst>>(lineUeps, lineUeps.rect(), ueps, lineRect.topLeft());
        ConnCompEraser uepsEraser(lineUeps, CONN4);
        ConnComp cc;
        for (; uepsTodo && !(cc = uepsEraser.nextConnComp()).isNull(); --uepsTodo) {
          // Erase components until uepsTodo reaches zero or there are no more components.
        }
        if (uepsTodo) {
          // Not enough ueps were found.
          // qDebug() << "Not enough UEPs.";
          continue;
        }
      }
      // Write this block to the text mask.
      rasterOp<RopOr<RopSrc, RopDst>>(textMask, lineRect, ccImg, QPoint(0, top));
      rasterOp<RopOr<RopSrc, RopDst>>(lineRect.width() >= 2 * lineRect.height() ? wide : narrow, lineRect, ccImg,
                                      QPoint(0, top));
    }
  }
  if (printLines) {
    *printLines = printLikeNarrowLines(content, wide, narrow);
    rasterOp<RopOr<RopSrc, RopDst>>(*printLines, wide);
  }
  if (wideLines) {
    *wideLines = wide;
  }
  return textMask;
}  // ContentBoxFinder::estimateTextMask

QRect ContentBoxFinder::trimLeft(const imageproc::BinaryImage& content,
                                 const imageproc::BinaryImage& contentBlocks,
                                 const imageproc::BinaryImage& text,
                                 const QRect& area,
                                 GarbageMap& garbage,
                                 DebugImages* const dbg) {
  const SlicedHistogram hist(contentBlocks, area, SlicedHistogram::COLS);

  size_t start = 0;
  while (start < hist.size()) {
    size_t firstWs = start;
    for (; firstWs < hist.size() && hist[firstWs] != 0; ++firstWs) {
      // Skip non-empty columns.
    }
    size_t firstNonWs = firstWs;
    for (; firstNonWs < hist.size() && hist[firstNonWs] == 0; ++firstNonWs) {
      // Skip empty columns.
    }

    firstWs += area.left();
    firstNonWs += area.left();

    QRect newArea(area);
    newArea.setLeft(static_cast<int>(firstNonWs));
    if (newArea.isEmpty()) {
      return area;
    }

    QRect removedArea(area);
    removedArea.setRight(static_cast<int>(firstWs - 1));
    if (removedArea.isEmpty()) {
      return newArea;
    }

    bool canRetryGrouped = false;
    const QRect res = trim(content, contentBlocks, text, area, newArea, removedArea, garbage, canRetryGrouped, dbg);
    if (canRetryGrouped) {
      start = firstNonWs - area.left();
    } else {
      return res;
    }
  }
  return area;
}  // ContentBoxFinder::trimLeft

QRect ContentBoxFinder::trimRight(const imageproc::BinaryImage& content,
                                  const imageproc::BinaryImage& contentBlocks,
                                  const imageproc::BinaryImage& text,
                                  const QRect& area,
                                  GarbageMap& garbage,
                                  DebugImages* const dbg) {
  const SlicedHistogram hist(contentBlocks, area, SlicedHistogram::COLS);

  auto start = static_cast<int>(hist.size() - 1);
  while (start >= 0) {
    int firstWs = start;
    for (; firstWs >= 0 && hist[firstWs] != 0; --firstWs) {
      // Skip non-empty columns.
    }
    int firstNonWs = firstWs;
    for (; firstNonWs >= 0 && hist[firstNonWs] == 0; --firstNonWs) {
      // Skip empty columns.
    }

    firstWs += area.left();
    firstNonWs += area.left();

    QRect newArea(area);
    newArea.setRight(firstNonWs);
    if (newArea.isEmpty()) {
      return area;
    }

    QRect removedArea(area);
    removedArea.setLeft(firstWs + 1);
    if (removedArea.isEmpty()) {
      return newArea;
    }

    bool canRetryGrouped = false;
    const QRect res = trim(content, contentBlocks, text, area, newArea, removedArea, garbage, canRetryGrouped, dbg);
    if (canRetryGrouped) {
      start = firstNonWs - area.left();
    } else {
      return res;
    }
  }
  return area;
}  // ContentBoxFinder::trimRight

QRect ContentBoxFinder::trimTop(const imageproc::BinaryImage& content,
                                const imageproc::BinaryImage& contentBlocks,
                                const imageproc::BinaryImage& text,
                                const QRect& area,
                                GarbageMap& garbage,
                                DebugImages* const dbg) {
  const SlicedHistogram hist(contentBlocks, area, SlicedHistogram::ROWS);

  size_t start = 0;
  while (start < hist.size()) {
    size_t firstWs = start;
    for (; firstWs < hist.size() && hist[firstWs] != 0; ++firstWs) {
      // Skip non-empty columns.
    }
    size_t firstNonWs = firstWs;
    for (; firstNonWs < hist.size() && hist[firstNonWs] == 0; ++firstNonWs) {
      // Skip empty columns.
    }

    firstWs += area.top();
    firstNonWs += area.top();

    QRect newArea(area);
    newArea.setTop(static_cast<int>(firstNonWs));
    if (newArea.isEmpty()) {
      return area;
    }

    QRect removedArea(area);
    removedArea.setBottom(static_cast<int>(firstWs - 1));
    if (removedArea.isEmpty()) {
      return newArea;
    }

    bool canRetryGrouped = false;
    const QRect res = trim(content, contentBlocks, text, area, newArea, removedArea, garbage, canRetryGrouped, dbg);
    if (canRetryGrouped) {
      start = firstNonWs - area.top();
    } else {
      return res;
    }
  }
  return area;
}  // ContentBoxFinder::trimTop

QRect ContentBoxFinder::trimBottom(const imageproc::BinaryImage& content,
                                   const imageproc::BinaryImage& contentBlocks,
                                   const imageproc::BinaryImage& text,
                                   const QRect& area,
                                   GarbageMap& garbage,
                                   DebugImages* const dbg) {
  const SlicedHistogram hist(contentBlocks, area, SlicedHistogram::ROWS);

  auto start = static_cast<int>(hist.size() - 1);
  while (start >= 0) {
    int firstWs = start;
    for (; firstWs >= 0 && hist[firstWs] != 0; --firstWs) {
      // Skip non-empty columns.
    }
    int firstNonWs = firstWs;
    for (; firstNonWs >= 0 && hist[firstNonWs] == 0; --firstNonWs) {
      // Skip empty columns.
    }

    firstWs += area.top();
    firstNonWs += area.top();

    QRect newArea(area);
    newArea.setBottom(firstNonWs);
    if (newArea.isEmpty()) {
      return area;
    }

    QRect removedArea(area);
    removedArea.setTop(firstWs + 1);
    if (removedArea.isEmpty()) {
      return newArea;
    }

    bool canRetryGrouped = false;
    const QRect res = trim(content, contentBlocks, text, area, newArea, removedArea, garbage, canRetryGrouped, dbg);
    if (canRetryGrouped) {
      start = firstNonWs - area.top();
    } else {
      return res;
    }
  }
  return area;
}  // ContentBoxFinder::trimBottom

namespace {
// Distances to the content that would remain after a cut, for the removed strip only; that is the
// only place trim() reads them. All remaining content lies in newArea.
StripDistance buildOthersStrip(const BinaryImage& content,
                               const BinaryImage& contentBlocks,
                               const QRect& newArea,
                               const QRect& removedArea) {
  PerformanceDiagnostics::StageTimer timer("trim.others_map");
  BinaryImage remainingContent(contentBlocks.size(), WHITE);
  rasterOp<RopSrc>(remainingContent, newArea, content, newArea.topLeft());
  rasterOp<RopAnd<RopSrc, RopDst>>(remainingContent, newArea, contentBlocks, newArea.topLeft());
  return StripDistance(remainingContent, newArea, removedArea);
}

struct ProximitySums {
  double toGarbage = 0;
  double toOthers = 0;
  int count = 0;
};

// Adds up the distances of the removed strip's content-block pixels to the garbage and to the
// remaining content; trim() compares the two sums.
ProximitySums sumProximityDistances(const BinaryImage& contentBlocks,
                                    const SEDM& garbageMap,
                                    const StripDistance& othersStrip,
                                    const QRect& removedArea) {
  ProximitySums sums;
  const uint32_t* cbLine = contentBlocks.data();
  const int cbStride = contentBlocks.wordsPerLine();
  const uint32_t msb = uint32_t(1) << 31;

  const uint32_t* dmGarbageLine = garbageMap.data();
  const int dmStride = garbageMap.stride();

  cbLine += cbStride * removedArea.top();
  dmGarbageLine += dmStride * removedArea.top();
  for (int y = removedArea.top(); y <= removedArea.bottom(); ++y) {
    for (int x = removedArea.left(); x <= removedArea.right(); ++x) {
      if (cbLine[x >> 5] & (msb >> (x & 31))) {
        sums.toGarbage += std::sqrt((double) dmGarbageLine[x]);
        sums.toOthers += std::sqrt((double) othersStrip.at(x, y));
        ++sums.count;
      }
    }
    cbLine += cbStride;
    dmGarbageLine += dmStride;
  }
  return sums;
}
}  // namespace

QRect ContentBoxFinder::trim(const imageproc::BinaryImage& content,
                             const imageproc::BinaryImage& contentBlocks,
                             const imageproc::BinaryImage& text,
                             const QRect& area,
                             const QRect& newArea,
                             const QRect& removedArea,
                             GarbageMap& garbage,
                             bool& canRetryGrouped,
                             DebugImages* const dbg) {
  canRetryGrouped = false;

  QImage visualized;

  if (dbg) {
    visualized = QImage(contentBlocks.size(), QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&visualized);
    painter.drawImage(QPoint(0, 0), contentBlocks.toQImage());

    QPainterPath outerPath;
    outerPath.addRect(visualized.rect());
    QPainterPath innerPath;
    innerPath.addRect(area);

    // Fill already rejected area with translucent gray.
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0x00, 0x00, 0x00, 50));
    painter.drawPath(outerPath.subtracted(innerPath));
  }

  // Don't trim too much.
  while (removedArea.width() * removedArea.height() > 0.3 * (newArea.width() * newArea.height())) {
    // It's a loop just to be able to break from it.

    // There is a special case when there is nothing but
    // garbage on the page.  Let's try to handle it here.
    if ((removedArea.width() < 6) || (removedArea.height() < 6)) {
      break;
    }

    if (dbg) {
      QPainter painter(&visualized);
      painter.setPen(Qt::NoPen);
      painter.setBrush(QColor(0x5f, 0xdf, 0x57, 50));
      painter.drawRect(removedArea);
      painter.drawRect(newArea);
      painter.end();
      dbg->add(visualized, QStringLiteral("trim_too_much removed %1,%2 %3x%4 kept %5x%6")
                               .arg(removedArea.x())
                               .arg(removedArea.y())
                               .arg(removedArea.width())
                               .arg(removedArea.height())
                               .arg(newArea.width())
                               .arg(newArea.height()));
    }
    return area;
  }

  const int contentPixels = content.countBlackPixels(removedArea);

  const bool verticalCut = (newArea.top() == area.top() && newArea.bottom() == area.bottom());
  // qDebug() << "vertical cut: " << verticalCut;
  // Ranged from 0.0 to 1.0.  When it's less than 0.5, objects
  // are more likely to be considered as garbage.  When it's
  // more than 0.5, objects are less likely to be considered
  // as garbage.
  double proximityBias = verticalCut ? 0.5 : 0.65;

  const int numTextPixels = text.countBlackPixels(removedArea);
  if (numTextPixels == 0) {
    proximityBias = verticalCut ? 0.4 : 0.5;
  } else {
    int totalPixels = contentPixels;
    totalPixels += garbage.image().countBlackPixels(removedArea);

    // qDebug() << "numTextPixels = " << numTextPixels;
    // qDebug() << "totalPixels = " << totalPixels;
    ++totalPixels;  // just in case
    const double minTextInfluence = 0.2;
    const double maxTextInfluence = 1.0;
    const int upperThreshold = 5000;
    double textInfluence = maxTextInfluence;
    if (numTextPixels < upperThreshold) {
      textInfluence = minTextInfluence
                      + (maxTextInfluence - minTextInfluence) * std::log((double) numTextPixels)
                            / std::log((double) upperThreshold);
    }
    // qDebug() << "textInfluence = " << textInfluence;

    proximityBias += (1.0 - proximityBias) * textInfluence * numTextPixels / totalPixels;
    proximityBias = qBound(0.0, proximityBias, 1.0);
  }

  const StripDistance dmToOthers(buildOthersStrip(content, contentBlocks, newArea, removedArea));
  const ProximitySums sums = sumProximityDistances(contentBlocks, garbage.sedm(), dmToOthers, removedArea);
  double sumDistToGarbage = sums.toGarbage;
  double sumDistToOthers = sums.toOthers;
  const int count = sums.count;

  // qDebug() << "proximityBias = " << proximityBias;
  // qDebug() << "sumDistToGarbage = " << sumDistToGarbage;
  // qDebug() << "sumDistToOthers = " << sumDistToOthers;
  // qDebug() << "count = " << count;

  sumDistToGarbage *= proximityBias;
  sumDistToOthers *= 1.0 - proximityBias;

  if (sumDistToGarbage < sumDistToOthers) {
    garbage.add(content, removedArea);
    if (dbg) {
      QPainter painter(&visualized);
      painter.setPen(Qt::NoPen);
      painter.setBrush(QColor(0x5f, 0xdf, 0x57, 50));
      painter.drawRect(newArea);
      painter.setBrush(QColor(0xff, 0x20, 0x1e, 50));
      painter.drawRect(removedArea);
      painter.end();
      dbg->add(visualized, QStringLiteral("trimmed garbage %1 others %2 bias %3 count %4 removed %5,%6 %7x%8")
                               .arg(sumDistToGarbage, 0, 'f', 0)
                               .arg(sumDistToOthers, 0, 'f', 0)
                               .arg(proximityBias, 0, 'f', 2)
                               .arg(count)
                               .arg(removedArea.x())
                               .arg(removedArea.y())
                               .arg(removedArea.width())
                               .arg(removedArea.height()));
    }
    return newArea;
  } else {
    if (dbg) {
      QPainter painter(&visualized);
      painter.setPen(Qt::NoPen);
      painter.setBrush(QColor(0x5f, 0xdf, 0x57, 50));
      painter.drawRect(removedArea);
      painter.drawRect(newArea);
      painter.end();
      dbg->add(visualized, QStringLiteral("not_trimmed garbage %1 others %2 bias %3 count %4 removed %5,%6 %7x%8")
                               .arg(sumDistToGarbage, 0, 'f', 0)
                               .arg(sumDistToOthers, 0, 'f', 0)
                               .arg(proximityBias, 0, 'f', 2)
                               .arg(count)
                               .arg(removedArea.x())
                               .arg(removedArea.y())
                               .arg(removedArea.width())
                               .arg(removedArea.height()));
    }
    canRetryGrouped = (proximityBias < 0.85);
    return area;
  }
}  // ContentBoxFinder::trim

void ContentBoxFinder::filterShadows(const TaskStatus& status,
                                     imageproc::BinaryImage& shadows,
                                     DebugImages* const dbg) {
  // The input image should only contain shadows from the edges
  // of a page, but in practice it may also contain things like
  // a black table header which white letters on it.  Here we
  // try to filter them out.

#if 1
  // Shadows that touch borders are genuine and should not be removed.
  BinaryImage borders(shadows.size(), WHITE);
  borders.fillExcept(borders.rect().adjusted(1, 1, -1, -1), BLACK);

  BinaryImage touchingShadows(seedFill(borders, shadows, CONN8));
  rasterOp<RopXor<RopSrc, RopDst>>(shadows, touchingShadows);
  if (dbg) {
    dbg->add(shadows, "non_border_shadows");
  }

  if (shadows.countBlackPixels()) {
    BinaryImage invShadows(shadows.inverted());
    BinaryImage mask(seedFill(borders, invShadows, CONN8));
    borders.release();
    rasterOp<RopOr<RopNot<RopDst>, RopSrc>>(mask, shadows);
    if (dbg) {
      dbg->add(mask, "shadows_no_holes");
    }

    BinaryImage textMask(estimateTextMask(invShadows, mask, dbg));
    invShadows.release();
    mask.release();
    textMask = seedFill(textMask, shadows, CONN8);
    if (dbg) {
      dbg->add(textMask, "misclassified_shadows");
    }
    rasterOp<RopXor<RopSrc, RopDst>>(shadows, textMask);
  }

  rasterOp<RopOr<RopSrc, RopDst>>(shadows, touchingShadows);
#else   // if 1
        // White dots on black background may be a problem for us.
        // They may be misclassified as parts of white letters.
  BinaryImage reducedDithering(closeBrick(shadows, QSize(1, 2), BLACK));
  reducedDithering = closeBrick(reducedDithering, QSize(2, 1), BLACK);
  if (dbg) {
    dbg->add(reducedDithering, "reducedDithering");
  }

  status.throwIfCancelled();

  // Long white vertical lines are definately not spaces between letters.
  BinaryImage vertWhitespace(closeBrick(reducedDithering, QSize(1, 150), BLACK));
  if (dbg) {
    dbg->add(vertWhitespace, "vertWhitespace");
  }

  status.throwIfCancelled();

  // Join neighboring white letters.
  BinaryImage opened(openBrick(reducedDithering, QSize(10, 4), BLACK));
  reducedDithering.release();
  if (dbg) {
    dbg->add(opened, "opened");
  }

  status.throwIfCancelled();

  // Extract areas that became white as a result of the last operation.
  rasterOp<RopSubtract<RopNot<RopDst>, RopNot<RopSrc>>>(opened, shadows);
  if (dbg) {
    dbg->add(opened, "became white");
  }

  status.throwIfCancelled();
  // Join the spacings between words together.
  BinaryImage closed(closeBrick(opened, QSize(20, 1), WHITE));
  opened.release();
  rasterOp<RopAnd<RopSrc, RopDst>>(closed, vertWhitespace);
  vertWhitespace.release();
  if (dbg) {
    dbg->add(closed, "closed");
  }

  status.throwIfCancelled();
  // If we've got long enough and tall enough blocks, we assume they
  // are the text lines.
  opened = openBrick(closed, QSize(50, 10), WHITE);
  closed.release();
  if (dbg) {
    dbg->add(opened, "reopened");
  }

  status.throwIfCancelled();

  BinaryImage nonShadows(seedFill(opened, shadows, CONN8));
  opened.release();
  if (dbg) {
    dbg->add(nonShadows, "nonShadows");
  }

  status.throwIfCancelled();

  rasterOp<RopSubtract<RopDst, RopSrc>>(shadows, nonShadows);
#endif  // if 1
}  // ContentBoxFinder::filterShadows
}  // namespace select_content
