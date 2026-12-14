// SPDX-License-Identifier: GPL-3.0-or-later
#include "SidePanelWidths.h"

#include <algorithm>

namespace side_panels {
Widths fitToWindow(const Widths remembered, const int windowWidth) {
  const int filters = std::max(remembered.filters, 0);
  const int thumbnails = std::max(remembered.thumbnails, 0);
  const int limit = windowWidth * 2 / 3;
  const int total = filters + thumbnails;
  if (windowWidth <= 0 || total <= limit) {
    return {filters, thumbnails};
  }
  const double scale = double(limit) / total;
  return {int(filters * scale), int(thumbnails * scale)};
}
}  // namespace side_panels
