// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QRectF>
#include <QSizeF>
#include <vector>
#include <cmath>
namespace page_layout {
struct ContentLayoutBox {
  QRectF page, content;
  QSizeF millimeters;
};
inline bool regularContentLayout(const ContentLayoutBox& b) {
  if (b.page.isEmpty() || b.content.isEmpty() || !b.page.contains(b.content) || b.millimeters.width() <= 0
      || b.millimeters.height() <= 0)
    return false;
  const double w = b.content.width() / b.page.width(), h = b.content.height() / b.page.height();
  return w >= .55 && w <= .97 && h >= .65 && h <= .97;
}
}  // namespace page_layout
