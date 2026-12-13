// SPDX-License-Identifier: GPL-3.0-or-later
#include "OutputCleanup.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include "OutputFileParams.h"

namespace output {
namespace cleanup {
namespace {
// The folders STA makes below <output>/cache, apart from "thumbs". Older builds made the
// last three.
bool isEditingCacheFolder(const QString& name) {
  static const QStringList exact{QStringLiteral("fill-edit"), QStringLiteral("paper-base"), QStringLiteral("speckles"),
                                 QStringLiteral("predespeckle"), QStringLiteral("automask")};
  return exact.contains(name) || name.startsWith(QStringLiteral("tone-base"));
}

bool holdsOnlyFiles(const QDir& folder) {
  return folder.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System).isEmpty();
}
}  // namespace

QStringList clearEditingCache(const QString& outputDir) {
  QStringList leftAlone;
  const QDir cache(QDir(outputDir).filePath(QStringLiteral("cache")));
  for (const QString& name : cache.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
    if (name == QLatin1String("thumbs")) {
      continue;
    }
    QDir folder(cache.filePath(name));
    if (!isEditingCacheFolder(name) || !holdsOnlyFiles(folder) || !folder.removeRecursively()) {
      leftAlone << name;
    }
  }
  return leftAlone;
}

bool removeOwnOutputFile(const QString& filePath, const OutputFileParams* recorded) {
  const QFileInfo file(filePath);
  if (!file.exists()) {
    return true;
  }
  if (!recorded || !file.isFile() || !recorded->matches(OutputFileParams(file))) {
    return false;  // Not what STA wrote, or changed since: it is not ours to delete.
  }
  return QFile::remove(filePath);
}
}  // namespace cleanup
}  // namespace output
