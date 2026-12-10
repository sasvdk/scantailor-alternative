// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "RecentProjects.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <algorithm>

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
  QSettings settings;
  std::list<QString> newList;

  const int size = settings.beginReadArray("project/recent");
  for (int i = 0; i < size; ++i) {
    settings.setArrayIndex(i);
    const QString path(normalizedPath(settings.value("path").toString()));
    // Lists written by earlier builds can hold one project under two spellings.
    if (path.isEmpty() || std::any_of(newList.begin(), newList.end(), [&](const QString& known) { return samePath(known, path); })) {
      continue;
    }
    newList.push_back(path);
  }
  settings.endArray();

  m_projectFiles.swap(newList);
}

void RecentProjects::write(const int maxItems) const {
  QSettings settings;
  // Drop the old entries first, so a shorter list leaves none behind.
  settings.remove("project/recent");
  settings.beginWriteArray("project/recent");
  int idx = 0;
  for (const QString& path : m_projectFiles) {
    if (idx >= maxItems) {
      break;
    }
    settings.setArrayIndex(idx);
    settings.setValue("path", path);
    ++idx;
  }
  settings.endArray();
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
