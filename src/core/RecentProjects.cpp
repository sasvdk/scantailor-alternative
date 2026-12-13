// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "RecentProjects.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <algorithm>

#include "ApplicationSettings.h"

namespace {
// One spelling per project file: opening a project by double-click or drag and drop gives
// "D:\Scans\x.ScanTailor", opening it in STA gives "D:/Scans/x.ScanTailor"; both are one project.
QString normalizedPath(const QString& path) {
  if (path.isEmpty()) {
    return path;
  }
  return QDir::cleanPath(QFileInfo(QDir::fromNativeSeparators(path)).absoluteFilePath());
}

bool samePath(const QString& a, const QString& b) {
#ifdef Q_OS_WIN
  return normalizedPath(a).compare(normalizedPath(b), Qt::CaseInsensitive) == 0;
#else
  return normalizedPath(a) == normalizedPath(b);
#endif
}
}  // namespace

void RecentProjects::read() {
  std::list<QString> newList;

  for (const QString& storedPath : ApplicationSettings::getInstance().getRecentProjectPaths()) {
    const QString path(normalizedPath(storedPath));
    // Lists written by earlier builds can hold one project under two spellings.
    if (path.isEmpty()
        || std::any_of(newList.begin(), newList.end(), [&](const QString& known) { return samePath(known, path); })) {
      continue;
    }
    newList.push_back(path);
  }

  m_projectFiles.swap(newList);
}

void RecentProjects::write(const int maxItems) const {
  QStringList paths;
  for (const QString& path : m_projectFiles) {
    if (paths.size() >= maxItems) {
      break;
    }
    paths.push_back(path);
  }
  ApplicationSettings::getInstance().setRecentProjectPaths(paths);
}

bool RecentProjects::validate() {
  bool allOk = true;

  auto it(m_projectFiles.begin());
  const auto end(m_projectFiles.end());
  while (it != end) {
    if (QFile::exists(*it)) {
      ++it;
    } else {
      m_projectFiles.erase(it++);
      allOk = false;
    }
  }
  return allOk;
}

void RecentProjects::setMostRecent(const QString& filePath) {
  const QString path = normalizedPath(filePath);
  m_projectFiles.remove_if([&](const QString& known) { return samePath(known, path); });
  m_projectFiles.push_front(path);
}
