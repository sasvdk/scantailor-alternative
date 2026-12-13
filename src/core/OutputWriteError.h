// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_OUTPUTWRITEERROR_H_
#define SCANTAILOR_CORE_OUTPUTWRITEERROR_H_

#include <QString>
#include <QStringList>
#include <stdexcept>
#include <utility>

// Thrown when an output file could not be written. The worker reports it as a write failure, not as an
// unexpected error, so Project info can offer to open the output folder.
class OutputWriteError : public std::runtime_error {
 public:
  OutputWriteError(const QString& message, QStringList files)
      : std::runtime_error(message.toStdString()), m_files(std::move(files)) {}

  // The files that were not written, with native separators.
  const QStringList& files() const { return m_files; }

 private:
  QStringList m_files;
};

#endif
