// SPDX-License-Identifier: GPL-3.0-or-later
#include "CpuInfo.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QThread>
#include <QtGlobal>
#include <algorithm>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <sys/sysctl.h>
#include <sys/types.h>
#elif defined(__linux__)
#include <QDir>
#include <QFile>
#endif

#include "SystemInfoParsing.h"

namespace {
#if defined(__linux__)
// The first line of a sysfs file, or an empty text when the file does not exist.
QString firstLineOf(const QString& path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return QString();
  }
  return QString::fromUtf8(file.readLine()).trimmed();
}

// sysfs lists the logical processors that share a core; core_cpus_list is the current name, thread_siblings_list
// the older one. /proc/cpuinfo would need the (physical id, core id) pairs, which some ARM kernels leave out.
int countPhysicalCoresLinux() {
  const QDir cpuDir(QStringLiteral("/sys/devices/system/cpu"));
  QStringList coreLists;
  const QStringList cpuNames = cpuDir.entryList({QStringLiteral("cpu[0-9]*")}, QDir::Dirs | QDir::NoDotAndDotDot);
  for (const QString& cpuName : cpuNames) {
    const QString topology = cpuDir.filePath(cpuName) + QStringLiteral("/topology/");
    QString coreList = firstLineOf(topology + QStringLiteral("core_cpus_list"));
    if (coreList.isEmpty()) {
      coreList = firstLineOf(topology + QStringLiteral("thread_siblings_list"));
    }
    coreLists << coreList;
  }
  return sysinfo::countDistinctCoreLists(coreLists);
}
#endif

#if defined(__APPLE__)
int countPhysicalCoresMac() {
  int cores = 0;
  size_t size = sizeof(cores);
  if (sysctlbyname("hw.physicalcpu", &cores, &size, nullptr, 0) != 0) {
    return 0;
  }
  return cores;
}
#endif

int countPhysicalCores() {
#ifdef _WIN32
  DWORD bytes = 0;
  GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &bytes);
  if (bytes == 0) {
    return 0;
  }
  std::vector<char> buffer(bytes);
  auto* first = reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data());
  if (!GetLogicalProcessorInformationEx(RelationProcessorCore, first, &bytes)) {
    return 0;
  }
  int cores = 0;
  for (DWORD offset = 0; offset < bytes;) {
    const auto* entry = reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data() + offset);
    ++cores;
    offset += entry->Size;
  }
  return cores;
#elif defined(__linux__)
  return countPhysicalCoresLinux();
#elif defined(__APPLE__)
  return countPhysicalCoresMac();
#else
  return 0;
#endif
}

CpuInfo readReal() {
  CpuInfo info;
  info.logicalThreads = std::max(1, QThread::idealThreadCount());
  // Without the core count, every thread counts as a core: the larger number errs on the side of speed.
  const int cores = countPhysicalCores();
  info.physicalCores = cores > 0 ? std::min(cores, info.logicalThreads) : info.logicalThreads;
  return info;
}

bool parseSimulation(CpuInfo& info) {
  const QStringList parts = QString::fromLocal8Bit(qgetenv("STA_SIMULATE_CPU")).split(',');
  if (parts.size() != 2) {
    return false;
  }
  bool coresOk = false;
  bool threadsOk = false;
  const int cores = parts[0].trimmed().toInt(&coresOk);
  const int threads = parts[1].trimmed().toInt(&threadsOk);
  if (!coresOk || !threadsOk || cores < 1 || threads < cores) {
    return false;
  }
  info.physicalCores = cores;
  info.logicalThreads = threads;
  return true;
}

CpuInfo readOnce() {
  CpuInfo info;
  if (qEnvironmentVariableIsSet("STA_SIMULATE_CPU") && parseSimulation(info)) {
    return info;
  }
  return readReal();
}
}  // namespace

CpuInfo CpuInfo::read() {
  static const CpuInfo info = readOnce();
  return info;
}
