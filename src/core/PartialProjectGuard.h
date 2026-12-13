// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_PARTIALPROJECTGUARD_H_
#define SCANTAILOR_CORE_PARTIALPROJECTGUARD_H_

#include <QString>

// Protects the file of a project that was opened with skipped records. Saving such a project writes
// only what was read, so the damaged records are gone from the file for good. Until the user has
// confirmed that, nothing writes to the file on its own (autosave), and the first Save to the same
// path asks. Saving to another path is a plain Save As and needs no question.
class PartialProjectGuard {
 public:
  // The project in projectFile was opened with skippedRecords records left out; 0 clears the guard.
  void protect(const QString& projectFile, int skippedRecords);

  // The user chose to overwrite the file: it is a normal project file from now on.
  void release();

  bool active() const { return !m_projectFile.isEmpty(); }

  int skippedRecords() const { return m_skippedRecords; }

  // Whether a write to path would replace the protected file.
  bool protects(const QString& path) const;

  bool blocksAutosave(const QString& projectFile) const { return protects(projectFile); }

  bool needsOverwriteConfirmation(const QString& saveTarget) const { return protects(saveTarget); }

 private:
  QString m_projectFile;
  int m_skippedRecords = 0;
};

#endif  // SCANTAILOR_CORE_PARTIALPROJECTGUARD_H_
