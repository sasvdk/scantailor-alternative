// SPDX-License-Identifier: GPL-3.0-or-later
#include <BlockCache.h>

#include <boost/test/unit_test.hpp>
#include <cstdlib>
#include <set>

namespace {
constexpr size_t kMiB = size_t(1) << 20;

// Counts allocate/free calls and the blocks still alive, so leaks and double frees show up.
struct Harness {
  std::set<void*> alive;
  int allocations = 0;
  int frees = 0;
  bool low = false;
  std::chrono::steady_clock::time_point time{};
  BlockCache cache;

  explicit Harness(size_t budget, std::chrono::milliseconds stale = std::chrono::seconds(10))
      : cache(makeConfig(budget, stale)) {}

  BlockCache::Config makeConfig(size_t budget, std::chrono::milliseconds stale) {
    BlockCache::Config config;
    config.budgetBytes = budget;
    config.staleAfter = stale;
    config.allocate = [this](size_t bytes) {
      void* block = std::malloc(bytes);
      alive.insert(block);
      ++allocations;
      return block;
    };
    config.free = [this](void* block) {
      BOOST_REQUIRE(alive.erase(block) == 1);
      ++frees;
      std::free(block);
    };
    config.now = [this] { return time; };
    config.memoryIsLow = [this] { return low; };
    return config;
  }
};
}  // namespace

BOOST_AUTO_TEST_SUITE(BlockCacheTestSuite)

BOOST_AUTO_TEST_CASE(small_requests_are_not_cached) {
  Harness harness(64 * kMiB);
  void* block = harness.cache.acquire(1000);
  harness.cache.release(block);
  BOOST_CHECK_EQUAL(harness.frees, 1);
  BOOST_CHECK_EQUAL(harness.cache.stats().cachedBytes, 0u);
  BOOST_CHECK_EQUAL(harness.cache.stats().misses, 0u);
}

BOOST_AUTO_TEST_CASE(hit_reuses_the_same_pointer) {
  Harness harness(64 * kMiB);
  void* first = harness.cache.acquire(2 * kMiB);
  harness.cache.release(first);
  BOOST_CHECK_EQUAL(harness.frees, 0);
  void* second = harness.cache.acquire(2 * kMiB);
  BOOST_CHECK(first == second);
  BOOST_CHECK_EQUAL(harness.allocations, 1);
  const BlockCache::Stats stats = harness.cache.stats();
  BOOST_CHECK_EQUAL(stats.hits, 1u);
  BOOST_CHECK_EQUAL(stats.misses, 1u);
  BOOST_CHECK_EQUAL(stats.bytesReused, 2 * kMiB);
  BOOST_CHECK_EQUAL(stats.cachedBytes, 0u);
  harness.cache.release(second);
  harness.cache.clear();
  BOOST_CHECK(harness.alive.empty());
}

BOOST_AUTO_TEST_CASE(best_fit_picks_the_smallest_fitting_block) {
  Harness harness(64 * kMiB);
  void* large = harness.cache.acquire(10 * kMiB);
  void* medium = harness.cache.acquire(9 * kMiB);
  void* mediumToo = harness.cache.acquire(9 * kMiB + 64 * 1024);
  harness.cache.release(large);
  harness.cache.release(mediumToo);
  harness.cache.release(medium);
  // All three fit a 8.9 MiB request within slack; the 9 MiB block is the smallest of them.
  BOOST_CHECK(harness.cache.acquire(9 * kMiB - 1) == medium);
}

BOOST_AUTO_TEST_CASE(block_more_than_an_eighth_larger_is_not_used) {
  Harness harness(64 * kMiB);
  void* big = harness.cache.acquire(9 * kMiB + 64 * 1024);
  harness.cache.release(big);
  void* other = harness.cache.acquire(8 * kMiB);  // Limit is 8 MiB + 1 MiB; the block has 9 MiB + 64 KiB.
  BOOST_CHECK(other != big);
  BOOST_CHECK_EQUAL(harness.cache.stats().hits, 0u);
  void* within = harness.cache.acquire(9 * kMiB - 64 * 1024);  // Limit is 10 MiB - 8 KiB: fits.
  BOOST_CHECK(within == big);
}

BOOST_AUTO_TEST_CASE(budget_is_enforced_and_oldest_goes_first) {
  Harness harness(10 * kMiB);
  void* a = harness.cache.acquire(4 * kMiB);
  void* b = harness.cache.acquire(4 * kMiB);
  void* c = harness.cache.acquire(4 * kMiB);
  harness.cache.release(a);
  harness.time += std::chrono::milliseconds(1);
  harness.cache.release(b);
  BOOST_CHECK_EQUAL(harness.cache.stats().cachedBytes, 8 * kMiB);
  harness.time += std::chrono::milliseconds(1);
  harness.cache.release(c);  // 12 MiB would not fit: a, the oldest, is freed.
  BOOST_CHECK_EQUAL(harness.cache.stats().cachedBytes, 8 * kMiB);
  BOOST_CHECK_EQUAL(harness.frees, 1);
  BOOST_CHECK(harness.alive.count(a) == 0);
  BOOST_CHECK(harness.cache.stats().peakCachedBytes <= 10 * kMiB);
  harness.cache.clear();
  BOOST_CHECK(harness.alive.empty());
}

BOOST_AUTO_TEST_CASE(block_larger_than_the_budget_is_freed) {
  Harness harness(4 * kMiB);
  void* small = harness.cache.acquire(2 * kMiB);
  harness.cache.release(small);
  void* huge = harness.cache.acquire(8 * kMiB);
  harness.cache.release(huge);
  BOOST_CHECK(harness.alive.count(huge) == 0);
  BOOST_CHECK_EQUAL(harness.cache.stats().cachedBytes, 2 * kMiB);
}

BOOST_AUTO_TEST_CASE(low_memory_frees_the_block_and_the_cache) {
  Harness harness(64 * kMiB);
  void* a = harness.cache.acquire(2 * kMiB);
  void* b = harness.cache.acquire(2 * kMiB);
  harness.cache.release(a);
  harness.low = true;
  harness.cache.release(b);
  BOOST_CHECK(harness.alive.empty());
  BOOST_CHECK_EQUAL(harness.cache.stats().cachedBytes, 0u);
}

BOOST_AUTO_TEST_CASE(stale_blocks_are_dropped) {
  Harness harness(64 * kMiB, std::chrono::seconds(10));
  void* a = harness.cache.acquire(2 * kMiB);
  harness.cache.release(a);
  harness.time += std::chrono::seconds(5);
  harness.cache.trim();
  BOOST_CHECK_EQUAL(harness.cache.stats().cachedBytes, 2 * kMiB);
  harness.time += std::chrono::seconds(6);
  harness.cache.trim();
  BOOST_CHECK_EQUAL(harness.cache.stats().cachedBytes, 0u);
  BOOST_CHECK(harness.alive.empty());
}

BOOST_AUTO_TEST_CASE(acquire_drops_stale_blocks_before_looking) {
  Harness harness(64 * kMiB, std::chrono::seconds(10));
  void* a = harness.cache.acquire(2 * kMiB);
  harness.cache.release(a);
  harness.time += std::chrono::seconds(11);
  void* b = harness.cache.acquire(2 * kMiB);
  BOOST_CHECK_EQUAL(harness.cache.stats().hits, 0u);
  BOOST_CHECK_EQUAL(harness.allocations, 2);
  harness.cache.release(b);
}

BOOST_AUTO_TEST_CASE(foreign_pointer_is_freed_plainly) {
  Harness harness(64 * kMiB);
  void* block = harness.makeConfig(0, std::chrono::seconds(1)).allocate(100);
  harness.cache.release(block);
  BOOST_CHECK_EQUAL(harness.frees, 1);
  harness.cache.release(nullptr);
}

BOOST_AUTO_TEST_CASE(requests_are_rounded_to_the_granularity) {
  Harness harness(64 * kMiB);
  void* a = harness.cache.acquire(2 * kMiB + 1);
  harness.cache.release(a);
  BOOST_CHECK_EQUAL(harness.cache.stats().cachedBytes, 2 * kMiB + BlockCache::kGranularity);
  BOOST_CHECK(harness.cache.acquire(2 * kMiB + 2000) == a);
}

BOOST_AUTO_TEST_CASE(default_budget_leaves_small_pcs_alone) {
  constexpr uint64_t gib = uint64_t(1) << 30;
  BOOST_CHECK_EQUAL(BlockCache::defaultBudget(4 * gib), 0u);
  BOOST_CHECK_EQUAL(BlockCache::defaultBudget(8 * gib), 0u);
  BOOST_CHECK_EQUAL(BlockCache::defaultBudget(9 * gib), 0u);  // 64 MiB is not worth holding.
  BOOST_CHECK_EQUAL(BlockCache::defaultBudget(12 * gib), 256 * kMiB);
  BOOST_CHECK_EQUAL(BlockCache::defaultBudget(16 * gib), 512 * kMiB);
  BOOST_CHECK_EQUAL(BlockCache::defaultBudget(24 * gib), 1024 * kMiB);
  BOOST_CHECK_EQUAL(BlockCache::defaultBudget(64 * gib), 1024 * kMiB);
}

BOOST_AUTO_TEST_CASE(memory_is_low_below_a_quarter_or_two_gib) {
  constexpr uint64_t gib = uint64_t(1) << 30;
  BOOST_CHECK(BlockCache::memoryIsLow(16 * gib, 4 * gib - 1));
  BOOST_CHECK(!BlockCache::memoryIsLow(16 * gib, 4 * gib));
  BOOST_CHECK(BlockCache::memoryIsLow(6 * gib, 2 * gib - 1));  // The 2 GiB floor beats a quarter of 6 GiB.
  BOOST_CHECK(!BlockCache::memoryIsLow(6 * gib, 2 * gib));
  BOOST_CHECK(BlockCache::memoryIsLow(64 * gib, 15 * gib));
  BOOST_CHECK(!BlockCache::memoryIsLow(64 * gib, 16 * gib));
}

BOOST_AUTO_TEST_CASE(destructor_gives_everything_back) {
  Harness* harness = new Harness(64 * kMiB);
  harness->cache.release(harness->cache.acquire(3 * kMiB));
  std::set<void*>* alive = &harness->alive;
  BOOST_CHECK_EQUAL(alive->size(), 1u);
  harness->cache.clear();
  BOOST_CHECK(alive->empty());
  delete harness;
}

BOOST_AUTO_TEST_SUITE_END()
