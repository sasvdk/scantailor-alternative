// SPDX-License-Identifier: GPL-3.0-or-later

#include <SystemInfoParsing.h>

#include <boost/test/unit_test.hpp>
#include <limits>

BOOST_AUTO_TEST_SUITE(SystemInfoParsingTestSuite)

BOOST_AUTO_TEST_CASE(meminfo_total_and_available_are_read_in_bytes) {
  const QString text
      = "MemTotal:       16314224 kB\n"
        "MemFree:          812340 kB\n"
        "MemAvailable:    9876544 kB\n"
        "Buffers:          123456 kB\n"
        "SwapTotal:       2097148 kB\n";
  const sysinfo::MemInfo info = sysinfo::parseMemInfo(text);
  BOOST_CHECK_EQUAL(info.totalBytes, uint64_t(16314224) * 1024);
  BOOST_CHECK_EQUAL(info.availableBytes, uint64_t(9876544) * 1024);
}

BOOST_AUTO_TEST_CASE(meminfo_missing_fields_give_zero) {
  const sysinfo::MemInfo old = sysinfo::parseMemInfo("MemTotal:        2048000 kB\nMemFree: 1000 kB\n");
  BOOST_CHECK_EQUAL(old.totalBytes, uint64_t(2048000) * 1024);
  BOOST_CHECK_EQUAL(old.availableBytes, 0u);
  const sysinfo::MemInfo none = sysinfo::parseMemInfo(QString());
  BOOST_CHECK_EQUAL(none.totalBytes, 0u);
  BOOST_CHECK_EQUAL(none.availableBytes, 0u);
}

BOOST_AUTO_TEST_CASE(meminfo_does_not_confuse_similar_names) {
  const sysinfo::MemInfo info = sysinfo::parseMemInfo("MemTotalX: 5 kB\nMemAvailableSoon: 6 kB\nMemTotal: abc kB\n");
  BOOST_CHECK_EQUAL(info.totalBytes, 0u);
  BOOST_CHECK_EQUAL(info.availableBytes, 0u);
}

BOOST_AUTO_TEST_CASE(process_status_adds_anonymous_memory_and_swap) {
  const QString text
      = "Name:\tscantailor\n"
        "VmPeak:\t 4000000 kB\n"
        "VmRSS:\t  900000 kB\n"
        "RssAnon:\t  700000 kB\n"
        "RssFile:\t  190000 kB\n"
        "VmSwap:\t   50000 kB\n"
        "Threads:\t8\n";
  BOOST_CHECK_EQUAL(sysinfo::parseProcessStatus(text), uint64_t(750000) * 1024);
}

BOOST_AUTO_TEST_CASE(process_status_missing_fields_count_as_zero) {
  BOOST_CHECK_EQUAL(sysinfo::parseProcessStatus("RssAnon:\t  700000 kB\n"), uint64_t(700000) * 1024);
  BOOST_CHECK_EQUAL(sysinfo::parseProcessStatus("VmSwap:\t 10 kB\n"), uint64_t(10) * 1024);
  BOOST_CHECK_EQUAL(sysinfo::parseProcessStatus("Name:\tx\n"), 0u);
  BOOST_CHECK_EQUAL(sysinfo::parseProcessStatus(QString()), 0u);
}

BOOST_AUTO_TEST_CASE(mac_pages_become_bytes) {
  // Apple silicon: 16 KiB pages. 1000 free of which 100 speculative, 2000 inactive, 300 purgeable.
  BOOST_CHECK_EQUAL(sysinfo::availableBytesFromPages(16384, 1000, 2000, 300, 100), uint64_t(3300) * 16384);
  BOOST_CHECK_EQUAL(sysinfo::availableBytesFromPages(4096, 0, 0, 0, 0), 0u);
}

BOOST_AUTO_TEST_CASE(mac_pages_never_wrap_around) {
  const uint64_t largest = std::numeric_limits<uint64_t>::max();
  BOOST_CHECK_EQUAL(sysinfo::availableBytesFromPages(4096, largest, largest, largest, 0), largest);
  BOOST_CHECK_EQUAL(sysinfo::availableBytesFromPages(largest, 2, 0, 0, 0), largest);
  // More speculative than free pages (inconsistent counters): no negative number.
  BOOST_CHECK_EQUAL(sysinfo::availableBytesFromPages(4096, 10, 0, 0, 30), uint64_t(30) * 4096);
}

BOOST_AUTO_TEST_CASE(hyperthreaded_cpu_counts_each_core_once) {
  const QStringList lists{"0,4", "1,5", "2,6", "3,7", "0,4", "1,5", "2,6", "3,7"};
  BOOST_CHECK_EQUAL(sysinfo::countDistinctCoreLists(lists), 4);
  BOOST_CHECK_EQUAL(sysinfo::countDistinctCoreLists({"0-1", "0-1", "2-3", "2-3"}), 2);
}

BOOST_AUTO_TEST_CASE(cpu_without_hyperthreading_counts_every_processor) {
  BOOST_CHECK_EQUAL(sysinfo::countDistinctCoreLists({"0", "1", "2", "3"}), 4);
}

BOOST_AUTO_TEST_CASE(core_lists_without_content_mean_unknown) {
  BOOST_CHECK_EQUAL(sysinfo::countDistinctCoreLists(QStringList()), 0);
  BOOST_CHECK_EQUAL(sysinfo::countDistinctCoreLists({"", "  "}), 0);
  BOOST_CHECK_EQUAL(sysinfo::countDistinctCoreLists({"0,2", "", "0,2", "1,3"}), 2);
}

BOOST_AUTO_TEST_SUITE_END()
