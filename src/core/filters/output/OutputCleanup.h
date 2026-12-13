// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_OUTPUT_OUTPUTCLEANUP_H_
#define SCANTAILOR_OUTPUT_OUTPUTCLEANUP_H_

#include <QString>
#include <QStringList>

namespace output {
class OutputFileParams;

/**
 * \brief Deleting files in the output folder, limited to what STA itself made (1.0.100).
 *
 * The output folder is named by the project file, so a project from someone else, or one that
 * was moved, can point at a folder that holds other things. These functions delete only what
 * is recognizably STA's own.
 */
namespace cleanup {
/**
 * \brief Removes the editing caches below \p outputDir/cache. Thumbnails stay.
 *
 * Only the cache folders STA creates are removed, and only when they hold nothing but files.
 * \return The cache subfolders that were left alone, by name.
 */
QStringList clearEditingCache(const QString& outputDir);

/**
 * \brief Deletes an output file only if it is still the file STA wrote for the page.
 *
 * \param recorded The size and date STA recorded when it wrote the file, or null if it has no record.
 * \return True if the file is gone afterwards or was not there; false if it was left alone.
 */
bool removeOwnOutputFile(const QString& filePath, const OutputFileParams* recorded);
}  // namespace cleanup
}  // namespace output

#endif  // SCANTAILOR_OUTPUT_OUTPUTCLEANUP_H_
