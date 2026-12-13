// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "OrderByHeightProvider.h"

#include <utility>

namespace select_content {
OrderByHeightProvider::OrderByHeightProvider(std::shared_ptr<Settings> settings) : m_settings(std::move(settings)) {}

bool OrderByHeightProvider::precedes(const PageId& lhsPage,
                                     const bool lhsIncomplete,
                                     const PageId& rhsPage,
                                     const bool rhsIncomplete) const {
  const std::unique_ptr<Params> lhsParams(m_settings->getPageParams(lhsPage));
  const std::unique_ptr<Params> rhsParams(m_settings->getPageParams(rhsPage));

  QSizeF lhsSize;
  if (lhsParams) {
    lhsSize = lhsParams->contentSizeMM();
  }
  QSizeF rhsSize;
  if (rhsParams) {
    rhsSize = rhsParams->contentSizeMM();
  }

  // A page that is not up to date sorts by its stored size like the others (1.0.77): putting it
  // at the back made it jump to its real place once visited, so End never stayed on the last page.
  (void) lhsIncomplete;
  (void) rhsIncomplete;
  const bool lhsValid = lhsSize.isValid();
  const bool rhsValid = rhsSize.isValid();

  if (lhsValid != rhsValid) {
    // Invalid (unknown) sizes go to the back.
    return lhsValid;
  }
  if (lhsSize.height() != rhsSize.height())
    return lhsSize.height() < rhsSize.height();
  return lhsPage < rhsPage;  // equal sizes keep one order (1.0.77)
}
}  // namespace select_content