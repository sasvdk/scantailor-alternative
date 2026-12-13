// SPDX-License-Identifier: GPL-3.0-or-later
#include "PartialProjectGuard.h"

#include <QDir>
#include <QFileInfo>

namespace {
Qt::CaseSensitivity pathCaseSensitivity() {
#ifdef Q_OS_WIN
  return Qt::CaseInsensitive;
#else
  return Qt::CaseSensitive;
#endif
}

QString comparablePath(const QString& path) {
  return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}
}  // namespace

void PartialProjectGuard::protect(const QString& projectFile, const int skippedRecords) {
  if (skippedRecords <= 0 || projectFile.isEmpty()) {
    release();
    return;
  }
  m_projectFile = comparablePath(projectFile);
  m_skippedRecords = skippedRecords;
}

void PartialProjectGuard::release() {
  m_projectFile.clear();
  m_skippedRecords = 0;
}

bool PartialProjectGuard::protects(const QString& path) const {
  if (!active() || path.isEmpty()) {
    return false;
  }
  return comparablePath(path).compare(m_projectFile, pathCaseSensitivity()) == 0;
}
