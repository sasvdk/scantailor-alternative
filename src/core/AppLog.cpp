// SPDX-License-Identifier: GPL-3.0-or-later
#include "AppLog.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QtGlobal>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
struct State {
  QMutex mutex;
  QString path;
  qint64 maxBytes = 1024 * 1024;
  QtMessageHandler previousHandler = nullptr;
  bool handlersInstalled = false;
};

State& state() {
  static State instance;
  return instance;
}

QString asideName(const QString& path) {
  const QFileInfo info(path);
  return info.dir().filePath(info.completeBaseName() + QStringLiteral(".1.") + info.suffix());
}

// Called with the mutex held.
void appendLine(State& log, const QString& kind, const QString& text) {
  if (log.path.isEmpty()) {
    return;
  }
  if (QFileInfo(log.path).size() >= log.maxBytes) {
    const QString aside = asideName(log.path);
    QFile::remove(aside);
    QFile::rename(log.path, aside);
  }
  QFile file(log.path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Append)) {
    return;  // A log that cannot be written must never stop the program.
  }
  QString line = text;
  line.replace(QLatin1Char('\r'), QLatin1Char(' ')).replace(QLatin1Char('\n'), QStringLiteral(" | "));
  const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));
  file.write((stamp + QLatin1Char(' ') + kind + QStringLiteral(": ") + line + QLatin1Char('\n')).toUtf8());
}

void messageHandler(const QtMsgType type, const QMessageLogContext& context, const QString& message) {
  State& log = state();
  if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg) {
    const char* kind = type == QtWarningMsg ? "warning" : (type == QtCriticalMsg ? "error" : "fatal");
    AppLog::write(QLatin1String(kind), QStringLiteral("Qt: ") + message);
  }
  if (log.previousHandler) {
    log.previousHandler(type, context, message);
  }
}

#ifdef Q_OS_WIN
// Notes where the program crashed, as an offset into its own module, then lets Windows go on
// as before. Best effort: the process is already in trouble here.
LONG WINAPI crashFilter(EXCEPTION_POINTERS* info) {
  static LONG entered = 0;
  if (InterlockedExchange(&entered, 1) == 0 && info && info->ExceptionRecord) {
    const auto address = reinterpret_cast<quintptr>(info->ExceptionRecord->ExceptionAddress);
    const auto base = reinterpret_cast<quintptr>(GetModuleHandleW(nullptr));
    AppLog::write(QStringLiteral("crash"),
                  QStringLiteral("exception 0x%1 at address 0x%2 (program base 0x%3, offset 0x%4)")
                      .arg(quint32(info->ExceptionRecord->ExceptionCode), 8, 16, QLatin1Char('0'))
                      .arg(address, 0, 16)
                      .arg(base, 0, 16)
                      .arg(address - base, 0, 16));
  }
  return EXCEPTION_CONTINUE_SEARCH;
}
#endif
}  // namespace

void AppLog::start(const QString& folder) {
  State& log = state();
  {
    const QMutexLocker locker(&log.mutex);
    QDir().mkpath(folder);
    log.path = QDir(folder).filePath(QStringLiteral("ScanTailor-Alternative.log"));
    if (!log.handlersInstalled) {
      log.handlersInstalled = true;
      log.previousHandler = qInstallMessageHandler(messageHandler);
#ifdef Q_OS_WIN
      SetUnhandledExceptionFilter(crashFilter);
#endif
    }
  }
}

QString AppLog::filePath() {
  State& log = state();
  const QMutexLocker locker(&log.mutex);
  return log.path;
}

void AppLog::write(const QString& kind, const QString& text) {
  State& log = state();
  const QMutexLocker locker(&log.mutex);
  appendLine(log, kind, text);
}

void AppLog::setMaxBytes(const qint64 bytes) {
  State& log = state();
  const QMutexLocker locker(&log.mutex);
  log.maxBytes = bytes;
}
