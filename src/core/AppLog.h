// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_APPLOG_H_
#define SCANTAILOR_CORE_APPLOG_H_

#include <QString>

/**
 * \brief A small log file on the user's machine (1.0.100).
 *
 * It records which build ran and what went wrong: Qt warnings and errors, page processing
 * errors, failed saves, and the address of a crash. A user who reports a problem can send it.
 * The file is kept small: when it passes the size limit it becomes the ".1" file and a new
 * one is begun, so at most two files exist.
 */
class AppLog {
 public:
  /**
   * \brief Begins logging into \p folder, which is created when missing.
   *
   * Installs the Qt message handler (warnings and worse are logged; the previous handler
   * still runs) and, on Windows, a filter that notes a crash. Calling it again moves the log.
   */
  static void start(const QString& folder);

  /** \brief The path of the current log file; empty before start(). */
  static QString filePath();

  /**
   * \brief Appends one line with a time stamp. Safe to call from any thread, and before
   *        start() (the line is dropped then).
   *
   * \param kind A short word such as "info", "warning" or "error".
   */
  static void write(const QString& kind, const QString& text);

  /** \brief The size at which the file is put aside; 1 MiB unless changed (for checks). */
  static void setMaxBytes(qint64 bytes);
};

#endif  // SCANTAILOR_CORE_APPLOG_H_
