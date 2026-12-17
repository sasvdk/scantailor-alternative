// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SCANTAILOR_CORE_PICTUREREADABILITY_H_
#define SCANTAILOR_CORE_PICTUREREADABILITY_H_

#include <QString>

/**
 * Whether a picture file can be read in full: a cover for a comic book, for example.
 *
 * A file can exist and still be damaged, cut short by a failed copy. A JPG that ends too early
 * still opens (the missing part shows gray), so a JPG must also reach its end. Other formats
 * must load. Reads the whole file; call it once per file and keep the answer.
 */
bool pictureReadable(const QString& path);

#endif  // SCANTAILOR_CORE_PICTUREREADABILITY_H_
