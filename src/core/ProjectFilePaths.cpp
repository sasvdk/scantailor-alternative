// SPDX-License-Identifier: GPL-3.0-or-later
#include "ProjectFilePaths.h"

#include <QString>
#include <set>

#include "filters/output/Settings.h"

namespace {
// The Relink window keys its rows on the normalized spelling, so "a\b.png" and "a/b.png" are one entry.
void addOnce(std::vector<RelinkablePath>& paths,
             std::set<QString>& seen,
             const QString& path,
             const RelinkablePath::Type type) {
  if (path.isEmpty()) {
    return;
  }
  const RelinkablePath relinkable(path, type);
  if (seen.insert(relinkable.normalizedPath()).second) {
    paths.push_back(relinkable);
  }
}
}  // namespace

std::vector<RelinkablePath> otherRelinkablePaths(const output::Settings& outputSettings,
                                                 const comic::Settings& comicSettings) {
  std::vector<RelinkablePath> paths;
  std::set<QString> seen;
  for (const QString& background : outputSettings.backgroundFiles()) {
    addOnce(paths, seen, background, RelinkablePath::File);
  }
  for (const QString& cover : comicSettings.covers) {
    addOnce(paths, seen, cover, RelinkablePath::File);
  }
  addOnce(paths, seen, comicSettings.folder, RelinkablePath::Dir);
  return paths;
}
