// SPDX-License-Identifier: GPL-3.0-or-later
#include "FacingPagesLayout.h"

#include <algorithm>
#include <cmath>

namespace {
enum class Side { Left, Right };

struct Slot {
  int row;
  Side side;
};

// Page 1 stands alone on the right; pages 2 and 3 share the next row, 2 on the left, and so on.
Slot slotOf(const int index, const bool rightToLeft) {
  Slot slot;
  slot.row = (index + 1) / 2;
  const bool onRight = (index % 2 == 0);
  slot.side = (onRight != rightToLeft) ? Side::Right : Side::Left;
  return slot;
}

struct Rows {
  std::vector<double> top;
  std::vector<double> height;
  std::vector<int> pagesInRow;
  double widestLeft = 0;
  double widestRight = 0;
};

Rows measureRows(const FacingPagesLayout::Input& input) {
  Rows rows;
  const int count = int(input.sizes.size());
  const int rowCount = count == 0 ? 0 : (count + 2) / 2;
  rows.height.assign(size_t(rowCount), 0.0);
  rows.pagesInRow.assign(size_t(rowCount), 0);
  for (int index = 0; index < count; ++index) {
    const Slot slot = slotOf(index, input.rightToLeft);
    const QSizeF& size = input.sizes[size_t(index)];
    rows.height[size_t(slot.row)] = std::max(rows.height[size_t(slot.row)], size.height());
    ++rows.pagesInRow[size_t(slot.row)];
    double& widest = slot.side == Side::Left ? rows.widestLeft : rows.widestRight;
    widest = std::max(widest, size.width());
  }
  double top = input.spacing;
  for (const double height : rows.height) {
    rows.top.push_back(top);
    top += height + input.spacing;
  }
  return rows;
}

// Spreads follow each other from the second row on, so they form one run; page 1 and a lone last page get no line.
std::vector<FacingPagesLayout::SpineSegment> spineAlongSpreads(const Rows& rows, const double spacing) {
  std::vector<FacingPagesLayout::SpineSegment> segments;
  for (size_t row = 0; row < rows.top.size(); ++row) {
    if (rows.pagesInRow[row] < 2) {
      continue;
    }
    const double bottom = rows.top[row] + rows.height[row];
    const bool continues = !segments.empty() && rows.top[row] - segments.back().bottom <= spacing + 0.5;
    if (continues) {
      segments.back().bottom = bottom;
    } else {
      segments.push_back({rows.top[row], bottom});
    }
  }
  return segments;
}
}  // namespace

FacingPagesLayout::Result FacingPagesLayout::compute(const Input& input) {
  Result result;
  // A half pixel, so the 1 px spine line and the two pixels of space on each side fall on whole pixels.
  result.spineX = std::floor(input.panelWidth / 2) + 0.5;
  if (input.sizes.empty()) {
    result.sceneSize = QSizeF(input.panelWidth, 0);
    return result;
  }
  const Rows rows = measureRows(input);
  const double halfGutter = input.gutter / 2;
  const double leftNeed = rows.widestLeft > 0 ? input.edgeMargin + rows.widestLeft + halfGutter : 0.0;
  const double rightNeed = rows.widestRight > 0 ? input.edgeMargin + rows.widestRight + halfGutter : 0.0;
  // Two columns always: a panel too narrow for them is scrolled sideways, the thumbnails keep their size.
  result.spineX = std::max(result.spineX, std::ceil(leftNeed) + 0.5);

  result.positions.reserve(input.sizes.size());
  for (size_t index = 0; index < input.sizes.size(); ++index) {
    const Slot slot = slotOf(int(index), input.rightToLeft);
    const QSizeF& size = input.sizes[index];
    const double x = slot.side == Side::Left ? result.spineX - halfGutter - size.width() : result.spineX + halfGutter;
    result.positions.emplace_back(x, rows.top[size_t(slot.row)]);
  }
  result.spine = spineAlongSpreads(rows, input.spacing);
  const double width = std::max(input.panelWidth, result.spineX + rightNeed);
  result.sceneSize = QSizeF(width, rows.top.back() + rows.height.back());
  return result;
}
