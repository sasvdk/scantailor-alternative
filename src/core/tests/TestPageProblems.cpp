// SPDX-License-Identifier: GPL-3.0-or-later

#include <ImageId.h>
#include <PageId.h>
#include <PageProblems.h>

#include <QDateTime>
#include <boost/test/unit_test.hpp>
#include <set>
#include <vector>

namespace {
PageId pageNamed(const char* file, const PageId::SubPage sub = PageId::SINGLE_PAGE) {
  return PageId(ImageId(QString::fromLatin1(file)), sub);
}

PageFailure failure(const PageFailureReason reason, const char* detail = "") {
  return PageFailure{reason, QString::fromLatin1(detail)};
}

const QDateTime kNoon(QDate(2026, 12, 12), QTime(12, 0));
}  // namespace

BOOST_AUTO_TEST_SUITE(PageProblemsTestSuite)

BOOST_AUTO_TEST_CASE(a_failure_is_recorded_with_stage_reason_detail_and_time) {
  PageProblems problems;
  BOOST_CHECK(problems.empty());
  problems.record(pageNamed("a.tif"), 5, failure(PageFailureReason::PaperBackgroundMissing, "paper.png"), kNoon);
  BOOST_CHECK(problems.has(pageNamed("a.tif")));
  const auto list = problems.sorted({pageNamed("a.tif")});
  BOOST_REQUIRE_EQUAL(list.size(), 1u);
  BOOST_CHECK_EQUAL(list[0].stage, 5);
  BOOST_CHECK(list[0].failure.reason == PageFailureReason::PaperBackgroundMissing);
  BOOST_CHECK(list[0].failure.detail == "paper.png");
  BOOST_CHECK(list[0].time == kNoon);
}

BOOST_AUTO_TEST_CASE(a_result_without_failure_is_not_recorded) {
  PageProblems problems;
  problems.record(pageNamed("a.tif"), 2, PageFailure(), kNoon);
  BOOST_CHECK(problems.empty());
}

BOOST_AUTO_TEST_CASE(the_latest_failure_of_a_page_replaces_the_older_one) {
  PageProblems problems;
  problems.record(pageNamed("a.tif"), 0, failure(PageFailureReason::ScanMissing), kNoon);
  problems.record(pageNamed("a.tif"), 5, failure(PageFailureReason::WriteFailed, "x.tif"), kNoon.addSecs(60));
  const auto list = problems.sorted({pageNamed("a.tif")});
  BOOST_REQUIRE_EQUAL(list.size(), 1u);
  BOOST_CHECK(list[0].failure.reason == PageFailureReason::WriteFailed);
  BOOST_CHECK_EQUAL(list[0].stage, 5);
  BOOST_CHECK(list[0].time == kNoon.addSecs(60));
}

BOOST_AUTO_TEST_CASE(success_at_the_same_or_a_later_stage_clears_the_failure) {
  PageProblems problems;
  problems.record(pageNamed("a.tif"), 3, failure(PageFailureReason::Unexpected), kNoon);
  problems.succeeded(pageNamed("a.tif"), 1);
  BOOST_CHECK_MESSAGE(problems.has(pageNamed("a.tif")), "a success before the failed stage says nothing about it");
  problems.succeeded(pageNamed("a.tif"), 2);
  BOOST_CHECK(problems.has(pageNamed("a.tif")));
  problems.succeeded(pageNamed("a.tif"), 3);
  BOOST_CHECK(!problems.has(pageNamed("a.tif")));

  problems.record(pageNamed("b.tif"), 3, failure(PageFailureReason::Unexpected), kNoon);
  problems.succeeded(pageNamed("b.tif"), 5);
  BOOST_CHECK(!problems.has(pageNamed("b.tif")));
}

BOOST_AUTO_TEST_CASE(success_of_a_page_without_failure_changes_nothing) {
  PageProblems problems;
  problems.record(pageNamed("a.tif"), 3, failure(PageFailureReason::Unexpected), kNoon);
  problems.succeeded(pageNamed("other.tif"), 5);
  BOOST_CHECK(problems.has(pageNamed("a.tif")));
}

BOOST_AUTO_TEST_CASE(problems_come_back_in_the_order_given_not_the_order_recorded) {
  PageProblems problems;
  problems.record(pageNamed("c.tif"), 5, failure(PageFailureReason::TextureFill), kNoon);
  problems.record(pageNamed("a.tif"), 0, failure(PageFailureReason::ScanMissing), kNoon);
  problems.record(pageNamed("b.tif", PageId::LEFT_PAGE), 5, failure(PageFailureReason::WriteFailed), kNoon);
  const std::vector<PageId> order{pageNamed("a.tif"), pageNamed("b.tif", PageId::LEFT_PAGE),
                                  pageNamed("b.tif", PageId::RIGHT_PAGE), pageNamed("c.tif")};
  const auto list = problems.sorted(order);
  BOOST_REQUIRE_EQUAL(list.size(), 3u);
  BOOST_CHECK(list[0].page == pageNamed("a.tif"));
  BOOST_CHECK(list[1].page == pageNamed("b.tif", PageId::LEFT_PAGE));
  BOOST_CHECK(list[2].page == pageNamed("c.tif"));
}

BOOST_AUTO_TEST_CASE(a_page_that_is_not_in_the_order_has_left_the_project) {
  PageProblems problems;
  problems.record(pageNamed("a.tif"), 0, failure(PageFailureReason::ScanMissing), kNoon);
  problems.record(pageNamed("gone.tif"), 0, failure(PageFailureReason::ScanMissing), kNoon);
  BOOST_CHECK_EQUAL(problems.sorted({pageNamed("a.tif")}).size(), 1u);
  BOOST_CHECK(problems.sorted({}).empty());
}

BOOST_AUTO_TEST_CASE(removed_pages_and_clear_forget_their_failures) {
  PageProblems problems;
  problems.record(pageNamed("a.tif"), 0, failure(PageFailureReason::ScanMissing), kNoon);
  problems.record(pageNamed("b.tif"), 0, failure(PageFailureReason::ScanMissing), kNoon);
  problems.record(pageNamed("c.tif"), 5, failure(PageFailureReason::WriteFailed), kNoon);
  problems.removePages({pageNamed("a.tif"), pageNamed("not-there.tif")});
  BOOST_CHECK(!problems.has(pageNamed("a.tif")));
  BOOST_CHECK(problems.has(pageNamed("b.tif")));
  problems.clearReason(PageFailureReason::ScanMissing);
  BOOST_CHECK(!problems.has(pageNamed("b.tif")));
  BOOST_CHECK(problems.has(pageNamed("c.tif")));
  problems.clear();
  BOOST_CHECK(problems.empty());
}

BOOST_AUTO_TEST_CASE(counts_per_reason_cover_only_pages_in_the_project) {
  PageProblems problems;
  problems.record(pageNamed("a.tif"), 0, failure(PageFailureReason::ScanMissing), kNoon);
  problems.record(pageNamed("b.tif"), 0, failure(PageFailureReason::ScanMissing), kNoon);
  problems.record(pageNamed("c.tif"), 5, failure(PageFailureReason::WriteFailed), kNoon);
  problems.record(pageNamed("gone.tif"), 5, failure(PageFailureReason::WriteFailed), kNoon);
  const auto counts = problems.countsByReason({pageNamed("a.tif"), pageNamed("b.tif"), pageNamed("c.tif")});
  BOOST_CHECK_EQUAL(counts.size(), 2u);
  BOOST_CHECK_EQUAL(counts.at(PageFailureReason::ScanMissing), 2);
  BOOST_CHECK_EQUAL(counts.at(PageFailureReason::WriteFailed), 1);
}

BOOST_AUTO_TEST_SUITE_END()
