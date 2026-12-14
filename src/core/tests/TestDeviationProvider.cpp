// SPDX-License-Identifier: GPL-3.0-or-later
// The deviation store behind "highlight deviant pages" and "order by deviation": its
// results, and that worker threads may write while the main thread reads.

#include <DeviationProvider.h>

#include <atomic>
#include <boost/test/unit_test.hpp>
#include <chrono>
#include <cmath>
#include <future>
#include <limits>
#include <thread>
#include <vector>

BOOST_AUTO_TEST_SUITE(DeviationProviderTestSuite)

BOOST_AUTO_TEST_CASE(unknown_key_has_no_deviation) {
  DeviationProvider<int> provider;
  BOOST_CHECK(!provider.isDeviant(1));
  BOOST_CHECK_EQUAL(provider.getDeviationValue(1), -1.0);
}

BOOST_AUTO_TEST_CASE(outlier_is_deviant) {
  DeviationProvider<int> provider;
  for (int key = 0; key < 9; ++key) {
    provider.addOrUpdate(key, 10.0);
  }
  provider.addOrUpdate(9, 100.0);

  BOOST_CHECK(provider.isDeviant(9));
  BOOST_CHECK(!provider.isDeviant(0));
  // The mean is 19: the outlier is 81 away from it, the others 9.
  BOOST_CHECK_CLOSE(provider.getDeviationValue(9), 81.0, 1e-9);
  BOOST_CHECK_CLOSE(provider.getDeviationValue(0), 9.0, 1e-9);
}

BOOST_AUTO_TEST_CASE(results_follow_changes) {
  DeviationProvider<int> provider;
  for (int key = 0; key < 10; ++key) {
    provider.addOrUpdate(key, 10.0);
  }
  BOOST_CHECK(!provider.isDeviant(3));
  BOOST_CHECK_SMALL(provider.getDeviationValue(3), 1e-12);

  // Storing the same value again changes nothing.
  provider.addOrUpdate(3, 10.0);
  BOOST_CHECK(!provider.isDeviant(3));
  BOOST_CHECK_SMALL(provider.getDeviationValue(3), 1e-12);

  // A changed value does. The mean becomes 59.
  provider.addOrUpdate(3, 500.0);
  BOOST_CHECK(provider.isDeviant(3));
  BOOST_CHECK_CLOSE(provider.getDeviationValue(3), 441.0, 1e-9);

  provider.remove(3);
  BOOST_CHECK(!provider.isDeviant(3));
  BOOST_CHECK_EQUAL(provider.getDeviationValue(3), -1.0);
  BOOST_CHECK_SMALL(provider.getDeviationValue(0), 1e-12);

  provider.clear();
  BOOST_CHECK_EQUAL(provider.getDeviationValue(0), -1.0);
}

BOOST_AUTO_TEST_CASE(pages_without_a_value_are_left_out) {
  const double noValue = std::numeric_limits<double>::quiet_NaN();
  DeviationProvider<int> provider;
  provider.addOrUpdate(0, 10.0);
  provider.addOrUpdate(1, 10.0);
  provider.addOrUpdate(2, 10.0);
  provider.addOrUpdate(3, noValue);
  provider.addOrUpdate(3, noValue);

  BOOST_CHECK(!provider.isDeviant(3));
  BOOST_CHECK(provider.isDeviant(3, 1.0, 0.0, true));
  BOOST_CHECK_EQUAL(provider.getDeviationValue(3), -1.0);
  BOOST_CHECK_SMALL(provider.getDeviationValue(0), 1e-12);

  // A page that gets its first value counts from then on. The mean becomes 20.
  provider.addOrUpdate(3, 50.0);
  BOOST_CHECK_CLOSE(provider.getDeviationValue(3), 30.0, 1e-9);
}

BOOST_AUTO_TEST_CASE(value_comes_from_the_callback) {
  DeviationProvider<int> provider([](const int& key) { return key == 7 ? 70.0 : 1.0; });
  for (int key = 0; key < 10; ++key) {
    provider.addOrUpdate(key);
  }
  BOOST_CHECK(provider.isDeviant(7));
  BOOST_CHECK(!provider.isDeviant(1));
}

// The filters call addOrUpdate() under their own mutex, and their callback reads data that
// mutex guards. The store must not hold its own lock during the callback: a reader that
// holds nothing would otherwise wait for a writer that waits for the filter's mutex.
BOOST_AUTO_TEST_CASE(callback_runs_without_the_stores_lock) {
  DeviationProvider<int> provider;
  for (int key = 0; key < 5; ++key) {
    provider.addOrUpdate(key, 1.0);
  }
  bool readerFinished = false;
  provider.setComputeValueByKey([&provider, &readerFinished](const int&) {
    std::future<bool> reader = std::async(std::launch::async, [&provider] { return provider.isDeviant(0); });
    readerFinished = reader.wait_for(std::chrono::seconds(10)) == std::future_status::ready;
    return 2.0;
  });
  provider.addOrUpdate(5);
  BOOST_CHECK(readerFinished);
}

namespace {
void writeAndRemove(DeviationProvider<int>& provider, int writer) {
  // Many distinct keys, so the map grows and reorganizes itself while the reader looks.
  for (int i = 0; i < 20000; ++i) {
    const int key = writer * 100000 + (i % 5000);
    provider.addOrUpdate(key, double(i % 17));
    if (i % 7 == 0) {
      provider.remove(key);
    }
  }
}

void readUntilStopped(const DeviationProvider<int>& provider, const std::atomic<bool>& stop) {
  while (!stop) {
    for (int key = 0; key < 400000; key += 997) {
      provider.isDeviant(key, 1.0, 1.0);
      provider.getDeviationValue(key);
    }
  }
}
}  // namespace

// Workers store values while the main thread asks for them.
BOOST_AUTO_TEST_CASE(writers_and_a_reader_at_the_same_time) {
  DeviationProvider<int> provider;
  std::atomic<bool> stop(false);

  std::vector<std::thread> writers;
  for (int writer = 0; writer < 4; ++writer) {
    writers.emplace_back(writeAndRemove, std::ref(provider), writer);
  }
  std::thread reader(readUntilStopped, std::cref(provider), std::cref(stop));

  for (std::thread& writer : writers) {
    writer.join();
  }
  stop = true;
  reader.join();

  // Each writer leaves its last 5000 values behind, apart from the removed ones: the
  // store is still whole and answers.
  provider.addOrUpdate(-1, 3.0);
  BOOST_CHECK_GE(provider.getDeviationValue(-1), 0.0);
  BOOST_CHECK(provider.getDeviationValue(100000 + 2) >= 0.0);
}

BOOST_AUTO_TEST_SUITE_END()
