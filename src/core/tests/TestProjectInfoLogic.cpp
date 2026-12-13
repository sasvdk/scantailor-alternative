// SPDX-License-Identifier: GPL-3.0-or-later

#include <ImageId.h>
#include <PageId.h>
#include <ProjectInfoLogic.h>

#include <QDateTime>
#include <QFile>
#include <QTemporaryDir>
#include <boost/test/unit_test.hpp>
#include <vector>

#include "EnglishTextFixture.h"

namespace {
using Logic = ProjectInfoLogic;

PageProblem problem(const char* file,
                    const PageFailureReason reason,
                    const PageId::SubPage sub = PageId::SINGLE_PAGE,
                    const int stage = 5) {
  PageProblem result;
  result.page = PageId(ImageId(QString::fromLatin1(file)), sub);
  result.stage = stage;
  result.failure = PageFailure{reason, QString()};
  return result;
}

std::vector<PageProblem> manyProblems(const int count, const PageFailureReason reason) {
  std::vector<PageProblem> list;
  for (int index = 0; index < count; ++index) {
    list.push_back(problem(QByteArray("page-" + QByteArray::number(index) + ".tif").constData(), reason));
  }
  return list;
}

QString joined(const std::vector<Logic::TextPart>& parts) {
  QStringList texts;
  for (const auto& part : parts) {
    texts << part.text;
  }
  return texts.join(QStringLiteral(" · "));
}
}  // namespace

BOOST_FIXTURE_TEST_SUITE(ProjectInfoLogicTestSuite, EnglishTextFixture)

BOOST_AUTO_TEST_CASE(counts_keep_failed_pages_out_of_not_up_to_date) {
  const auto counts = Logic::outputCounts(112, 106, 3);
  BOOST_CHECK(counts.known);
  BOOST_CHECK_EQUAL(counts.current, 106);
  BOOST_CHECK_EQUAL(counts.failed, 3);
  BOOST_CHECK_EQUAL(counts.stale, 3);
  BOOST_CHECK_EQUAL(counts.current + counts.stale + counts.failed, counts.pages);
}

BOOST_AUTO_TEST_CASE(counts_never_exceed_the_pages_that_are_not_up_to_date) {
  const auto counts = Logic::outputCounts(10, 9, 4);
  BOOST_CHECK_EQUAL(counts.failed, 1);
  BOOST_CHECK_EQUAL(counts.stale, 0);
}

BOOST_AUTO_TEST_CASE(unknown_output_state_is_not_reported_as_stale) {
  const auto counts = Logic::outputCounts(10, -1, 2);
  BOOST_CHECK(!counts.known);
  BOOST_CHECK_EQUAL(counts.stale, 0);
  BOOST_CHECK_EQUAL(counts.failed, 2);
}

BOOST_AUTO_TEST_CASE(status_line_is_calm_when_nothing_needs_attention) {
  auto parts = Logic::statusParts(Logic::outputCounts(126, 126, 0), true, false);
  BOOST_REQUIRE_EQUAL(parts.size(), 1u);
  BOOST_CHECK(parts[0].text == "All 126 pages up to date");
  BOOST_CHECK(parts[0].severity == Logic::Severity::Normal);

  parts = Logic::statusParts(Logic::outputCounts(126, 126, 0), false, false);
  BOOST_CHECK(joined(parts) == "All 126 pages up to date · not saved yet");
  BOOST_CHECK(parts[1].severity == Logic::Severity::Normal);
}

BOOST_AUTO_TEST_CASE(status_line_names_only_what_needs_attention) {
  auto parts = Logic::statusParts(Logic::outputCounts(112, 106, 3), true, true);
  BOOST_CHECK(joined(parts) == "Unsaved changes · 3 pages failed · 3 not up to date");
  BOOST_REQUIRE_EQUAL(parts.size(), 3u);
  BOOST_CHECK(parts[0].severity == Logic::Severity::Warning);
  BOOST_CHECK(parts[1].severity == Logic::Severity::Error);
  BOOST_CHECK(parts[2].severity == Logic::Severity::Warning);

  parts = Logic::statusParts(Logic::outputCounts(10, 9, 1), true, false);
  BOOST_CHECK(joined(parts) == "1 page failed");
  parts = Logic::statusParts(Logic::outputCounts(10, 9, 0), true, false);
  BOOST_CHECK(joined(parts) == "1 not up to date");
}

BOOST_AUTO_TEST_CASE(a_project_without_file_has_no_unsaved_changes_to_report) {
  const auto parts = Logic::statusParts(Logic::outputCounts(5, 5, 0), false, true);
  BOOST_CHECK(joined(parts) == "All 5 pages up to date · not saved yet");
}

BOOST_AUTO_TEST_CASE(status_line_without_output_state_counts_pages_only) {
  BOOST_CHECK(joined(Logic::statusParts(Logic::outputCounts(5, -1, 0), true, false)) == "5 pages");
  BOOST_CHECK(joined(Logic::statusParts(Logic::outputCounts(1, 1, 0), true, false)) == "The page is up to date");
}

BOOST_AUTO_TEST_CASE(output_row_shows_the_count_and_only_the_parts_that_exist) {
  BOOST_CHECK(joined(Logic::outputRowParts(Logic::outputCounts(112, 112, 0), 112)) == "112 / 112");
  auto parts = Logic::outputRowParts(Logic::outputCounts(112, 106, 3), 110);
  BOOST_CHECK(joined(parts) == "106 / 112 · 3 not up to date · 3 failed");
  BOOST_REQUIRE_EQUAL(parts.size(), 3u);
  BOOST_CHECK(parts[0].severity == Logic::Severity::Normal);
  BOOST_CHECK(parts[1].severity == Logic::Severity::Warning);
  BOOST_CHECK(parts[2].severity == Logic::Severity::Error);
  BOOST_CHECK(joined(Logic::outputRowParts(Logic::outputCounts(112, 112, 0), 112)).indexOf("failed") < 0);
  // The up-to-date test did not run: the number of exported pages, as before.
  BOOST_CHECK(joined(Logic::outputRowParts(Logic::outputCounts(112, -1, 0), 100)) == "100 / 112");
}

BOOST_AUTO_TEST_CASE(bar_parts_add_up_to_the_bar_when_every_page_is_in_a_part) {
  const auto widths = Logic::barWidths(112, 106, 3, 3, 200);
  BOOST_CHECK_EQUAL(widths.current + widths.stale + widths.failed, 200);
  BOOST_CHECK(widths.current > widths.stale);
  BOOST_CHECK(widths.stale >= 1 && widths.failed >= 1);
}

BOOST_AUTO_TEST_CASE(a_single_part_bar_fills_in_proportion) {
  BOOST_CHECK_EQUAL(Logic::barWidths(126, 126, 0, 0, 300).current, 300);
  BOOST_CHECK_EQUAL(Logic::barWidths(126, 63, 0, 0, 300).current, 150);
  BOOST_CHECK_EQUAL(Logic::barWidths(126, 0, 0, 0, 300).current, 0);
}

BOOST_AUTO_TEST_CASE(a_part_with_pages_is_never_invisible_and_the_bar_is_not_full_while_a_page_is_missing) {
  const auto failedOnly = Logic::barWidths(1000, 0, 0, 1, 200);
  BOOST_CHECK_EQUAL(failedOnly.failed, 1);
  const auto almost = Logic::barWidths(1000, 999, 0, 0, 200);
  BOOST_CHECK_EQUAL(almost.current, 199);
  const auto oneFailed = Logic::barWidths(1000, 998, 0, 1, 200);
  BOOST_CHECK_EQUAL(oneFailed.failed, 1);
  BOOST_CHECK_MESSAGE(oneFailed.current + oneFailed.failed <= 199, "a missing page leaves the track visible");
}

BOOST_AUTO_TEST_CASE(bar_arithmetic_survives_odd_input) {
  BOOST_CHECK_EQUAL(Logic::barWidths(0, 0, 0, 0, 200).current, 0);
  BOOST_CHECK_EQUAL(Logic::barWidths(10, 5, 0, 0, 0).current, 0);
  const auto clamped = Logic::barWidths(100, 200, 50, 50, 100);
  BOOST_CHECK_EQUAL(clamped.current, 100);
  BOOST_CHECK_EQUAL(clamped.stale + clamped.failed, 0);
  const auto negative = Logic::barWidths(100, -5, -5, 10, 100);
  BOOST_CHECK_EQUAL(negative.current + negative.stale, 0);
  BOOST_CHECK_EQUAL(negative.failed, 10);
}

BOOST_AUTO_TEST_CASE(bar_never_overshoots_for_any_split) {
  for (int total = 1; total <= 40; ++total) {
    for (int current = 0; current <= total; ++current) {
      for (int stale = 0; stale + current <= total; ++stale) {
        const int failed = total - current - stale;
        const auto widths = Logic::barWidths(total, current, stale, failed, 97);
        BOOST_REQUIRE_MESSAGE(widths.current + widths.stale + widths.failed == 97,
                              "total " << total << " current " << current << " stale " << stale);
      }
    }
  }
}

BOOST_AUTO_TEST_CASE(up_to_ten_failed_pages_are_listed_one_by_one) {
  const auto rows = Logic::groupProblems(manyProblems(10, PageFailureReason::WriteFailed));
  BOOST_REQUIRE_EQUAL(rows.size(), 10u);
  for (const auto& row : rows) {
    BOOST_CHECK(!row.grouped);
    BOOST_CHECK_EQUAL(row.pages.size(), 1u);
  }
  BOOST_CHECK(rows.front().pages.front().page == problem("page-0.tif", PageFailureReason::None).page);
}

BOOST_AUTO_TEST_CASE(more_than_ten_failed_pages_are_grouped_by_reason) {
  auto list = manyProblems(8, PageFailureReason::TextureFill);
  const auto others = manyProblems(5, PageFailureReason::ScanMissing);
  list.insert(list.begin() + 2, others.begin(), others.end());
  const auto rows = Logic::groupProblems(list);
  BOOST_REQUIRE_EQUAL(rows.size(), 2u);
  BOOST_CHECK(rows[0].reason == PageFailureReason::ScanMissing);
  BOOST_CHECK(rows[1].reason == PageFailureReason::TextureFill);
  BOOST_CHECK(rows[0].grouped && rows[1].grouped);
  BOOST_CHECK_EQUAL(rows[0].pages.size(), 5u);
  BOOST_CHECK_EQUAL(rows[1].pages.size(), 8u);
  BOOST_CHECK_MESSAGE(rows[1].pages[0].page == list[0].page && rows[1].pages[2].page == list[7].page,
                      "pages of a group stay in project order");
}

BOOST_AUTO_TEST_CASE(no_failed_pages_make_no_rows) {
  BOOST_CHECK(Logic::groupProblems({}).empty());
}

BOOST_AUTO_TEST_CASE(every_reason_has_words_and_the_right_fix) {
  const auto failure = [](const PageFailureReason reason) { return PageFailure{reason, QString()}; };
  BOOST_CHECK(Logic::fixFor(failure(PageFailureReason::ScanMissing)) == Logic::Fix::Relink);
  BOOST_CHECK(Logic::fixFor(failure(PageFailureReason::PaperBackgroundMissing)) == Logic::Fix::ChooseBackground);
  BOOST_CHECK(Logic::fixFor(failure(PageFailureReason::TextureFill)) == Logic::Fix::OpenFillZones);
  BOOST_CHECK(Logic::fixFor(failure(PageFailureReason::WriteFailed)) == Logic::Fix::OpenFolder);
  BOOST_CHECK(Logic::fixFor(failure(PageFailureReason::Unexpected)) == Logic::Fix::None);
  for (const auto reason :
       {PageFailureReason::ScanMissing, PageFailureReason::PaperBackgroundMissing, PageFailureReason::TextureFill,
        PageFailureReason::WriteFailed, PageFailureReason::Unexpected}) {
    BOOST_CHECK(!Logic::reasonText(reason).isEmpty());
  }
  BOOST_CHECK(Logic::opensFillZones(PageFailureReason::TextureFill));
  BOOST_CHECK(!Logic::opensFillZones(PageFailureReason::WriteFailed));
}

BOOST_AUTO_TEST_CASE(a_background_that_is_named_but_gone_is_relinked_and_one_that_is_there_is_chosen_again) {
  QTemporaryDir folder;
  BOOST_REQUIRE(folder.isValid());
  const QString present = folder.filePath(QStringLiteral("cream.png"));
  QFile file(present);
  BOOST_REQUIRE(file.open(QIODevice::WriteOnly));
  file.close();
  const auto missing = PageFailure{PageFailureReason::PaperBackgroundMissing, folder.filePath("gone/cream.png")};
  BOOST_CHECK(Logic::fixFor(missing) == Logic::Fix::Relink);
  // There, but unreadable: relinking cannot help.
  BOOST_CHECK(Logic::fixFor(PageFailure{PageFailureReason::PaperBackgroundMissing, present})
              == Logic::Fix::ChooseBackground);
}

BOOST_AUTO_TEST_CASE(the_project_warning_offers_relink_for_missing_scans_or_backgrounds) {
  BOOST_CHECK(!Logic::warningOffersRelink({}, {}));
  BOOST_CHECK(Logic::warningOffersRelink({"a.tif"}, {}));
  BOOST_CHECK(Logic::warningOffersRelink({}, {"cream.psd"}));
}

BOOST_AUTO_TEST_CASE(page_names_show_the_file_and_the_side_of_a_split_page) {
  BOOST_CHECK(Logic::pageName(PageId(ImageId(QStringLiteral("C:/scans/page-004.tif")))) == "page-004.tif");
  BOOST_CHECK(Logic::pageName(PageId(ImageId(QStringLiteral("C:/scans/page-004.tif")), PageId::LEFT_PAGE))
              == "page-004.tif (L)");
  BOOST_CHECK(Logic::pageName(PageId(ImageId(QStringLiteral("C:/scans/page-004.tif")), PageId::RIGHT_PAGE))
              == "page-004.tif (R)");
  BOOST_CHECK(Logic::pageName(PageId(ImageId(QStringLiteral("C:/scans/book.tif"), 3))) == "book.tif [3]");
}

BOOST_AUTO_TEST_CASE(detail_line_joins_stage_and_detail) {
  BOOST_CHECK(Logic::detailLine("Output", "C:\\paper.png") == "Output · C:\\paper.png");
  BOOST_CHECK(Logic::detailLine("Output", QString()) == "Output");
}

BOOST_AUTO_TEST_CASE(a_value_that_starts_a_field_begins_with_a_capital) {
  BOOST_CHECK(Logic::asFieldStart("today 17:56") == "Today 17:56");
  BOOST_CHECK(Logic::asFieldStart("yesterday 9:05") == "Yesterday 9:05");
  BOOST_CHECK(Logic::asFieldStart("12-12-26 17:56") == "12-12-26 17:56");
  BOOST_CHECK(Logic::asFieldStart(QString::fromUtf8("сегодня 17:56")) == QString::fromUtf8("Сегодня 17:56"));
  BOOST_CHECK(Logic::asFieldStart(QString()).isEmpty());
}

BOOST_AUTO_TEST_CASE(the_window_shows_a_file_name_and_names_a_missing_background_once) {
  BOOST_CHECK(Logic::shortDetail("C:/paper/cream.psd") == "cream.psd");
  BOOST_CHECK(Logic::shortDetail(QString()).isEmpty());
  std::vector<PageProblem> problems(1);
  problems[0].failure = PageFailure{PageFailureReason::PaperBackgroundMissing, "C:/paper/cream.psd"};
  const QStringList rest = Logic::backgroundsNotListed({"cream.psd", "gray.psd"}, problems);
  BOOST_CHECK(rest == QStringList{"gray.psd"});
  problems[0].failure.reason = PageFailureReason::WriteFailed;
  BOOST_CHECK(Logic::backgroundsNotListed({"cream.psd"}, problems) == QStringList{"cream.psd"});
}

BOOST_AUTO_TEST_CASE(a_group_row_names_the_first_pages_and_counts_all) {
  Logic::ProblemRow row;
  row.reason = PageFailureReason::TextureFill;
  row.grouped = true;
  row.pages = manyProblems(12, PageFailureReason::TextureFill);
  BOOST_CHECK(Logic::groupPagesText(row) == "12 pages: page-0.tif, page-1.tif, page-2.tif, …");
  const QString decorated = Logic::groupPagesText(
      row, [](const PageProblem&, const QString& name) { return QStringLiteral("[") + name + QStringLiteral("]"); });
  BOOST_CHECK(decorated == "12 pages: [page-0.tif], [page-1.tif], [page-2.tif], …");
  row.pages.resize(2);
  BOOST_CHECK(Logic::groupPagesText(row) == "2 pages: page-0.tif, page-1.tif");
}

BOOST_AUTO_TEST_CASE(kept_files_text_agrees_with_the_count) {
  BOOST_CHECK(Logic::keptFilesText(1) == "1 file in the output folder was kept because STA did not write it.");
  BOOST_CHECK(Logic::keptFilesText(4) == "4 files in the output folder were kept because STA did not write them.");
}

BOOST_AUTO_TEST_SUITE_END()
