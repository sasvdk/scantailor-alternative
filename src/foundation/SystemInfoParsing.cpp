// SPDX-License-Identifier: GPL-3.0-or-later
#include "SystemInfoParsing.h"

#include <QSet>
#include <limits>

namespace {
// The value of "Name:   123 kB" in bytes, or 0 when the line is missing or malformed.
uint64_t kilobytesField(const QString& text, const QString& name) {
  const QString prefix = name + QLatin1Char(':');
  const QStringList lines = text.split(QLatin1Char('\n'));
  for (const QString& line : lines) {
    if (!line.startsWith(prefix)) {
      continue;
    }
    const QStringList words = line.mid(prefix.size()).simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.isEmpty()) {
      return 0;
    }
    bool ok = false;
    const uint64_t kilobytes = words.first().toULongLong(&ok);
    return ok ? kilobytes * 1024 : 0;
  }
  return 0;
}

uint64_t saturatingAdd(uint64_t left, uint64_t right) {
  const uint64_t largest = std::numeric_limits<uint64_t>::max();
  return left > largest - right ? largest : left + right;
}
}  // namespace

namespace sysinfo {
MemInfo parseMemInfo(const QString& text) {
  MemInfo info;
  info.totalBytes = kilobytesField(text, QStringLiteral("MemTotal"));
  info.availableBytes = kilobytesField(text, QStringLiteral("MemAvailable"));
  return info;
}

uint64_t parseProcessStatus(const QString& text) {
  return saturatingAdd(kilobytesField(text, QStringLiteral("RssAnon")), kilobytesField(text, QStringLiteral("VmSwap")));
}

uint64_t availableBytesFromPages(uint64_t pageSize,
                                 uint64_t freePages,
                                 uint64_t inactivePages,
                                 uint64_t purgeablePages,
                                 uint64_t speculativePages) {
  // macOS counts speculative pages inside free_count (vm_stat prints free minus speculative), so take them out
  // first to add them once.
  const uint64_t freeOnly = freePages > speculativePages ? freePages - speculativePages : 0;
  uint64_t pages = saturatingAdd(freeOnly, inactivePages);
  pages = saturatingAdd(pages, purgeablePages);
  pages = saturatingAdd(pages, speculativePages);
  if (pageSize != 0 && pages > std::numeric_limits<uint64_t>::max() / pageSize) {
    return std::numeric_limits<uint64_t>::max();
  }
  return pages * pageSize;
}

int countDistinctCoreLists(const QStringList& coreLists) {
  QSet<QString> distinct;
  for (const QString& list : coreLists) {
    const QString trimmed = list.trimmed();
    if (!trimmed.isEmpty()) {
      distinct.insert(trimmed);
    }
  }
  return static_cast<int>(distinct.size());
}
}  // namespace sysinfo
