// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "StageSequence.h"

#include "ProjectPages.h"
#include "filters/deskew/Params.h"
#include "filters/deskew/Settings.h"
#include <QLocale>
#include <QObject>


StageSequence::StageSequence(const std::shared_ptr<ProjectPages>& pages,
                             const PageSelectionAccessor& pageSelectionAccessor)
    : m_fixOrientationFilter(std::make_shared<fix_orientation::Filter>(pageSelectionAccessor)),
      m_pageSplitFilter(std::make_shared<page_split::Filter>(pages, pageSelectionAccessor)),
      m_deskewFilter(std::make_shared<deskew::Filter>(pageSelectionAccessor)),
      m_selectContentFilter(std::make_shared<select_content::Filter>(pageSelectionAccessor)),
      m_pageLayoutFilter(std::make_shared<page_layout::Filter>(pages, pageSelectionAccessor)),
      m_outputFilter(std::make_shared<output::Filter>(pageSelectionAccessor)) {
  m_outputFilter->setContentLayoutProvider(
      [layout = m_pageLayoutFilter](const PageId& page) { return layout->hasSimilarContentBoxes(page); });
  m_selectContentFilter->setGeometryHandler([deskew = m_deskewFilter](const std::set<PageId>& pages, const int action) {
    deskew->applyGeometry(pages, static_cast<deskew::Filter::GeometryAction>(action));
  });
  // UI-022: Select Content shows the rotation and oblique the Deskew stage has for the page, as
  // the Deskew panel shows them (rotation with the panel's sign).
  m_selectContentFilter->setGeometryInfoProvider([deskew = m_deskewFilter](const PageId& page) {
    const std::unique_ptr<deskew::Params> params = deskew->settings()->getPageParams(page);
    if (!params)
      return QObject::tr("Rotation and oblique are not measured yet.");
    auto mode = [](AutoManualMode m) { return m == MODE_AUTO ? QObject::tr("Auto") : QObject::tr("Manual"); };
    const QLocale locale;
    return QObject::tr("Rotation %1° (%2) · Oblique %3° (%4)")
        .arg(locale.toString(-params->deskewAngle(), 'f', 2), mode(params->mode()),
             locale.toString(params->obliqueAngle(), 'f', 2), mode(params->obliqueMode()));
  });
  m_selectContentFilter->setSizeReferenceProvider(
      [layout = m_pageLayoutFilter](const PageId& p) { return layout->useForSize(p); },
      [layout = m_pageLayoutFilter](const PageId& p, bool v) { layout->setUseForSize(p, v); });
  m_fixOrientationFilterIdx = static_cast<int>(m_filters.size());
  m_filters.emplace_back(m_fixOrientationFilter);

  m_pageSplitFilterIdx = static_cast<int>(m_filters.size());
  m_filters.emplace_back(m_pageSplitFilter);

  m_deskewFilterIdx = static_cast<int>(m_filters.size());
  m_filters.emplace_back(m_deskewFilter);

  m_selectContentFilterIdx = static_cast<int>(m_filters.size());
  m_filters.emplace_back(m_selectContentFilter);

  m_pageLayoutFilterIdx = static_cast<int>(m_filters.size());
  m_filters.emplace_back(m_pageLayoutFilter);

  m_outputFilterIdx = static_cast<int>(m_filters.size());
  m_filters.emplace_back(m_outputFilter);
}

void StageSequence::performRelinking(const AbstractRelinker& relinker) {
  for (FilterPtr& filter : m_filters) {
    filter->performRelinking(relinker);
  }
}

int StageSequence::findFilter(const FilterPtr& filter) const {
  int idx = 0;
  for (const FilterPtr& f : m_filters) {
    if (f == filter) {
      return idx;
    }
    ++idx;
  }
  return -1;
}
