// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "PageId.h"
#include "OrderByHeightProvider.h"

#include <utility>

#include "Params.h"

namespace page_layout {
OrderByHeightProvider::OrderByHeightProvider(std::shared_ptr<Settings> settings) : m_settings(std::move(settings)) {}

bool OrderByHeightProvider::precedes(const PageId& lhsPage,
                                     const bool lhsIncomplete,
                                     const PageId& rhsPage,
                                     const bool rhsIncomplete) const {
  const std::unique_ptr<Params> lhsParams(m_settings->getPageParams(lhsPage));
  const std::unique_ptr<Params> rhsParams(m_settings->getPageParams(rhsPage));

  QSizeF lhsSize;
  if (lhsParams) {
    const Margins margins(lhsParams->hardMarginsMM());
    lhsSize = lhsParams->contentSizeMM();
    lhsSize += QSizeF(margins.left() + margins.right(), margins.top() + margins.bottom());
  }
  QSizeF rhsSize;
  if (rhsParams) {
    const Margins margins(rhsParams->hardMarginsMM());
    rhsSize = rhsParams->contentSizeMM();
    rhsSize += QSizeF(margins.left() + margins.right(), margins.top() + margins.bottom());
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
}  // OrderByHeightProvider::precedes
}  // namespace page_layout