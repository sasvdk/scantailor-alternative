// SPDX-License-Identifier: GPL-3.0-or-later
#include "BlockCache.h"
#include <algorithm>
#include <utility>

BlockCache::BlockCache(Config config) : m_config(std::move(config)) {
  if (!m_config.now) {
    m_config.now = [] { return std::chrono::steady_clock::now(); };
  }
  if (!m_config.memoryIsLow) {
    m_config.memoryIsLow = [] { return false; };
  }
}

BlockCache::~BlockCache() {
  clear();
}

size_t BlockCache::roundUp(size_t bytes) {
  return (bytes + kGranularity - 1) / kGranularity * kGranularity;
}

size_t BlockCache::defaultBudget(uint64_t totalPhysicalBytes) {
  const uint64_t reserved = uint64_t(8) << 30;
  const uint64_t minimum = uint64_t(128) << 20;
  const uint64_t maximum = uint64_t(1) << 30;
  if (totalPhysicalBytes <= reserved) {
    return 0;
  }
  const uint64_t budget = std::min((totalPhysicalBytes - reserved) / 16, maximum);
  return budget < minimum ? 0 : static_cast<size_t>(budget);
}

bool BlockCache::memoryIsLow(uint64_t totalPhysicalBytes, uint64_t availablePhysicalBytes) {
  const uint64_t floor = uint64_t(2) << 30;
  return availablePhysicalBytes < std::max(floor, totalPhysicalBytes / 4);
}

void* BlockCache::acquire(size_t bytes) {
  if (bytes < m_config.minBlockBytes) {
    return m_config.allocate(bytes);
  }
  const size_t rounded = roundUp(bytes);
  std::lock_guard<std::mutex> lock(m_mutex);
  dropStale(m_config.now());
  if (void* block = takeBestFit(rounded)) {
    return block;
  }
  ++m_stats.misses;
  void* block = m_config.allocate(rounded);
  if (block) {
    m_outstanding[block] = rounded;
  }
  return block;
}

void* BlockCache::takeBestFit(size_t rounded) {
  // The slack limit keeps a small request from pinning a much larger block.
  const size_t largest = rounded + rounded / 8;
  auto entry = m_bySize.lower_bound(rounded);
  if (entry == m_bySize.end() || entry->first > largest) {
    return nullptr;
  }
  void* block = entry->second.block;
  const size_t capacity = entry->second.capacity;
  eraseCached(entry);
  m_outstanding[block] = capacity;
  ++m_stats.hits;
  m_stats.bytesReused += capacity;
  return block;
}

void BlockCache::release(void* block) {
  if (!block) {
    return;
  }
  std::lock_guard<std::mutex> lock(m_mutex);
  const auto found = m_outstanding.find(block);
  if (found == m_outstanding.end()) {
    m_config.free(block);
    return;
  }
  const size_t capacity = found->second;
  m_outstanding.erase(found);
  if (m_config.memoryIsLow()) {
    m_config.free(block);
    dropAll();
    return;
  }
  const auto now = m_config.now();
  dropStale(now);
  if (capacity > m_config.budgetBytes) {
    m_config.free(block);
    return;
  }
  while (m_stats.cachedBytes + capacity > m_config.budgetBytes) {
    dropOldest();
  }
  keep(block, capacity, now);
}

void BlockCache::keep(void* block, size_t capacity, std::chrono::steady_clock::time_point now) {
  const auto entry = m_bySize.insert({capacity, Cached{block, capacity, now}});
  m_byAge.insert({now, entry});
  m_stats.cachedBytes += capacity;
  m_stats.peakCachedBytes = std::max(m_stats.peakCachedBytes, m_stats.cachedBytes);
}

void BlockCache::eraseCached(std::multimap<size_t, Cached>::iterator entry) {
  const auto ages = m_byAge.equal_range(entry->second.since);
  for (auto age = ages.first; age != ages.second; ++age) {
    if (age->second == entry) {
      m_byAge.erase(age);
      break;
    }
  }
  m_stats.cachedBytes -= entry->second.capacity;
  m_bySize.erase(entry);
}

void BlockCache::dropOldest() {
  const auto entry = m_byAge.begin()->second;
  m_config.free(entry->second.block);
  eraseCached(entry);
}

void BlockCache::dropStale(std::chrono::steady_clock::time_point now) {
  while (!m_byAge.empty() && now - m_byAge.begin()->first > m_config.staleAfter) {
    dropOldest();
  }
}

void BlockCache::dropAll() {
  while (!m_byAge.empty()) {
    dropOldest();
  }
}

void BlockCache::trim() {
  std::lock_guard<std::mutex> lock(m_mutex);
  dropStale(m_config.now());
}

void BlockCache::clear() {
  std::lock_guard<std::mutex> lock(m_mutex);
  dropAll();
}

BlockCache::Stats BlockCache::stats() const {
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_stats;
}
