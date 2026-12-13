// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QString>
#include <QStringList>
#include <cstdint>

// Plain functions behind SystemMemory and CpuInfo on Linux and macOS. They only turn text or counters into numbers,
// so they are compiled and tested on every platform; the calls that fetch the text or counters are in the callers.
namespace sysinfo {
struct MemInfo {
  uint64_t totalBytes = 0;
  uint64_t availableBytes = 0;
};

// The text of /proc/meminfo ("MemTotal:  16314224 kB"). A missing field gives 0.
MemInfo parseMemInfo(const QString& text);

// The text of /proc/self/status. RssAnon (memory only this process uses) plus VmSwap (its part that was swapped out)
// is the closest match to what Windows calls PrivateUsage. A missing field counts as 0.
uint64_t parseProcessStatus(const QString& text);

// macOS: free, inactive, purgeable and speculative pages can be reused at once; times the page size. The free count
// is the one macOS reports, which already includes the speculative pages. Saturates instead of wrapping around.
uint64_t availableBytesFromPages(uint64_t pageSize,
                                 uint64_t freePages,
                                 uint64_t inactivePages,
                                 uint64_t purgeablePages,
                                 uint64_t speculativePages);

// Linux: the contents of the topology/core_cpus_list (or thread_siblings_list) file of each logical processor, e.g.
// "0,4" or "0-1". Logical processors that share a core have the same list, so the number of distinct lists is the
// number of physical cores. Empty entries are ignored; no entry at all gives 0 (unknown).
int countDistinctCoreLists(const QStringList& coreLists);
}  // namespace sysinfo
