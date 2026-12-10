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

void show(const QString& path) {
  if (path.isEmpty()) return;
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
    if (process.startDetached()) return;
#endif
    openFolder(info.absolutePath());
    return;
  }
  QDir dir = info.absoluteDir();
  while (!dir.exists() && dir.cdUp()) {
  }
  openFolder(dir.absolutePath());
}

void setLaunchHookForChecks(std::function<void(const QString& program, const QString& arguments)> h) {
  hook() = std::move(h);
}
}  // namespace explorer
