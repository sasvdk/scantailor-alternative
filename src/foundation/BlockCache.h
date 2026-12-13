// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <unordered_map>

// A thread-safe cache of freed large memory blocks under a strict byte budget.
//
// Why: Windows serves every large allocation with fresh demand-zero pages, so a page of batch output that allocates
// hundreds of megabytes pays for hundreds of thousands of page faults. Keeping a bounded set of freed blocks lets the
// next allocation reuse memory that is already mapped. The budget keeps the memory rise small.
//
// Reused memory is not zeroed: it holds whatever its previous owner wrote, like any malloc result.
class BlockCache {
 public:
  struct Config {
    size_t budgetBytes = 0;                                      // Most bytes held idle in the cache.
    size_t minBlockBytes = 1u << 20;                             // Smaller requests go straight to allocate/free.
    std::chrono::milliseconds staleAfter{10000};                 // Idle blocks older than this are given back.
    std::function<void*(size_t)> allocate;                       // Real allocator; required.
    std::function<void(void*)> free;                             // Matches allocate; required.
    std::function<std::chrono::steady_clock::time_point()> now;  // Defaults to steady_clock::now.
    std::function<bool()> memoryIsLow;                           // Defaults to "never low".
  };

  struct Stats {
    uint64_t hits = 0;
    uint64_t misses = 0;
    uint64_t bytesReused = 0;
    size_t cachedBytes = 0;
    size_t peakCachedBytes = 0;
  };

  // Block sizes are rounded up to a multiple of this, so near-equal requests can share blocks.
  static constexpr size_t kGranularity = 64u * 1024u;

  explicit BlockCache(Config config);
  ~BlockCache();
  BlockCache(const BlockCache&) = delete;
  BlockCache& operator=(const BlockCache&) = delete;

  void* acquire(size_t bytes);
  void release(void* block);
  void trim();   // Gives back blocks that have been idle too long.
  void clear();  // Gives back every cached block.
  Stats stats() const;

  // A sixteenth of the physical memory above 8 GiB, at most 1 GiB; zero (no cache) when that is under 128 MiB.
  // On a PC with 8 GB or less, Windows and other programs leave too little room: paging would cost more than the
  // cache saves. Above 1 GiB the batch measured on 32 workers gained another 1 % of speed for twice the extra memory.
  static size_t defaultBudget(uint64_t totalPhysicalBytes);

  // True when free memory is below a quarter of the RAM, or below 2 GiB. The cache then gives everything back, so it
  // only holds memory while there is clearly room, well before Windows starts to page.
  static bool memoryIsLow(uint64_t totalPhysicalBytes, uint64_t availablePhysicalBytes);

 private:
  struct Cached {
    void* block;
    size_t capacity;
    std::chrono::steady_clock::time_point since;
  };

  static size_t roundUp(size_t bytes);
  void* takeBestFit(size_t rounded);
  void dropStale(std::chrono::steady_clock::time_point now);
  void dropOldest();
  void dropAll();
  void eraseCached(std::multimap<size_t, Cached>::iterator entry);
  void keep(void* block, size_t capacity, std::chrono::steady_clock::time_point now);

  Config m_config;
  mutable std::mutex m_mutex;
  std::unordered_map<void*, size_t> m_outstanding;  // Large blocks in use: pointer to capacity.
  std::multimap<size_t, Cached> m_bySize;           // Idle blocks by capacity, for best fit.
  std::multimap<std::chrono::steady_clock::time_point, std::multimap<size_t, Cached>::iterator> m_byAge;
  Stats m_stats;
};
