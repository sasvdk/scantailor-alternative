// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_IMAGEALLOCATIONLIMIT_H_
#define SCANTAILOR_CORE_IMAGEALLOCATIONLIMIT_H_

namespace core {
/**
 * \brief The largest decoded image, in megabytes, that Qt's image readers may allocate.
 *
 * Qt's own limit (256 MB in Qt 6.8, 128 MB before) refuses a color A3 page at 600 dpi
 * (322 MB). A fixed limit rather than none, so that a damaged or absurd file cannot ask a
 * PC with 8 GB for all of its memory.
 */
constexpr int kImageAllocationLimitMb = 2048;

/**
 * \brief Lets JPEG, PNG and the other formats read through Qt decode large scans.
 *
 * Call once at startup, in the application and in every command-line tool that reads
 * scans. The limit is Qt's process-wide one, so it covers every QImageReader. When the
 * user has set QT_IMAGEIO_MAXALLOC, that choice is left alone. TIFF files are not
 * affected: they have their own reader.
 */
void raiseImageAllocationLimit();
}  // namespace core

#endif  // SCANTAILOR_CORE_IMAGEALLOCATIONLIMIT_H_
