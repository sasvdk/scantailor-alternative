// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_BATCHENDALARM_H_
#define SCANTAILOR_APP_BATCHENDALARM_H_

#include <QString>
#include <QStringList>

namespace batch_end_alarm {
struct Command {
  QString program;
  QStringList arguments;
};

// The command used when the setting is absent: the freedesktop bell through "play" on Unix,
// none elsewhere.
QString defaultCommandLine();

// Splits a command line as QProcess::splitCommand does: spaces separate words, double quotes
// group them. No shell runs, so ; | & $ and redirections are plain characters.
Command parse(const QString& commandLine);

// The end of a batch: the command from main_window/external_alarm_cmd, started detached without
// a shell, or the system beep when the setting is empty or the program cannot be started.
void sound();
}  // namespace batch_end_alarm

#endif  // SCANTAILOR_APP_BATCHENDALARM_H_
