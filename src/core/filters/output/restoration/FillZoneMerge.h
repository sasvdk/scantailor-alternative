// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QString>
class ZoneSet;
namespace output {
// Outcome of merging fill zones into a source scan. Nothing here shows a message: the caller
// decides how the user hears about it.
struct FillZoneMergeResult {
  bool success = false;
  QString writtenPath;  // The source file that now holds the merged pixels; empty on failure.
  QString backupPath;   // Byte-for-byte copy of the file before the merge; empty if none was made.
  QString error;        // Why the merge failed; empty on success.
};

// Paints the zones (in source-image coordinates) into the source file and keeps the original
// bytes in a new backup file beside it. The source is replaced atomically, so a failed merge
// leaves it as it was. originalDpmX and originalDpmY, when above zero, are the resolution the
// zones were drawn for; the file keeps its own stored resolution.
FillZoneMergeResult mergeFillZonesIntoSource(const QString& path,
                                             const ZoneSet& zones,
                                             int originalDpmX = 0,
                                             int originalDpmY = 0);
}  // namespace output
