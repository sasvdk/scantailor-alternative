// SPDX-License-Identifier: GPL-3.0-or-later

#include <BatchMemoryGate.h>
#include <BatchMemoryPlan.h>

#include <boost/test/unit_test.hpp>

namespace {
using BatchMemoryPlan::PageKind;
constexpr uint64_t kGiB = uint64_t(1) << 30;
constexpr double kEpsilon = 1e-9;

SystemMemory makeMemory(uint64_t totalGiB, uint64_t availableGiB, uint64_t processBytes = 0) {
  SystemMemory memory;
  memory.totalBytes = totalGiB * kGiB;
  memory.availableBytes = availableGiB * kGiB;
  memory.processBytes = processBytes;
  return memory;
}

// A page of 4048x5809 pixels (23.5 MP) kept at 600 dpi, or 5.9 MP after a change to 300 dpi.
uint64_t page600Bytes(PageKind kind) {
  return BatchMemoryPlan::estimatePageBytes(QSize(4048, 5809), 1, Dpi(600, 600), Dpi(600, 600), kind);
}

uint64_t page300Bytes(PageKind kind) {
  return BatchMemoryPlan::estimatePageBytes(QSize(4048, 5809), 1, Dpi(600, 600), Dpi(300, 300), kind);
}

// How many pages the gate admits one after another when each admitted page really grows the process by its
// estimate and takes the same from the available memory.
int admittedPages(const SystemMemory& start, uint64_t estimate, uint64_t fixed = 0) {
  const BatchMemoryGate gate(start, estimate, fixed);
  int admitted = 0;
  while (admitted < 64) {
    SystemMemory now = start;
    const uint64_t growth = uint64_t(admitted) * estimate;
    now.processBytes = start.processBytes + growth;
    now.availableBytes = start.availableBytes > growth ? start.availableBytes - growth : 0;
    if (!gate.mayStart(admitted, now)) {
      break;
    }
    ++admitted;
  }
  return admitted;
}
}  // namespace

BOOST_AUTO_TEST_SUITE(BatchMemoryPlanTestSuite)

BOOST_AUTO_TEST_CASE(bytes_per_pixel_by_kind) {
  BOOST_CHECK_EQUAL(BatchMemoryPlan::bytesPerOutputPixel(PageKind::BlackAndWhite), 8u);
  BOOST_CHECK_EQUAL(BatchMemoryPlan::bytesPerOutputPixel(PageKind::Color), 16u);
  BOOST_CHECK_EQUAL(BatchMemoryPlan::bytesPerOutputPixel(PageKind::PaperGrayscale), 32u);
}

BOOST_AUTO_TEST_CASE(estimate_scales_with_dpi_and_split) {
  const PageKind kind = PageKind::Color;
  const uint64_t base = BatchMemoryPlan::estimatePageBytes(QSize(1000, 1000), 1, Dpi(300, 300), Dpi(300, 300), kind);
  BOOST_CHECK_EQUAL(base, uint64_t(1000) * 1000 * 16);
  BOOST_CHECK_EQUAL(BatchMemoryPlan::estimatePageBytes(QSize(1000, 1000), 1, Dpi(300, 300), Dpi(600, 600), kind),
                    base * 4);
  BOOST_CHECK_EQUAL(BatchMemoryPlan::estimatePageBytes(QSize(1000, 1000), 2, Dpi(300, 300), Dpi(300, 300), kind),
                    base / 2);
}

BOOST_AUTO_TEST_CASE(estimate_ignores_unknown_dpi) {
  const PageKind kind = PageKind::PaperGrayscale;
  const uint64_t base = BatchMemoryPlan::estimatePageBytes(QSize(1000, 1000), 1, Dpi(300, 300), Dpi(300, 300), kind);
  BOOST_CHECK_EQUAL(BatchMemoryPlan::estimatePageBytes(QSize(1000, 1000), 1, Dpi(), Dpi(600, 600), kind), base);
  BOOST_CHECK_EQUAL(BatchMemoryPlan::estimatePageBytes(QSize(1000, 1000), 1, Dpi(300, 300), Dpi(), kind), base);
  BOOST_CHECK_EQUAL(BatchMemoryPlan::estimatePageBytes(QSize(), 1, Dpi(300, 300), Dpi(300, 300), kind), 0u);
}

BOOST_AUTO_TEST_CASE(memory_share_rises_from_a_quarter_to_a_half) {
  BOOST_CHECK_CLOSE(BatchMemoryPlan::memoryShare(4 * kGiB), 0.25, kEpsilon);
  BOOST_CHECK_CLOSE(BatchMemoryPlan::memoryShare(8 * kGiB), 0.25, kEpsilon);
  BOOST_CHECK_CLOSE(BatchMemoryPlan::memoryShare(16 * kGiB), 0.25 + 0.25 * 8.0 / 24.0, kEpsilon);
  BOOST_CHECK_CLOSE(BatchMemoryPlan::memoryShare(32 * kGiB), 0.5, kEpsilon);
  BOOST_CHECK_CLOSE(BatchMemoryPlan::memoryShare(64 * kGiB), 0.5, kEpsilon);
}

BOOST_AUTO_TEST_CASE(reserve_is_two_gib_or_an_eighth) {
  BOOST_CHECK_EQUAL(BatchMemoryPlan::reserveBytes(8 * kGiB), 2 * kGiB);
  BOOST_CHECK_EQUAL(BatchMemoryPlan::reserveBytes(16 * kGiB), 2 * kGiB);
  BOOST_CHECK_EQUAL(BatchMemoryPlan::reserveBytes(64 * kGiB), 8 * kGiB);
}

BOOST_AUTO_TEST_CASE(batch_budget_is_the_smaller_of_share_and_room) {
  // Plenty of room: the share of the total decides (25 % of 8 GiB).
  BOOST_CHECK_EQUAL(BatchMemoryPlan::batchBudget(8 * kGiB, 5 * kGiB, kGiB / 2), 2 * kGiB);
  // Little free memory: process 1 GiB + available 3 GiB - reserve 2 GiB = 2 GiB, below the 5.3 GiB share of 16 GiB.
  BOOST_CHECK_EQUAL(BatchMemoryPlan::batchBudget(16 * kGiB, 3 * kGiB, kGiB), 2 * kGiB);
  // The share of 64 GiB is 32 GiB; the room above the 8 GiB reserve is 20 GiB.
  BOOST_CHECK_EQUAL(BatchMemoryPlan::batchBudget(64 * kGiB, 20 * kGiB, 8 * kGiB), 20 * kGiB);
}

BOOST_AUTO_TEST_CASE(batch_budget_without_room_is_what_the_process_holds) {
  BOOST_CHECK_EQUAL(BatchMemoryPlan::batchBudget(8 * kGiB, kGiB, kGiB / 2), kGiB / 2);
  BOOST_CHECK_EQUAL(BatchMemoryPlan::batchBudget(8 * kGiB, 0, kGiB), kGiB);
  BOOST_CHECK_EQUAL(BatchMemoryPlan::batchBudget(8 * kGiB, kGiB, kGiB), kGiB);
}

BOOST_AUTO_TEST_CASE(default_worker_count_follows_memory) {
  BOOST_CHECK_EQUAL(BatchMemoryPlan::defaultWorkerCount(4, 8, 8 * kGiB), 4);
  BOOST_CHECK_EQUAL(BatchMemoryPlan::defaultWorkerCount(4, 8, 16 * kGiB), 8);
  BOOST_CHECK_EQUAL(BatchMemoryPlan::defaultWorkerCount(2, 2, 4 * kGiB), 2);
  BOOST_CHECK_EQUAL(BatchMemoryPlan::defaultWorkerCount(0, 0, 4 * kGiB), 1);
  BOOST_CHECK_EQUAL(BatchMemoryPlan::defaultWorkerCount(4, 8, 0), 8);
}

BOOST_AUTO_TEST_CASE(gate_always_starts_the_first_page) {
  const BatchMemoryGate gate(makeMemory(8, 0, 4 * kGiB), 4 * kGiB);
  BOOST_CHECK(gate.mayStart(0, makeMemory(8, 0, 4 * kGiB)));
}

BOOST_AUTO_TEST_CASE(gate_without_information_lets_pages_start) {
  BOOST_CHECK(BatchMemoryGate().mayStart(5, makeMemory(8, 0, 4 * kGiB)));
  const BatchMemoryGate unknownEstimate(makeMemory(8, 5, kGiB / 2), 0);
  BOOST_CHECK(unknownEstimate.mayStart(5, makeMemory(8, 0, 4 * kGiB)));
  const BatchMemoryGate gate(makeMemory(8, 5, kGiB / 2), kGiB);
  BOOST_CHECK(gate.mayStart(5, SystemMemory()));
}

BOOST_AUTO_TEST_CASE(gate_admits_pages_on_an_8_gib_pc) {
  const SystemMemory start = makeMemory(8, 5, kGiB / 2);
  // The budget is 2 GiB (a quarter of 8 GiB); the process starts with 0.5 GiB.
  BOOST_CHECK_EQUAL(admittedPages(start, page600Bytes(PageKind::BlackAndWhite)), 8);
  BOOST_CHECK_EQUAL(admittedPages(start, page300Bytes(PageKind::PaperGrayscale)), 8);
  BOOST_CHECK_EQUAL(admittedPages(start, page600Bytes(PageKind::PaperGrayscale)), 2);
}

BOOST_AUTO_TEST_CASE(fixed_batch_memory_leaves_room_for_fewer_pages) {
  const SystemMemory start = makeMemory(8, 5, kGiB / 4);
  // Working buffers plus both paper texture caches: 0.75 + 0.31 GiB, before any page.
  const uint64_t fixed = BatchMemoryPlan::kBatchWorkingBytes + (uint64_t(320) << 20);
  BOOST_CHECK_EQUAL(admittedPages(start, page600Bytes(PageKind::PaperGrayscale), fixed), 1);
  // 0.17 GiB per page: 0.25 + 1.06 + 3 x 0.17 is the most that fits in the 2 GiB budget.
  BOOST_CHECK_EQUAL(admittedPages(start, page300Bytes(PageKind::PaperGrayscale), fixed), 3);
  // A black-and-white page at 600 dpi needs as much as a paper grayscale page at 300 dpi.
  BOOST_CHECK_EQUAL(admittedPages(start, page600Bytes(PageKind::BlackAndWhite), fixed), 3);
}

BOOST_AUTO_TEST_CASE(gate_holds_back_when_the_process_is_larger_than_the_model) {
  const uint64_t estimate = page300Bytes(PageKind::PaperGrayscale);
  const BatchMemoryGate gate(makeMemory(8, 5, kGiB / 2), estimate);
  // Two pages in flight model 0.5 GiB + 2 estimates, but the process already holds 1.8 GiB.
  BOOST_CHECK(gate.mayStart(2, makeMemory(8, 3, kGiB / 2 + 2 * estimate)));
  BOOST_CHECK(!gate.mayStart(2, makeMemory(8, 3, 2 * kGiB - estimate / 2)));
}

BOOST_AUTO_TEST_SUITE_END()
