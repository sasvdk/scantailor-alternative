// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "Utils.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextDocument>
#include <QThread>
#include <cmath>

#include "ApplicationSettings.h"

#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <stdio.h>
#endif

namespace core {
bool Utils::overwritingRename(const QString& from, const QString& to) {
#ifdef Q_OS_WIN
  return MoveFileExW((WCHAR*) from.utf16(), (WCHAR*) to.utf16(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
  return rename(QFile::encodeName(from).data(), QFile::encodeName(to).data()) == 0;
#endif
}

bool Utils::writeFileAtomically(const QString& filePath, const std::function<bool(QIODevice&)>& write) {
  // Writers may close their device (TIFFClose does); only commit() may end a QSaveFile.
  class SaveFile final : public QSaveFile {
   public:
    explicit SaveFile(const QString& path) : QSaveFile(path) {}
    void close() override {}
  };
  for (int attempt = 0;; ++attempt) {
    SaveFile file(filePath);
    // Never falls back to writing in place: a folder without room for the temporary
    // file fails the write, and the previous file stays whole.
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || !write(file)) {
      return false;  // The destructor removes the temporary file.
    }
    if (file.commit()) {
      return true;
    }
    // commit() reports a full disk or a failed flush as a write error, and the replace as
    // a rename error. Windows refuses the replace while another handle has the target open:
    // an image viewer, a virus scanner, or STA's own reader of an earlier version of the file.
    if (file.error() != QFileDevice::RenameError || attempt == 5) {
      return false;
    }
    QThread::msleep(50UL << attempt);  // 50 ms, then doubled: 1.55 s at most in all
  }
}

bool Utils::makePath(const QString& dirPath) {
  // While another thread is still creating the folder, Windows may briefly report it as
  // neither creatable nor present, so a failure is tried again a few times.
  for (int attempt = 0;; ++attempt) {
    if (QDir().mkpath(dirPath) || QFileInfo(dirPath).isDir()) {
      return true;
    }
    if (attempt == 4) {
      return false;
    }
    QThread::msleep(5UL << attempt);  // 5 ms, then doubled: 75 ms at most in all
  }
}

bool Utils::copyFileAtomically(const QString& sourcePath, const QString& targetPath) {
  QFile source(sourcePath);
  if (!source.open(QIODevice::ReadOnly)) {
    return false;  // Checked before the target is touched in any way.
  }
  return writeFileAtomically(targetPath, [&source](QIODevice& target) {
    source.seek(0);  // The whole write is repeated when only the final replace failed.
    while (!source.atEnd()) {
      const QByteArray chunk = source.read(1 << 20);
      if (chunk.isEmpty() || target.write(chunk) != chunk.size()) {
        return false;
      }
    }
    return source.error() == QFileDevice::NoError;
  });
}

QString Utils::richTextForLink(const QString& label, const QString& target) {
  return QString::fromLatin1(
             "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0//EN\""
             "\"http://www.w3.org/TR/REC-html40/strict.dtd\">"
             "<html><head><meta name=\"qrichtext\" content=\"1\" />"
             "</head><body><p style=\"margin-top:0px; margin-bottom:0px;"
             "margin-left:0px; margin-right:0px; -qt-block-indent:0;"
             "text-indent:0px;\"><a href=\"%1\">%2</a></p></body></html>")
      .arg(target.toHtmlEscaped(), label.toHtmlEscaped());
}

void Utils::maybeCreateCacheDir(const QString& outputDir) {
  QDir(outputDir).mkdir(QString::fromLatin1("cache"));

  // QDir::mkdir() returns false if the directory already exists,
  // so to prevent confusion this function return void.
}

bool Utils::canCreateOutputDir(const QString& outputDir) {
  const QFileInfo folder(outputDir);
  if (outputDir.isEmpty() || folder.exists()) {
    return false;
  }
  return folder.absoluteDir().exists();
}

bool Utils::maybeCreateOutputDir(const QString& outputDir) {
  if (canCreateOutputDir(outputDir)) {
    QDir().mkdir(outputDir);
  }
  return !outputDir.isEmpty() && QFileInfo(outputDir).isDir();
}

QString Utils::outputDirToThumbDir(const QString& outputDir) {
  return outputDir + QLatin1String("/cache/thumbs");
}

std::shared_ptr<ThumbnailPixmapCache> Utils::createThumbnailCache(const QString& outputDir) {
  const QSize maxPixmapSize = ApplicationSettings::getInstance().getThumbnailQuality();
  const QString thumbsCachePath(outputDirToThumbDir(outputDir));
  return std::make_shared<ThumbnailPixmapCache>(thumbsCachePath, maxPixmapSize, 40, 5);
}

QString Utils::qssConvertPxToEm(const QString& stylesheet, const double base, const int precision) {
  QString result = "";
  const QRegularExpression pxToEm(R"((\d+(\.\d+)?)px)");

  QRegularExpressionMatchIterator iter = pxToEm.globalMatch(stylesheet);
  int prevIndex = 0;
  while (iter.hasNext()) {
    QRegularExpressionMatch match = iter.next();
    result.append(stylesheet.mid(prevIndex, match.capturedStart() - prevIndex));

    double value = match.captured(1).toDouble();
    value /= base;
    result.append(QString::number(value, 'f', precision)).append("em");

    prevIndex = match.capturedEnd();
  }
  result.append(stylesheet.mid(prevIndex));
  return result;
}

QString Utils::formatFileSize(const qint64 bytes) {
  if (bytes < 0) {
    return QStringLiteral("?");
  }
  if (bytes == 0) {
    return QStringLiteral("0 KB");
  }
  const double kb = 1024.0;
  const double mb = kb * 1024;
  const double gb = mb * 1024;
  const double tb = gb * 1024;
  if (bytes >= tb) {
    return QString::number(bytes / tb, 'f', 2) + QStringLiteral(" TB");
  }
  if (bytes >= gb) {
    return QString::number(bytes / gb, 'f', 2) + QStringLiteral(" GB");
  }
  if (bytes >= mb) {
    // A decimal adds nothing to sizes of 100 MB and more.
    return QString::number(bytes / mb, 'f', bytes >= 100 * mb ? 0 : 1) + QStringLiteral(" MB");
  }
  return QString::number(qMax<qint64>(1, bytes / 1024)) + QStringLiteral(" KB");
}
}  // namespace core
