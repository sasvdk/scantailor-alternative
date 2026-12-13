// SPDX-License-Identifier: GPL-3.0-or-later
// The caching cv::Mat allocator must behave like OpenCV's own for every Mat operation, and must reuse memory.
#include <BlockCache.h>
#include <SystemMemory.h>
#include <QByteArray>
#include <cstring>
#include <iostream>
#include <opencv2/core.hpp>
#include <vector>
#include "filters/output/restoration/MatBufferCache.h"

namespace {
int failures = 0;

void expect(bool condition, const char* what) {
  if (!condition) {
    std::cerr << "FAIL " << what << "\n";
    ++failures;
  }
}

bool allZero(const cv::Mat& image) {
  return cv::countNonZero(image.reshape(1)) == 0;
}

void checkReuse() {
  const uint64_t hitsBefore = output::matcache::stats().hits;
  {
    cv::Mat first(3000, 4000, CV_32FC3);
  }
  {
    cv::Mat second(3000, 4000, CV_32FC3);
  }
  expect(output::matcache::stats().hits > hitsBefore, "second page-size allocation reuses the freed block");
  const uint64_t smallHits = output::matcache::stats().hits;
  {
    cv::Mat tiny(10, 10, CV_8U);
  }
  {
    cv::Mat tiny(10, 10, CV_8U);
  }
  expect(output::matcache::stats().hits == smallHits, "small Mats are not cached");
}

void checkZerosAfterReuse() {
  {
    cv::Mat dirty(3000, 4000, CV_32FC3);
    dirty.setTo(cv::Scalar::all(7.f));
  }
  const cv::Mat zeros = cv::Mat::zeros(3000, 4000, CV_32FC3);
  expect(allZero(zeros), "Mat::zeros is zero on a reused block");
  const cv::Mat ones = cv::Mat::ones(2000, 3000, CV_8U);
  expect(cv::countNonZero(ones) == ones.total(), "Mat::ones is one on a reused block");
}

cv::Mat patterned(int rows, int cols, int type) {
  cv::Mat image(rows, cols, type);
  for (int y = 0; y < rows; ++y) {
    for (int x = 0; x < cols * image.channels(); ++x) {
      image.ptr<uchar>(y)[x * static_cast<int>(image.elemSize1())] = static_cast<uchar>((x * 7 + y * 13) & 0xff);
    }
  }
  return image;
}

void checkCopiesAndExpressions() {
  const cv::Mat source = patterned(2000, 1500, CV_8UC3);
  const cv::Mat clone = source.clone();
  expect(cv::norm(source, clone, cv::NORM_INF) == 0, "clone equals source");
  cv::Mat copy;
  source.copyTo(copy);
  expect(cv::norm(source, copy, cv::NORM_INF) == 0, "copyTo equals source");
  cv::Mat floating;
  source.convertTo(floating, CV_32FC3, 1.0 / 255.0);
  cv::Mat expression = floating * 2.0 + floating * 0.5 - floating * 2.5;
  expect(cv::norm(expression, cv::NORM_INF) < 1e-5, "expression templates give the arithmetic result");
  cv::Mat sum = floating + floating;
  expect(std::abs(sum.at<cv::Vec3f>(100, 100)[1] - 2.f * floating.at<cv::Vec3f>(100, 100)[1]) < 1e-6f,
         "sum value is exact");
}

void checkSubMats() {
  cv::Mat page = patterned(2000, 1500, CV_8U);
  const cv::Mat roi = page(cv::Rect(100, 200, 400, 300));
  expect(roi.at<uchar>(0, 0) == page.at<uchar>(200, 100), "ROI sees parent data");
  cv::Mat roiClone = roi.clone();
  page.release();
  expect(roi.at<uchar>(5, 5) == roiClone.at<uchar>(5, 5), "ROI keeps the block alive after the parent is released");
  expect(!roi.empty() && roi.isSubmatrix(), "ROI is a submatrix");
}

void checkUserData() {
  std::vector<uchar> external(1200 * 1000, 42);
  {
    cv::Mat wrapper(1000, 1200, CV_8U, external.data());
    expect(wrapper.at<uchar>(10, 10) == 42, "user-data Mat reads the external buffer");
    wrapper.at<uchar>(10, 10) = 43;
    cv::Mat clone = wrapper.clone();
    expect(clone.at<uchar>(10, 10) == 43, "clone of a user-data Mat copies");
    clone.at<uchar>(10, 10) = 44;
  }
  expect(external[10 * 1200 + 10] == 43, "external buffer is untouched by the clone and still valid");
  cv::Mat strided(500, 600, CV_8U, external.data(), 1200);
  expect(strided.step[0] == 1200, "user-data step is kept");
}

void checkBudget() {
  const output::matcache::Stats before = output::matcache::stats();
  expect(before.budgetBytes > 0, "budget is set");
  std::vector<cv::Mat> held;
  for (int index = 0; index < 3; ++index) {
    held.emplace_back(3000, 4000 + index * 400, CV_32FC3);
  }
  held.clear();
  const output::matcache::Stats after = output::matcache::stats();
  expect(after.cachedBytes <= after.budgetBytes, "cached bytes stay within the budget");
  expect(after.peakCachedBytes <= after.budgetBytes, "peak cached bytes stay within the budget");
  output::matcache::clear();
  expect(output::matcache::stats().cachedBytes == 0, "clear() empties the cache");
  std::cout << output::matcache::summary() << "\n";
}

// The cache gives every block back while free memory is low, so the reuse checks would fail on a busy PC.
bool memoryIsLow() {
  qunsetenv("STA_SIMULATE_MEMORY_MB");
  const SystemMemory memory = SystemMemory::read();
  return memory.totalBytes != 0 && BlockCache::memoryIsLow(memory.totalBytes, memory.availableBytes);
}
}  // namespace

int main() {
  if (memoryIsLow()) {
    std::cout << "mat_buffer_cache_checks: skipped, free memory is low\n";
    return 77;
  }
  // A small budget makes the eviction paths run: three float pages of 3000x4000 are about 470 MB, more than the budget.
  qputenv("STA_MAT_CACHE_MB", "300");
  output::matcache::install();
  expect(output::matcache::isInstalled(), "cache is installed");
  checkReuse();
  checkZerosAfterReuse();
  checkCopiesAndExpressions();
  checkSubMats();
  checkUserData();
  checkBudget();
  if (failures) {
    std::cerr << failures << " check(s) failed\n";
    return 1;
  }
  std::cout << "mat_buffer_cache_checks: ok\n";
  return 0;
}
