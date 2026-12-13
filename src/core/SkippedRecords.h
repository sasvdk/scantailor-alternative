// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_SKIPPEDRECORDS_H_
#define SCANTAILOR_CORE_SKIPPEDRECORDS_H_

#include <QString>
#include <array>

// What ProjectReader had to leave out of a project file because a record was damaged or pointed to
// a record that does not exist. Records that an older STA build never wrote (optional elements) are
// not skipped records.
class SkippedRecords {
 public:
  enum Kind { Directory, File, Image, Page, MissingSection, KindCount };

  void note(Kind kind) { ++m_counts[static_cast<size_t>(kind)]; }

  int count(Kind kind) const { return m_counts[static_cast<size_t>(kind)]; }

  int total() const;

  bool any() const { return total() > 0; }

  // One English line for the log: "1 image, 2 pages". Empty when nothing was skipped.
  QString logText() const;

 private:
  std::array<int, KindCount> m_counts{};
};

#endif  // SCANTAILOR_CORE_SKIPPEDRECORDS_H_
