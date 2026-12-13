// SPDX-License-Identifier: GPL-3.0-or-later
#include "SkippedRecords.h"

#include <QStringList>

int SkippedRecords::total() const {
  int sum = 0;
  for (const int count : m_counts) {
    sum += count;
  }
  return sum;
}

QString SkippedRecords::logText() const {
  struct KindName {
    Kind kind;
    const char* singular;
    const char* plural;
  };
  static const KindName names[] = {
      {Directory, "directory record", "directory records"},
      {File, "file record", "file records"},
      {Image, "image record", "image records"},
      {Page, "page record", "page records"},
      {MissingSection, "missing section", "missing sections"},
  };
  QStringList parts;
  for (const KindName& name : names) {
    const int count = this->count(name.kind);
    if (count > 0) {
      parts << QStringLiteral("%1 %2").arg(count).arg(QLatin1String(count == 1 ? name.singular : name.plural));
    }
  }
  return parts.join(QStringLiteral(", "));
}
