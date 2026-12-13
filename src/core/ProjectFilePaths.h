// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_PROJECTFILEPATHS_H_
#define SCANTAILOR_CORE_PROJECTFILEPATHS_H_

#include <vector>

#include "ComicBook.h"
#include "RelinkablePath.h"

namespace output {
class Settings;
}

// The files and folders a project points to besides its scans and its output folder: the paper backgrounds and the
// comic book's cover files and folder. The Relink window lists them so a user whose files moved can point STA to
// the new place. Each path appears once, however many pages use it; paths that are not set are left out.
std::vector<RelinkablePath> otherRelinkablePaths(const output::Settings& outputSettings,
                                                 const comic::Settings& comicSettings);

#endif
