// SPDX-License-Identifier: GPL-3.0-or-later
#include "BatchEndAlarm.h"

#include <QApplication>
#include <QProcess>

#include "AppLog.h"
#include "ApplicationSettings.h"

namespace batch_end_alarm {
QString defaultCommandLine() {
#if defined(Q_OS_MACOS)
  // Q_OS_UNIX is true on the Mac too, but there is no "play" or freedesktop sound there; afplay ships with macOS.
  return QString("afplay /System/Library/Sounds/Glass.aiff");
#elif defined(Q_OS_UNIX)
  return QString("play /usr/share/sounds/freedesktop/stereo/bell.oga");
#else
  return QString();
#endif
}

Command parse(const QString& commandLine) {
  Command command;
  QStringList words = QProcess::splitCommand(commandLine);
  if (words.isEmpty()) {
    return command;
  }
  command.program = words.takeFirst();
  command.arguments = words;
  return command;
}

void sound() {
  const QString commandLine = ApplicationSettings::getInstance().getExternalAlarmCommand(defaultCommandLine());
  if (commandLine.isEmpty()) {
    QApplication::beep();
    return;
  }
  const Command command = parse(commandLine);
  if (command.program.isEmpty()) {
    // A line of spaces: nothing to start, as it was when a shell received it.
    return;
  }
  if (!QProcess::startDetached(command.program, command.arguments)) {
    AppLog::write("warning", "could not start the batch end sound: " + command.program);
    QApplication::beep();
  }
}
}  // namespace batch_end_alarm
