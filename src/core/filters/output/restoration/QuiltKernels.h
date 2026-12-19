// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SCANTAILOR_OUTPUT_QUILTKERNELS_H_
#define SCANTAILOR_OUTPUT_QUILTKERNELS_H_

#include <QImage>
#include <functional>
#include <opencv2/core.hpp>
#include <vector>

namespace output {

// The pixel loops of the textured fill, apart from the widgets and the zone logic, so that a check can
// compare them with the straightforward versions they replaced.

// Whether the composite reads this quilt pixel: inside the zone, or within the feather band just outside it.
// The tone correction uses the same test, so it never touches a pixel that is not read.
inline bool quiltPixelIsRead(bool covered, float distance, int feather) {
  return covered || (feather && distance < feather);
}

// Writes one patch of `sample` (its top left at sx, sy; mirrored by `flip`: bit 0 horizontally, bit 1
// vertically) into the quilt at x, y, size w x h. Only a narrow strip across each minimum-error seam
// (`left` per row, `top` per column; used when x or y is not zero) is blended with what the neighbors wrote.
// Everywhere else the patch pixel is copied, which is what the blend gives when its weight is 1.
void blendQuiltPatch(cv::Mat& quilt,
                     int x,
                     int y,
                     int w,
                     int h,
                     const cv::Mat& sample,
                     int sx,
                     int sy,
                     int patch,
                     int overlap,
                     int flip,
                     const std::vector<int>& left,
                     const std::vector<int>& top);

// Adds the low-frequency tone correction (a small three-channel float field, interpolated bilinearly
// over the quilt) to the quilt pixels the composite reads. `covered` is the zone mask and `distance` the
// distance to it, both the size of the quilt.
void applyQuiltTone(cv::Mat& quilt,
                    const cv::Mat& correction,
                    const cv::Mat& covered,
                    const cv::Mat& distance,
                    int feather,
                    const std::function<void()>& cancel);

// Writes the quilt into the page: fully inside the zone, feathered by distance just outside it.
void compositeQuilt(QImage& canvas,
                    const QRect& bounds,
                    const cv::Mat& covered,
                    const cv::Mat& distance,
                    const cv::Mat& quilt,
                    int feather,
                    const std::function<void()>& cancel);

}  // namespace output

#endif  // SCANTAILOR_OUTPUT_QUILTKERNELS_H_
