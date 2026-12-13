// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

// Physical memory of this PC, read when asked. Zero total means unknown; callers then apply no limit.
struct SystemMemory {
  uint64_t totalBytes = 0;
  uint64_t availableBytes = 0;
  // Private memory of this process. Always the real value: a simulated availableBytes already shrinks by what
  // this process allocated, so the simulation needs no change here.
  uint64_t processBytes = 0;

  // The environment variable STA_SIMULATE_MEMORY_MB="<total>,<available>" pretends the PC is smaller. It is for
  // A/B measurements only: the available value then shrinks by what this process has allocated since the first
  // read(), so the limits react the way they would on a real small PC.
  static SystemMemory read();
};
