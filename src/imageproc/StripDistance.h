// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_IMAGEPROC_STRIPDISTANCE_H_
#define SCANTAILOR_IMAGEPROC_STRIPDISTANCE_H_

#include <QRect>
#include <cstdint>
#include <vector>

namespace imageproc {
class BinaryImage;

/**
 * Squared distances to the nearest black pixel, for the pixels of one rectangle only.
 *
 * The values are those of SEDM(black, DIST_TO_BLACK, DIST_TO_NO_BORDERS), but the map is built
 * for the strip alone. That pays when the black pixels lie in a known area next to the strip:
 * Select Content asks about the strip it is about to cut off and the content that stays.
 *
 * The fast path needs the strip to lie entirely above, below, left or right of the black
 * bounds. The distance to the black pixels is then fixed by the nearest black pixel of each
 * column (or row) seen from the strip side, and the same line pass as SEDM's finishes it. If
 * the strip overlaps the bounds in both directions, the whole map is built and cropped.
 */
class StripDistance {
 public:
  /**
   * \param black The image. All its black pixels must lie inside \p blackBounds.
   * \param blackBounds Where black pixels may be; clipped to the image.
   * \param strip The pixels to measure; clipped to the image.
   */
  StripDistance(const BinaryImage& black, const QRect& blackBounds, const QRect& strip);

  /** The measured pixels, in image coordinates. */
  const QRect& rect() const { return m_rect; }

  /** The squared distance at an image position inside rect(). */
  uint32_t at(int x, int y) const { return m_values[size_t(y - m_rect.top()) * m_rect.width() + (x - m_rect.left())]; }

 private:
  void buildFromColumns(const BinaryImage& black, const QRect& bounds, bool stripAbove);
  void buildFromRows(const BinaryImage& black, const QRect& bounds, bool stripLeft);
  void buildFromFullMap(const BinaryImage& black);

  QRect m_rect;
  std::vector<uint32_t> m_values;
};
}  // namespace imageproc
#endif
