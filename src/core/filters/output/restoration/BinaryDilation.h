// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SCANTAILOR_OUTPUT_BINARYDILATION_H_
#define SCANTAILOR_OUTPUT_BINARYDILATION_H_

#include <opencv2/core.hpp>

namespace restoration {

/**
 * The same result as cv::dilate(mask, result, cv::getStructuringElement(cv::MORPH_ELLIPSE,
 * {2 * radius + 1, 2 * radius + 1})), bit for bit, for a mask of only 0 and 255.
 *
 * OpenCV tests every kernel pixel for every image pixel: about 4 s for a 300 dpi page with a
 * 61-pixel ellipse on one thread, a minute at 600 dpi. Each row of OpenCV's ellipse is one centered
 * run, so the dilation is the OR, over the kernel rows, of the mask's runs widened by that row's
 * half-width: a few milliseconds. The kernel is read from OpenCV, so the shape always matches the
 * linked version. Any other mask, a view into a larger image (cv::dilate reads the pixels around
 * it), or a kernel row that is not one centered run goes to cv::dilate.
 */
cv::Mat dilateBinaryEllipse(const cv::Mat& mask, int radius);

// Whether dilateBinaryEllipse takes the run-based way for this mask and radius, not cv::dilate.
// The same decision the dilation makes: checks use it, since both ways give the same bits.
bool dilatesBinaryEllipseByRuns(const cv::Mat& mask, int radius);

}  // namespace restoration

#endif  // SCANTAILOR_OUTPUT_BINARYDILATION_H_
