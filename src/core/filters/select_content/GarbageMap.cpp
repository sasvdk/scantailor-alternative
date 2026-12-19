// SPDX-License-Identifier: GPL-3.0-or-later
#include "GarbageMap.h"

#include <RasterOp.h>

#include "PerformanceDiagnostics.h"

namespace select_content {
using namespace imageproc;

GarbageMap::GarbageMap(const Type type, const BinaryImage& garbage)
    : m_garbage(garbage),
      m_sedmBorders(type == VERT ? SEDM::DIST_TO_VERT_BORDERS : SEDM::DIST_TO_HOR_BORDERS),
      m_sedmUpdatePending(true) {}

void GarbageMap::add(const BinaryImage& garbage, const QRect& rect) {
  rasterOp<RopOr<RopSrc, RopDst>>(m_garbage, rect, garbage, rect.topLeft());
  m_sedmUpdatePending = true;
}

const SEDM& GarbageMap::sedm() {
  if (m_sedmUpdatePending) {
    PerformanceDiagnostics::StageTimer timer("trim.garbage_map");
    m_sedm = SEDM(m_garbage, SEDM::DIST_TO_BLACK, m_sedmBorders);
    m_sedmUpdatePending = false;
    ++m_buildCount;
  }
  return m_sedm;
}
}  // namespace select_content
