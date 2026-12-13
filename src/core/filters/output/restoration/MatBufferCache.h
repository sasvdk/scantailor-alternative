// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

// Reuses large cv::Mat blocks between pages, under a strict memory budget (see foundation/BlockCache.h for why).
// This header does not include OpenCV, so program entry points can call it without OpenCV include paths.
namespace output::matcache {
struct Stats {
  uint64_t hits = 0;
  uint64_t misses = 0;
  uint64_t bytesReused = 0;
  size_t cachedBytes = 0;
  size_t peakCachedBytes = 0;
  size_t budgetBytes = 0;
};

// Makes the cache the default cv::Mat allocator. Call once at process start, before worker threads start; later
// calls do nothing. The allocator is never deleted because Mats can outlive main().
//
// The environment variable STA_MAT_CACHE_MB sets the budget in MiB for A/B measurements with one binary; 0 keeps
// OpenCV's own allocator. Without it the budget is BlockCache::defaultBudget(): none on a PC with 8 GB or less.
//
// With a Qt application present, a timer calls trim() every few seconds so idle memory returns to the system.
void install();

void trim();   // Gives back blocks that have been idle too long.
void clear();  // Gives back every cached block.
Stats stats();
bool isInstalled();

// One line for logs and probes: "mat-cache: budget=... MB hits=... misses=... reused=... MB peak_cached=... MB".
std::string summary();
}  // namespace output::matcache
