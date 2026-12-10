// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_DESKEW_SETTINGS_H_
#define SCANTAILOR_DESKEW_SETTINGS_H_

#include <DeviationProvider.h>

#include <QMutex>
#include <unordered_set>
#include <memory>
#include <optional>
#include <set>
#include <unordered_map>

#include "NonCopyable.h"
#include "PageId.h"
#include "Params.h"

class AbstractRelinker;

namespace deskew {
class Settings {
  DECLARE_NON_COPYABLE(Settings)

 public:
  Settings();

  virtual ~Settings();

  void clear();

  void performRelinking(const AbstractRelinker& relinker);

  void setPageParams(const PageId& pageId, const Params& params);

  void clearPageParams(const PageId& pageId);

  std::unique_ptr<Params> getPageParams(const PageId& pageId) const;

  bool isParamsNull(const PageId& pageId) const;

  const DeviationProvider<PageId>& deviationProvider() const;

  void setAlgoContentBased(bool contentBased);

  bool algoContentBased() const;

  void setPendingAutoOblique(const PageId& pageId, bool enabled);

  /** The automatic-oblique choice for a page whose settings were cleared; kept until

   *  the page has settings again, so a cancelled run cannot lose it. */

  std::optional<bool> pendingAutoOblique(const PageId& pageId) const;

  /** After "Measure from top page edge" changes (1.0.87): every page in Auto rotation is
   *  measured once more on its next processing. Auto is otherwise measured only once. */
  void markAutoPagesForRemeasure();

  /** True once for a page marked by markAutoPagesForRemeasure(). */
  bool takeRemeasure(const PageId& pageId);

  /** One page measured once more (Apply to… with Auto, 1.0.87). */
  void markForRemeasure(const PageId& pageId);

 private:
  using PerPageParams = std::unordered_map<PageId, Params>;

  mutable QMutex m_mutex;
  PerPageParams m_perPageParams;
  DeviationProvider<PageId> m_deviationProvider;
  bool m_algoContentBased;
  std::unordered_map<PageId, bool> m_pendingAutoOblique;
  std::unordered_set<PageId> m_remeasure;
};
}  // namespace deskew
#endif  // ifndef SCANTAILOR_DESKEW_SETTINGS_H_
