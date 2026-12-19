// SPDX-License-Identifier: GPL-3.0-or-later
#include "StripDistance.h"

#include "BinaryImage.h"
#include "BitOps.h"
#include "SEDM.h"

#include <algorithm>

namespace imageproc {
namespace {
constexpr int kNone = -1;

// The bits that belong to the columns left..right, one mask per word. The pixel at x is bit
// 31 - (x & 31) of word x >> 5.
std::vector<uint32_t> columnMasks(const int left, const int right) {
  const int firstWord = left >> 5;
  const int lastWord = right >> 5;
  std::vector<uint32_t> masks(size_t(lastWord - firstWord + 1), ~uint32_t(0));
  masks.front() &= ~uint32_t(0) >> (left & 31);
  masks.back() &= ~uint32_t(0) << (31 - (right & 31));
  return masks;
}

// For every column of the bounds, the row of the black pixel nearest to the strip, or kNone.
// Rows are visited from the strip side, so the first black pixel seen in a column is the one.
std::vector<int> nearestBlackRows(const BinaryImage& black, const QRect& bounds, const bool fromTop) {
  const int firstWord = bounds.left() >> 5;
  const std::vector<uint32_t> masks = columnMasks(bounds.left(), bounds.right());
  std::vector<uint32_t> found(masks.size(), 0);
  std::vector<int> rows(size_t(bounds.width()), kNone);
  size_t incomplete = masks.size();

  const int step = fromTop ? 1 : -1;
  const int firstRow = fromTop ? bounds.top() : bounds.bottom();
  for (int y = firstRow; y >= bounds.top() && y <= bounds.bottom() && incomplete > 0; y += step) {
    const uint32_t* line = black.data() + size_t(y) * black.wordsPerLine() + firstWord;
    for (size_t word = 0; word < masks.size(); ++word) {
      uint32_t fresh = line[word] & masks[word] & ~found[word];
      if (!fresh) {
        continue;
      }
      found[word] |= fresh;
      if (found[word] == masks[word]) {
        --incomplete;
      }
      while (fresh) {
        const int bit = countMostSignificantZeroes(fresh);
        rows[size_t(int(word << 5) + bit + (firstWord << 5) - bounds.left())] = y;
        fresh &= ~(uint32_t(1) << 31 >> bit);
      }
    }
  }
  return rows;
}

// For every row of the bounds, the column of the black pixel nearest to the strip, or kNone.
std::vector<int> nearestBlackColumns(const BinaryImage& black, const QRect& bounds, const bool fromLeft) {
  const int firstWord = bounds.left() >> 5;
  const int lastWord = bounds.right() >> 5;
  const std::vector<uint32_t> masks = columnMasks(bounds.left(), bounds.right());
  std::vector<int> columns(size_t(bounds.height()), kNone);

  for (int y = bounds.top(); y <= bounds.bottom(); ++y) {
    const uint32_t* line = black.data() + size_t(y) * black.wordsPerLine();
    int word = fromLeft ? firstWord : lastWord;
    for (; word >= firstWord && word <= lastWord; word += fromLeft ? 1 : -1) {
      const uint32_t bits = line[word] & masks[word - firstWord];
      if (bits) {
        const int bit = fromLeft ? countMostSignificantZeroes(bits) : 31 - countLeastSignificantZeroes(bits);
        columns[size_t(y - bounds.top())] = (word << 5) + bit;
        break;
      }
    }
  }
  return columns;
}

uint32_t squaredDistance(const int a, const int b) {
  const int delta = a - b;
  return uint32_t(delta * delta);
}
}  // namespace

StripDistance::StripDistance(const BinaryImage& black, const QRect& blackBounds, const QRect& strip)
    : m_rect(strip.intersected(black.rect())) {
  const QRect bounds = blackBounds.intersected(black.rect());
  m_values.assign(size_t(std::max(0, m_rect.width())) * std::max(0, m_rect.height()), SEDM::INF_DIST);
  if (m_rect.isEmpty() || bounds.isEmpty()) {
    return;
  }

  if (m_rect.bottom() < bounds.top() || m_rect.top() > bounds.bottom()) {
    buildFromColumns(black, bounds, m_rect.bottom() < bounds.top());
  } else if (m_rect.right() < bounds.left() || m_rect.left() > bounds.right()) {
    buildFromRows(black, bounds, m_rect.right() < bounds.left());
  } else {
    buildFromFullMap(black);
  }
}

void StripDistance::buildFromColumns(const BinaryImage& black, const QRect& bounds, const bool stripAbove) {
  const std::vector<int> nearestRows = nearestBlackRows(black, bounds, stripAbove);

  // The same padded line SEDM has after its column pass: one cell on each side, empty.
  const int lineLength = black.width() + 2;
  std::vector<uint32_t> line(static_cast<size_t>(lineLength));
  SEDM::LineScratch scratch;
  for (int y = m_rect.top(); y <= m_rect.bottom(); ++y) {
    std::fill(line.begin(), line.end(), SEDM::INF_DIST);
    for (int x = bounds.left(); x <= bounds.right(); ++x) {
      const int row = nearestRows[size_t(x - bounds.left())];
      if (row != kNone) {
        line[size_t(x) + 1] = squaredDistance(y, row);
      }
    }
    SEDM::processLine(line.data(), lineLength, scratch);
    std::copy_n(line.begin() + m_rect.left() + 1, m_rect.width(),
                m_values.begin() + size_t(y - m_rect.top()) * m_rect.width());
  }
}

void StripDistance::buildFromRows(const BinaryImage& black, const QRect& bounds, const bool stripLeft) {
  const std::vector<int> nearestColumns = nearestBlackColumns(black, bounds, stripLeft);

  // The column pass and the line pass swap roles here. Both are exact distance transforms, so the
  // result is the same; a check compares it with SEDM on random images.
  const int lineLength = black.height() + 2;
  std::vector<uint32_t> line(static_cast<size_t>(lineLength));
  SEDM::LineScratch scratch;
  for (int x = m_rect.left(); x <= m_rect.right(); ++x) {
    std::fill(line.begin(), line.end(), SEDM::INF_DIST);
    for (int y = bounds.top(); y <= bounds.bottom(); ++y) {
      const int column = nearestColumns[size_t(y - bounds.top())];
      if (column != kNone) {
        line[size_t(y) + 1] = squaredDistance(x, column);
      }
    }
    SEDM::processLine(line.data(), lineLength, scratch);
    for (int y = m_rect.top(); y <= m_rect.bottom(); ++y) {
      m_values[size_t(y - m_rect.top()) * m_rect.width() + (x - m_rect.left())] = line[size_t(y) + 1];
    }
  }
}

void StripDistance::buildFromFullMap(const BinaryImage& black) {
  const SEDM map(black, SEDM::DIST_TO_BLACK, SEDM::DIST_TO_NO_BORDERS);
  for (int y = m_rect.top(); y <= m_rect.bottom(); ++y) {
    const uint32_t* source = map.data() + size_t(y) * map.stride() + m_rect.left();
    std::copy_n(source, m_rect.width(), m_values.begin() + size_t(y - m_rect.top()) * m_rect.width());
  }
}
}  // namespace imageproc
