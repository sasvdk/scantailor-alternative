// SPDX-License-Identifier: GPL-3.0-or-later
#include <FacingPagesLayout.h>

#include <boost/test/unit_test.hpp>
#include <chrono>
#include <cmath>

namespace {
constexpr double kSpacing = 3;
constexpr double kEdgeMargin = 13;
constexpr double kGutter = 5;
constexpr double kEpsilon = 1e-9;

FacingPagesLayout::Input makeInput(const int count, const double panelWidth, const bool rightToLeft = false) {
  FacingPagesLayout::Input input;
  input.sizes.assign(size_t(count), QSizeF(100, 140));
  input.panelWidth = panelWidth;
  input.spacing = kSpacing;
  input.edgeMargin = kEdgeMargin;
  input.gutter = kGutter;
  input.rightToLeft = rightToLeft;
  return input;
}

double rightEdge(const FacingPagesLayout::Result& result, const FacingPagesLayout::Input& input, const size_t page) {
  return result.positions[page].x() + input.sizes[page].width();
}
}  // namespace

BOOST_AUTO_TEST_SUITE(FacingPagesLayoutTestSuite)

BOOST_AUTO_TEST_CASE(no_pages) {
  const auto result = FacingPagesLayout::compute(makeInput(0, 400));
  BOOST_CHECK(result.positions.empty());
  BOOST_CHECK(result.spine.empty());
  BOOST_CHECK_EQUAL(result.sceneSize.width(), 400);
  BOOST_CHECK_EQUAL(result.sceneSize.height(), 0);
}

BOOST_AUTO_TEST_CASE(one_page_stands_alone_on_the_right_without_a_spine_line) {
  const auto input = makeInput(1, 400);
  const auto result = FacingPagesLayout::compute(input);
  BOOST_REQUIRE_EQUAL(result.positions.size(), 1u);
  BOOST_CHECK_GT(result.positions[0].x(), result.spineX);
  BOOST_CHECK_CLOSE(result.positions[0].x(), result.spineX + kGutter / 2, kEpsilon);
  BOOST_CHECK_EQUAL(result.positions[0].y(), kSpacing);
  BOOST_CHECK(result.spine.empty());
  BOOST_CHECK_EQUAL(result.sceneSize.height(), kSpacing + 140);
}

BOOST_AUTO_TEST_CASE(two_pages_second_is_alone_on_the_left) {
  const auto input = makeInput(2, 400);
  const auto result = FacingPagesLayout::compute(input);
  BOOST_REQUIRE_EQUAL(result.positions.size(), 2u);
  BOOST_CHECK_CLOSE(rightEdge(result, input, 1), result.spineX - kGutter / 2, kEpsilon);
  BOOST_CHECK_EQUAL(result.positions[1].y(), kSpacing + 140 + kSpacing);
  BOOST_CHECK(result.spine.empty());
}

BOOST_AUTO_TEST_CASE(odd_count_ends_with_a_full_spread) {
  const auto input = makeInput(5, 400);
  const auto result = FacingPagesLayout::compute(input);
  // Page 1 alone, then 2|3 and 4|5.
  BOOST_CHECK_EQUAL(result.positions[1].y(), result.positions[2].y());
  BOOST_CHECK_EQUAL(result.positions[3].y(), result.positions[4].y());
  BOOST_CHECK_LT(result.positions[1].x(), result.spineX);
  BOOST_CHECK_GT(result.positions[2].x(), result.spineX);
  BOOST_CHECK_LT(result.positions[3].x(), result.spineX);
  BOOST_CHECK_GT(result.positions[4].x(), result.spineX);
  BOOST_REQUIRE_EQUAL(result.spine.size(), 1u);
  BOOST_CHECK_EQUAL(result.spine[0].top, result.positions[1].y());
  BOOST_CHECK_EQUAL(result.spine[0].bottom, result.positions[4].y() + 140);
}

BOOST_AUTO_TEST_CASE(even_count_ends_with_a_lone_page_on_the_left) {
  const auto input = makeInput(6, 400);
  const auto result = FacingPagesLayout::compute(input);
  BOOST_CHECK_LT(result.positions[5].x(), result.spineX);
  BOOST_CHECK_GT(result.positions[5].y(), result.positions[4].y());
  BOOST_REQUIRE_EQUAL(result.spine.size(), 1u);
  BOOST_CHECK_EQUAL(result.spine[0].bottom, result.positions[4].y() + 140);
  BOOST_CHECK_EQUAL(result.sceneSize.height(), result.positions[5].y() + 140);
}

BOOST_AUTO_TEST_CASE(pages_of_a_spread_touch_the_spine_whatever_their_width) {
  auto input = makeInput(3, 500);
  input.sizes[1] = QSizeF(60, 100);
  input.sizes[2] = QSizeF(130, 160);
  const auto result = FacingPagesLayout::compute(input);
  BOOST_CHECK_CLOSE(rightEdge(result, input, 1), result.spineX - kGutter / 2, kEpsilon);
  BOOST_CHECK_CLOSE(result.positions[2].x(), result.spineX + kGutter / 2, kEpsilon);
  // The row is as tall as the taller page, and both pages start at its top.
  BOOST_CHECK_EQUAL(result.positions[1].y(), result.positions[2].y());
  BOOST_CHECK_EQUAL(result.sceneSize.height(), result.positions[1].y() + 160);
}

BOOST_AUTO_TEST_CASE(right_to_left_mirrors_the_list) {
  const auto input = makeInput(5, 400, true);
  const auto result = FacingPagesLayout::compute(input);
  // Page 1 alone on the left, then 3|2 and 5|4.
  BOOST_CHECK_LT(result.positions[0].x(), result.spineX);
  BOOST_CHECK_GT(result.positions[1].x(), result.spineX);
  BOOST_CHECK_LT(result.positions[2].x(), result.spineX);
  BOOST_CHECK_GT(result.positions[3].x(), result.spineX);
  BOOST_CHECK_LT(result.positions[4].x(), result.spineX);
  BOOST_CHECK_EQUAL(result.positions[1].y(), result.positions[2].y());
}

BOOST_AUTO_TEST_CASE(right_to_left_is_the_mirror_image_of_left_to_right_for_equal_pages) {
  const auto left = makeInput(8, 401);
  const auto right = makeInput(8, 401, true);
  const auto a = FacingPagesLayout::compute(left);
  const auto b = FacingPagesLayout::compute(right);
  for (size_t page = 0; page < 8; ++page) {
    const double mirrored = 2 * a.spineX - (a.positions[page].x() + 100);
    BOOST_CHECK_CLOSE(b.positions[page].x(), mirrored, kEpsilon);
    BOOST_CHECK_EQUAL(b.positions[page].y(), a.positions[page].y());
  }
}

BOOST_AUTO_TEST_CASE(the_spine_sits_on_a_half_pixel_with_whole_pixels_around_it) {
  for (const double panel : {300.0, 301.0, 417.0}) {
    const auto result = FacingPagesLayout::compute(makeInput(4, panel));
    BOOST_CHECK_CLOSE(result.spineX - std::floor(result.spineX), 0.5, kEpsilon);
    BOOST_CHECK_SMALL(result.positions[2].x() - std::floor(result.positions[2].x()), kEpsilon);
  }
}

BOOST_AUTO_TEST_CASE(panel_too_narrow_keeps_sizes_and_widens_the_scene) {
  const auto input = makeInput(4, 150);
  const auto result = FacingPagesLayout::compute(input);
  BOOST_CHECK_GT(result.sceneSize.width(), 150);
  // Both columns lie inside the scene and inside its left edge.
  BOOST_CHECK_GE(result.positions[1].x(), kEdgeMargin - kEpsilon);
  BOOST_CHECK_LE(rightEdge(result, input, 2) + kEdgeMargin, result.sceneSize.width() + kEpsilon);
  BOOST_CHECK_CLOSE(rightEdge(result, input, 1), result.spineX - kGutter / 2, kEpsilon);
}

BOOST_AUTO_TEST_CASE(wide_panel_centers_the_spine_and_spans_the_panel) {
  const auto result = FacingPagesLayout::compute(makeInput(4, 800));
  BOOST_CHECK_CLOSE(result.spineX, 400.5, kEpsilon);
  BOOST_CHECK_EQUAL(result.sceneSize.width(), 800);
}

BOOST_AUTO_TEST_CASE(ten_thousand_pages_within_a_time_budget) {
  const auto input = makeInput(10000, 600);
  const auto start = std::chrono::steady_clock::now();
  const auto result = FacingPagesLayout::compute(input);
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
  BOOST_REQUIRE_EQUAL(result.positions.size(), 10000u);
  BOOST_CHECK_LT(elapsed.count(), 500);
  // One unbroken run of spreads, not one segment per row.
  BOOST_CHECK_EQUAL(result.spine.size(), 1u);
  BOOST_CHECK_GT(result.sceneSize.height(), 10000 / 2 * 140);
}

BOOST_AUTO_TEST_SUITE_END()
