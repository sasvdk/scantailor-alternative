// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_PAGEPROBLEMS_H_
#define SCANTAILOR_CORE_PAGEPROBLEMS_H_

#include <QDateTime>
#include <map>
#include <set>
#include <unordered_map>
#include <vector>

#include "PageFailure.h"
#include "PageId.h"

// One page that failed: where in the stage chain (0-5), why and when.
struct PageProblem {
  PageId page;
  int stage = 0;
  PageFailure failure;
  QDateTime time;
};

// The latest failure of each page of the open project, for Project info. Kept in memory only: a project that is
// opened again starts without problems and finds them again when its pages are processed.
// Used from the main thread only.
class PageProblems {
 public:
  // The page failed at \p stage. A newer failure replaces the older one of the same page.
  void record(const PageId& page, int stage, const PageFailure& failure, const QDateTime& time);

  // The page got through \p stage. A failure at that stage or an earlier one is over; one at a later stage stays,
  // because this success does not show that the later stage works.
  void succeeded(const PageId& page, int stage);

  void removePages(const std::set<PageId>& pages);
  void clearReason(PageFailureReason reason);
  void clear();

  bool empty() const { return m_problems.empty(); }
  bool has(const PageId& page) const { return m_problems.count(page) != 0; }

  // The problems of the pages in \p order, in that order. A page that is not in \p order has left the project.
  std::vector<PageProblem> sorted(const std::vector<PageId>& order) const;

  // Counts for the pages in \p order, per reason.
  std::map<PageFailureReason, int> countsByReason(const std::vector<PageId>& order) const;

 private:
  struct Entry {
    int stage = 0;
    PageFailure failure;
    QDateTime time;
  };

  std::unordered_map<PageId, Entry> m_problems;
};

#endif
