// SPDX-License-Identifier: GPL-3.0-or-later
#include "MatBufferCache.h"
#include <BlockCache.h>
#include <SystemMemory.h>
#include <QCoreApplication>
#include <QTimer>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <opencv2/core.hpp>
#include <opencv2/core/utility.hpp>
#include <sstream>

namespace output::matcache {
namespace {
constexpr uint64_t kMiB = uint64_t(1) << 20;
constexpr int kTrimIntervalMs = 5000;

bool systemMemoryIsLow() {
  const SystemMemory memory = SystemMemory::read();
  if (memory.totalBytes == 0) {
    return false;
  }
  return BlockCache::memoryIsLow(memory.totalBytes, memory.availableBytes);
}

// The same as OpenCV's StdMatAllocator, except that the data block comes from the BlockCache.
class CachingAllocator : public cv::MatAllocator {
 public:
  explicit CachingAllocator(size_t budgetBytes) : m_cache(makeConfig(budgetBytes)) {}

  cv::UMatData* allocate(int dims,
                         const int* sizes,
                         int type,
                         void* data0,
                         size_t* step,
                         cv::AccessFlag,
                         cv::UMatUsageFlags) const override {
    size_t total = CV_ELEM_SIZE(type);
    for (int dim = dims - 1; dim >= 0; dim--) {
      if (step) {
        if (data0 && step[dim] != cv::Mat::AUTO_STEP) {
          CV_Assert(total <= step[dim]);
          total = step[dim];
        } else {
          step[dim] = total;
        }
      }
      total *= sizes[dim];
    }
    uchar* data = data0 ? static_cast<uchar*>(data0) : static_cast<uchar*>(m_cache.acquire(total));
    cv::UMatData* umat = new cv::UMatData(this);
    umat->data = umat->origdata = data;
    umat->size = total;
    if (data0) {
      umat->flags |= cv::UMatData::USER_ALLOCATED;
    }
    return umat;
  }

  bool allocate(cv::UMatData* umat, cv::AccessFlag, cv::UMatUsageFlags) const override { return umat != nullptr; }

  void deallocate(cv::UMatData* umat) const override {
    if (!umat) {
      return;
    }
    CV_Assert(umat->urefcount == 0);
    CV_Assert(umat->refcount == 0);
    if (!(umat->flags & cv::UMatData::USER_ALLOCATED)) {
      m_cache.release(umat->origdata);
      umat->origdata = nullptr;
    }
    delete umat;
  }

  BlockCache& cache() const { return m_cache; }

 private:
  static BlockCache::Config makeConfig(size_t budgetBytes) {
    BlockCache::Config config;
    config.budgetBytes = budgetBytes;
    config.allocate = [](size_t bytes) { return cv::fastMalloc(bytes); };
    config.free = [](void* block) { cv::fastFree(block); };
    config.memoryIsLow = systemMemoryIsLow;
    return config;
  }

  mutable BlockCache m_cache;
};

std::atomic<CachingAllocator*> g_allocator{nullptr};
std::once_flag g_installOnce;
std::atomic<size_t> g_budget{0};

// Budget in bytes, or zero when the cache is switched off.
size_t chosenBudget() {
  if (qEnvironmentVariableIsSet("STA_MAT_CACHE_MB")) {
    return static_cast<size_t>(qEnvironmentVariableIntValue("STA_MAT_CACHE_MB")) * kMiB;
  }
  return BlockCache::defaultBudget(SystemMemory::read().totalBytes);
}

void startTrimTimer() {
  QCoreApplication* application = QCoreApplication::instance();
  if (!application) {
    return;
  }
  QTimer* timer = new QTimer(application);
  QObject::connect(timer, &QTimer::timeout, [] { trim(); });
  timer->start(kTrimIntervalMs);
}

void installOnce() {
  const size_t budget = chosenBudget();
  if (budget == 0) {
    return;
  }
  // Never deleted: Mats may outlive main().
  CachingAllocator* allocator = new CachingAllocator(budget);
  g_budget.store(budget);
  g_allocator.store(allocator);
  cv::Mat::setDefaultAllocator(allocator);
  startTrimTimer();
}
}  // namespace

void install() {
  std::call_once(g_installOnce, installOnce);
}

bool isInstalled() {
  return g_allocator.load() != nullptr;
}

void trim() {
  if (CachingAllocator* allocator = g_allocator.load()) {
    allocator->cache().trim();
  }
}

void clear() {
  if (CachingAllocator* allocator = g_allocator.load()) {
    allocator->cache().clear();
  }
}

Stats stats() {
  Stats result;
  if (CachingAllocator* allocator = g_allocator.load()) {
    const BlockCache::Stats counted = allocator->cache().stats();
    result.hits = counted.hits;
    result.misses = counted.misses;
    result.bytesReused = counted.bytesReused;
    result.cachedBytes = counted.cachedBytes;
    result.peakCachedBytes = counted.peakCachedBytes;
    result.budgetBytes = g_budget.load();
  }
  return result;
}

std::string summary() {
  const Stats current = stats();
  std::ostringstream line;
  line << "mat-cache: ";
  if (!isInstalled()) {
    line << "off";
    return line.str();
  }
  line << "budget=" << current.budgetBytes / kMiB << " MB hits=" << current.hits << " misses=" << current.misses
       << " reused=" << current.bytesReused / kMiB << " MB peak_cached=" << current.peakCachedBytes / kMiB << " MB";
  return line.str();
}
}  // namespace output::matcache
