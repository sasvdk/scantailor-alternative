// SPDX-License-Identifier: GPL-3.0-or-later

#include <Utils.h>

#include <QString>
#include <boost/test/unit_test.hpp>

using core::Utils;

BOOST_AUTO_TEST_SUITE(FormatFileSizeTestSuite)

BOOST_AUTO_TEST_CASE(unknown_and_empty_sizes) {
  BOOST_CHECK(Utils::formatFileSize(-1) == "?");
  BOOST_CHECK(Utils::formatFileSize(0) == "0 KB");
}

BOOST_AUTO_TEST_CASE(kilobytes_round_down_but_never_show_zero) {
  BOOST_CHECK(Utils::formatFileSize(1) == "1 KB");
  BOOST_CHECK(Utils::formatFileSize(1023) == "1 KB");
  BOOST_CHECK(Utils::formatFileSize(5 * 1024 + 900) == "5 KB");
  BOOST_CHECK(Utils::formatFileSize(1024LL * 1024 - 1) == "1023 KB");
}

BOOST_AUTO_TEST_CASE(megabytes_show_a_decimal_below_100_mb) {
  const qint64 mb = 1024LL * 1024;
  BOOST_CHECK(Utils::formatFileSize(mb) == "1.0 MB");
  BOOST_CHECK(Utils::formatFileSize(12 * mb + 4 * mb / 10) == "12.4 MB");
  BOOST_CHECK(Utils::formatFileSize(100 * mb - 1) == "100.0 MB");
  BOOST_CHECK(Utils::formatFileSize(100 * mb) == "100 MB");
  BOOST_CHECK(Utils::formatFileSize(245 * mb + 3 * mb / 10) == "245 MB");
}

BOOST_AUTO_TEST_CASE(gigabytes_show_two_decimals) {
  const qint64 gb = 1024LL * 1024 * 1024;
  BOOST_CHECK(Utils::formatFileSize(gb) == "1.00 GB");
  BOOST_CHECK(Utils::formatFileSize(gb + gb / 4) == "1.25 GB");
}

BOOST_AUTO_TEST_CASE(terabytes_take_over_from_1024_gigabytes) {
  const qint64 gb = 1024LL * 1024 * 1024;
  BOOST_CHECK(Utils::formatFileSize(1024 * gb - 1) == "1024.00 GB");  // rounds up, still below one terabyte
  BOOST_CHECK(Utils::formatFileSize(1024 * gb) == "1.00 TB");
  BOOST_CHECK(Utils::formatFileSize(2328 * gb + 61 * gb / 100) == "2.27 TB");
  BOOST_CHECK(Utils::formatFileSize(1024 * 1024 * gb) == "1024.00 TB");
}

BOOST_AUTO_TEST_SUITE_END()
