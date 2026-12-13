#include "ShowInExplorer.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QUrl>

namespace explorer {
namespace {
std::function<void(const QString&, const QString&)>& hook() {
  static std::function<void(const QString&, const QString&)> h;
  return h;
}

void openFolder(const QString& folder) {
  const QUrl url = QUrl::fromLocalFile(folder);
  if (hook()) {
    hook()(QString(), url.toString());
    return;
  }
  QDesktopServices::openUrl(url);
}
}  // namespace

QString selectArguments(const QString& path) {
  return QStringLiteral("/select,\"%1\"").arg(QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath()));
}

FileManager fileManager() {
#if defined(Q_OS_MACOS)
  return FileManager::Finder;
#elif defined(Q_OS_WIN)
  return FileManager::Explorer;
#else
  return FileManager::Generic;
#endif
}

QStringList finderRevealArguments(const QString& path) {
  return {QStringLiteral("-R"), QFileInfo(path).absoluteFilePath()};
}

void show(const QString& path) {
  if (path.isEmpty())
    return;
  const QFileInfo info(path);
  if (info.isDir()) {
    openFolder(info.absoluteFilePath());
    return;
  }
  if (info.isFile()) {
#ifdef Q_OS_WIN
    const QString program = QStringLiteral("explorer.exe");
    const QString arguments = selectArguments(path);
    if (hook()) {
      hook()(program, arguments);
      return;
    }
    QProcess process;
    process.setProgram(program);
    process.setNativeArguments(arguments);
    if (process.startDetached())
      return;
#elif defined(Q_OS_MACOS)
    const QString program = QStringLiteral("open");
    const QStringList arguments = finderRevealArguments(path);
    if (hook()) {
      hook()(program, arguments.join(QLatin1Char(' ')));
      return;
    }
    if (QProcess::startDetached(program, arguments))
      return;
#endif
    openFolder(info.absolutePath());
    return;
  }
  QDir dir = info.absoluteDir();
  while (!dir.exists() && dir.cdUp()) {
  }
  openFolder(dir.absolutePath());
}

bool isSelectLaunch(const QString& program, const QString& arguments, const QString& path) {
  switch (fileManager()) {
    case FileManager::Explorer:
      return program == QLatin1String("explorer.exe") && arguments == selectArguments(path);
    case FileManager::Finder:
      return program == QLatin1String("open") && arguments == finderRevealArguments(path).join(QLatin1Char(' '));
    case FileManager::Generic:
      break;
  }
  // The folder is opened; the file cannot be selected.
  return program.isEmpty() && arguments == QUrl::fromLocalFile(QFileInfo(path).absolutePath()).toString();
}

void setLaunchHookForChecks(std::function<void(const QString& program, const QString& arguments)> h) {
  hook() = std::move(h);
}
}  // namespace explorer
