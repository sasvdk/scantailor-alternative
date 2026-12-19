// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_SELECT_CONTENT_GARBAGEMAP_H_
#define SCANTAILOR_SELECT_CONTENT_GARBAGEMAP_H_

#include <BinaryImage.h>
#include <SEDM.h>

#include <QRect>

namespace select_content {
/**
 * The content that Select Content has rejected as garbage so far, with the distance map that
 * trim() reads. The map is rebuilt only when garbage was added since the last request.
 */
class GarbageMap {
 public:
  enum Type { HOR, VERT };

  GarbageMap(Type type, const imageproc::BinaryImage& garbage);

  void add(const imageproc::BinaryImage& garbage, const QRect& rect);

  const imageproc::BinaryImage& image() const { return m_garbage; }

  const imageproc::SEDM& sedm();

  // How many times the distance map was built; lets a check prove that the cache works.
  int buildCount() const { return m_buildCount; }

 private:
  imageproc::BinaryImage m_garbage;
  imageproc::SEDM m_sedm;
  imageproc::SEDM::Borders m_sedmBorders;
  bool m_sedmUpdatePending;
  int m_buildCount = 0;
};
}  // namespace select_content
#endif
