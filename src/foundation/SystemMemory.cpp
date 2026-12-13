// SPDX-License-Identifier: GPL-3.0-or-later
#include "SystemMemory.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QtGlobal>
#include <mutex>
#ifdef _WIN32
#include <windows.h>
// psapi.h after windows.h
#include <psapi.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#elif defined(__linux__)
#include <QFile>
#endif

#include "SystemInfoParsing.h"

namespace {
constexpr uint64_t kMiB = uint64_t(1) << 20;

#if defined(__linux__)
// The text of a /proc file. These files report size 0, so QFile::readAll reads until the end.
QString readProcFile(const char* path) {
  QFile file(QString::fromLatin1(path));
  if (!file.open(QIODevice::ReadOnly)) {
    return QString();
  }
  return QString::fromUtf8(file.readAll());
}
#endif

#if defined(__APPLE__)
uint64_t totalBytesMac() {
  uint64_t bytes = 0;
  size_t size = sizeof(bytes);
  if (sysctlbyname("hw.memsize", &bytes, &size, nullptr, 0) != 0) {
    return 0;
  }
  return bytes;
}

uint64_t availableBytesMac() {
  vm_size_t pageSize = 0;
  if (host_page_size(mach_host_self(), &pageSize) != KERN_SUCCESS) {
    return 0;
  }
  vm_statistics64_data_t statistics = {};
  mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
  if (host_statistics64(mach_host_self(), HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&statistics), &count)
      != KERN_SUCCESS) {
    return 0;
  }
  return sysinfo::availableBytesFromPages(pageSize, statistics.free_count, statistics.inactive_count,
                                          statistics.purgeable_count, statistics.speculative_count);
}
#endif

// Memory this process holds that no other process can use.
uint64_t privateBytesOfThisProcess() {
#ifdef _WIN32
  PROCESS_MEMORY_COUNTERS_EX counters = {};
  counters.cb = sizeof(counters);
  if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                           sizeof(counters))) {
    return counters.PrivateUsage;
  }
#elif defined(__linux__)
  return sysinfo::parseProcessStatus(readProcFile("/proc/self/status"));
#elif defined(__APPLE__)
  // phys_footprint is the number Activity Monitor shows as "Memory".
  task_vm_info_data_t info = {};
  mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
  if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS) {
    return info.phys_footprint;
  }
#endif
  return 0;
}

SystemMemory readReal() {
  SystemMemory memory;
#ifdef _WIN32
  MEMORYSTATUSEX status;
  status.dwLength = sizeof(status);
  if (GlobalMemoryStatusEx(&status)) {
    memory.totalBytes = status.ullTotalPhys;
    memory.availableBytes = status.ullAvailPhys;
  }
#elif defined(__linux__)
  const sysinfo::MemInfo info = sysinfo::parseMemInfo(readProcFile("/proc/meminfo"));
  memory.totalBytes = info.totalBytes;
  memory.availableBytes = info.availableBytes;
#elif defined(__APPLE__)
  memory.totalBytes = totalBytesMac();
  memory.availableBytes = availableBytesMac();
#endif
  memory.processBytes = privateBytesOfThisProcess();
  return memory;
}

bool parseSimulation(uint64_t& totalMb, uint64_t& availableMb) {
  const QString text = QString::fromLocal8Bit(qgetenv("STA_SIMULATE_MEMORY_MB"));
  const QStringList parts = text.split(',');
  if (parts.size() != 2) {
    return false;
  }
  bool totalOk = false;
  bool availableOk = false;
  totalMb = parts[0].trimmed().toULongLong(&totalOk);
  availableMb = parts[1].trimmed().toULongLong(&availableOk);
  return totalOk && availableOk && totalMb > 0;
}

SystemMemory readSimulated(uint64_t totalMb, uint64_t availableMb) {
  // The baseline is taken at the first read, so memory used before the batch does not count as growth.
  static std::once_flag baselineTaken;
  static uint64_t baselineBytes = 0;
  std::call_once(baselineTaken, [] { baselineBytes = privateBytesOfThisProcess(); });
  const uint64_t nowBytes = privateBytesOfThisProcess();
  const uint64_t growth = nowBytes > baselineBytes ? nowBytes - baselineBytes : 0;
  SystemMemory memory;
  memory.totalBytes = totalMb * kMiB;
  const uint64_t availableBytes = availableMb * kMiB;
  memory.availableBytes = availableBytes > growth ? availableBytes - growth : 0;
  memory.processBytes = nowBytes;
  return memory;
}
}  // namespace

SystemMemory SystemMemory::read() {
  uint64_t totalMb = 0;
  uint64_t availableMb = 0;
  if (qEnvironmentVariableIsSet("STA_SIMULATE_MEMORY_MB") && parseSimulation(totalMb, availableMb)) {
    return readSimulated(totalMb, availableMb);
  }
  return readReal();
}
