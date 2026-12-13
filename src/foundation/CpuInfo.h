// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Processor cores of this PC. A zero count means unknown.
struct CpuInfo {
  int physicalCores = 0;
  int logicalThreads = 0;

  // The environment variable STA_SIMULATE_CPU="<cores>,<threads>" pretends the PC has a weaker CPU. It is for
  // A/B measurements only. The real values are read once.
  static CpuInfo read();
};
