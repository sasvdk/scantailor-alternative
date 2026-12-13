// Use of this source code is governed by the GNU GPLv3 license in LICENSE.
#include "SourceImageOpener.h"
#include <QFileInfo>
#include <QDir>
#include <QSet>
#include <QProcess>
#include <QDesktopServices>
namespace source_images {
bool openImage(const QUrl& file,
               const QString& editor,
               const std::function<bool(const QString&, const QStringList&)>& launch,
               const std::function<bool(const QUrl&)>& associated) {
  if (editor.trimmed().isEmpty())
    return associated ? associated(file) : QDesktopServices::openUrl(file);
  if (!file.isLocalFile())
    return false;
  const QStringList args{QDir::toNativeSeparators(file.toLocalFile())};
  return launch ? launch(editor, args) : QProcess::startDetached(editor, args);
}

Selection collect(const PageSequence& order, const std::set<PageId>& selected) {
  Selection result;
  QSet<QString> seen;
  auto append = [&](const PageId& page) {
    const QFileInfo info(page.imageId().filePath());
    QString path = info.canonicalFilePath();
    if (path.isEmpty())
      path = info.absoluteFilePath();
    QString key = path;
#ifdef Q_OS_WIN
    key = key.toCaseFolded();
#endif
    if (seen.contains(key))
      return;
    seen.insert(key);
    (info.isFile() ? result.files : result.missing).append(path);
  };
  for (const auto& page : order)
    if (selected.count(page.id()))
      append(page.id());
  // Include any selected entries temporarily hidden by a thumbnail filter.
  for (const auto& page : selected)
    append(page);
  return result;
}
Result dispatch(const QStringList& files,
                const std::function<bool(int)>& confirm,
                const std::function<bool(const QUrl&)>& open) {
  Result result;
  if (files.size() > 10 && !confirm(files.size())) {
    result.cancelled = true;
    return result;
  }
  for (const auto& path : files)
    if (!open(QUrl::fromLocalFile(path)))
      result.failed.append(path);
  return result;
}
}  // namespace source_images
