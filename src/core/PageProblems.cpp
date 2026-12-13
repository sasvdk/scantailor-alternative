// SPDX-License-Identifier: GPL-3.0-or-later
#include "PageProblems.h"

void PageProblems::record(const PageId& page, const int stage, const PageFailure& failure, const QDateTime& time) {
  if (!failure.failed()) {
    return;
  }
  m_problems[page] = Entry{stage, failure, time};
}

void PageProblems::succeeded(const PageId& page, const int stage) {
  const auto found = m_problems.find(page);
  if (found != m_problems.end() && found->second.stage <= stage) {
    m_problems.erase(found);
  }
}

void PageProblems::removePages(const std::set<PageId>& pages) {
  for (const PageId& page : pages) {
    m_problems.erase(page);
  }
}

void PageProblems::clearReason(const PageFailureReason reason) {
  for (auto it = m_problems.begin(); it != m_problems.end();) {
    it = it->second.failure.reason == reason ? m_problems.erase(it) : std::next(it);
  }
}

void PageProblems::clear() {
  m_problems.clear();
}

std::vector<PageProblem> PageProblems::sorted(const std::vector<PageId>& order) const {
  std::vector<PageProblem> result;
  if (m_problems.empty()) {
    return result;
  }
  for (const PageId& page : order) {
    const auto found = m_problems.find(page);
    if (found != m_problems.end()) {
      result.push_back(PageProblem{page, found->second.stage, found->second.failure, found->second.time});
    }
  }
  return result;
}

std::map<PageFailureReason, int> PageProblems::countsByReason(const std::vector<PageId>& order) const {
  std::map<PageFailureReason, int> counts;
  for (const PageProblem& problem : sorted(order)) {
    ++counts[problem.failure.reason];
  }
  return counts;
}
