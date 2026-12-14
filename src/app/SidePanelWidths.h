// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_SIDEPANELWIDTHS_H_
#define SCANTAILOR_APP_SIDEPANELWIDTHS_H_

namespace side_panels {
// Widths of the two side panels, in pixels. Zero means "none remembered".
struct Widths {
  int filters = 0;
  int thumbnails = 0;
};

// The remembered widths to restore in a window \p windowWidth pixels wide. Widths remembered on a big monitor
// left a laptop's page area a sliver, so together the panels take at most two thirds of the window; when they
// would take more, both shrink in proportion.
Widths fitToWindow(Widths remembered, int windowWidth);
}  // namespace side_panels

#endif  // SCANTAILOR_APP_SIDEPANELWIDTHS_H_
