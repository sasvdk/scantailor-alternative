#include <QFileInfo>
#include <QDateTime>
// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "Filter.h"

#include <OrderByCompletenessProvider.h>

#include <utility>

#include "CacheDrivenTask.h"
#include "FilterUiInterface.h"
#include "OptionsWidget.h"
#include "ProjectReader.h"
#include "ProjectPages.h"
#include "ProjectWriter.h"
#include "Settings.h"
#include "Task.h"
#include "ThumbnailPixmapCache.h"
#include "Utils.h"

namespace output {
Filter::Filter(const PageSelectionAccessor& pageSelectionAccessor)
    : m_pageSelectionAccessor(pageSelectionAccessor), m_settings(std::make_shared<Settings>()), m_selectedPageOrder(0) {
  m_optionsWidget.reset(new OptionsWidget(m_settings, pageSelectionAccessor));

  const PageOrderOption::ProviderPtr defaultOrder;
  const auto orderByCompleteness = std::make_shared<OrderByCompletenessProvider>();
  m_pageOrderOptions.emplace_back(tr("Natural order"), defaultOrder);
  m_pageOrderOptions.emplace_back(tr("Order by completeness"), orderByCompleteness);
}

void Filter::setContentLayoutProvider(std::function<QString(const PageId&)> provider) {
  m_settings->setContentLayoutProvider(std::move(provider));
}

Filter::~Filter() = default;

QString Filter::getName() const {
  return QCoreApplication::translate("output::Filter", "Output");
}

PageView Filter::getView() const {
  return PAGE_VIEW;
}

void Filter::performRelinking(const AbstractRelinker& relinker) {
  m_settings->performRelinking(relinker);
}

void Filter::preUpdateUI(FilterUiInterface* ui, const PageInfo& pageInfo) {
  m_optionsWidget->preUpdateUI(pageInfo.id());
  ui->setOptionsWidget(m_optionsWidget.get(), ui->KEEP_OWNERSHIP);
}

QDomElement Filter::saveSettings(const ProjectWriter& writer, QDomDocument& doc) const {
  QDomElement filterEl(doc.createElement("output"));
  auto backgrounds = m_settings->projectBackgrounds().toXml(doc);
  backgrounds.setTagName("project-backgrounds");
  filterEl.appendChild(backgrounds);

  for (int i = 0; i < 5; ++i) {
    const auto fill = m_settings->namedFill(i);
    if (fill.zones.empty())
      continue;
    auto el = fill.zones.toXml(doc, "named-fill");
    el.setAttribute("slot", i);
    el.setAttribute("name", fill.name);
    el.setAttribute("id", fill.id);
    filterEl.appendChild(el);
  }
  writer.enumPages(
      [&](const PageId& pageId, int numericId) { this->writePageSettings(doc, filterEl, pageId, numericId); });
  return filterEl;
}

void Filter::writePageSettings(QDomDocument& doc, QDomElement& filterEl, const PageId& pageId, int numericId) const {
  const Params params(m_settings->getParams(pageId));

  QDomElement pageEl(doc.createElement("page"));
  pageEl.setAttribute("id", numericId);

  pageEl.appendChild(m_settings->pictureZonesForPage(pageId).toXml(doc, "zones"));
  pageEl.appendChild(m_settings->fillZonesForPage(pageId).toXml(doc, "fill-zones"));
  for (const auto& removal : m_settings->legacyNamedFillRemovals(pageId)) {
    auto el = removal.zones.toXml(doc, "remove-legacy-named-fill");
    el.setAttribute("id", removal.id);
    el.setAttribute("name", removal.name);
    pageEl.appendChild(el);
  }
  pageEl.appendChild(params.toXml(doc, "params"));
  pageEl.appendChild(m_settings->getOutputProcessingParams(pageId).toXml(doc, "processing-params"));

  std::unique_ptr<OutputParams> outputParams(m_settings->getOutputParams(pageId));
  if (outputParams) {
    pageEl.appendChild(outputParams->toXml(doc, "output-params"));
  }

  filterEl.appendChild(pageEl);
}

void Filter::loadSettings(const ProjectReader& reader, const QDomElement& filtersEl) {
  m_settings->clear();

  const QDomElement filterEl(filtersEl.namedItem("output").toElement());

  for (auto el = filterEl.firstChildElement("named-fill"); !el.isNull(); el = el.nextSiblingElement("named-fill")) {
    bool ok = false;
    int slot = el.attribute("slot").toInt(&ok);
    if (ok && slot >= 0 && slot < 5)
      m_settings->setNamedFill(slot, {el.attribute("name"), ZoneSet(el, m_fillZonePropFactory), el.attribute("id")});
  }
  const auto backgrounds = filterEl.firstChildElement("project-backgrounds");
  if (!backgrounds.isNull())
    m_settings->setProjectBackgrounds(PaperTextureOptions(backgrounds));
  const QString pageTagName("page");
  QDomNode node(filterEl.firstChild());
  for (; !node.isNull(); node = node.nextSibling()) {
    if (!node.isElement()) {
      continue;
    }
    if (node.nodeName() != pageTagName) {
      continue;
    }
    const QDomElement el(node.toElement());

    bool ok = true;
    const int id = el.attribute("id").toInt(&ok);
    if (!ok) {
      continue;
    }

    const PageId pageId(reader.pageId(id));
    if (pageId.isNull()) {
      continue;
    }

    const ZoneSet pictureZones(el.namedItem("zones").toElement(), m_pictureZonePropFactory);
    if (!pictureZones.empty()) {
      m_settings->setPictureZones(pageId, pictureZones);
    }

    const ZoneSet fillZones(el.namedItem("fill-zones").toElement(), m_fillZonePropFactory);
    if (!fillZones.empty()) {
      m_settings->setFillZones(pageId, fillZones);
    }

    for (auto removal = el.firstChildElement("remove-legacy-named-fill"); !removal.isNull();
         removal = removal.nextSiblingElement("remove-legacy-named-fill"))
      m_settings->queueLegacyNamedFillRemoval(
          pageId, {removal.attribute("name"), ZoneSet(removal, m_fillZonePropFactory), removal.attribute("id")});
    const QDomElement paramsEl(el.namedItem("params").toElement());
    if (!paramsEl.isNull()) {
      const Params params(paramsEl);
      m_settings->setParams(pageId, params);
    }

    const QDomElement outputProcessingParamsEl(el.namedItem("processing-params").toElement());
    if (!outputProcessingParamsEl.isNull()) {
      const OutputProcessingParams outputProcessingParams(outputProcessingParamsEl);
      m_settings->setOutputProcessingParams(pageId, outputProcessingParams);
    }

    const QDomElement outputParamsEl(el.namedItem("output-params").toElement());
    if (!outputParamsEl.isNull()) {
      const OutputParams outputParams(outputParamsEl);
      m_settings->setOutputParams(pageId, outputParams);
    }
  }
  if (backgrounds.isNull() && reader.pages())
    m_settings->migrateProjectBackgrounds(reader.pages()->toPageSequence(PAGE_VIEW));
}  // Filter::loadSettings

std::shared_ptr<Task> Filter::createTask(const PageId& pageId,
                                         std::shared_ptr<ThumbnailPixmapCache> thumbnailCache,
                                         const OutputFileNameGenerator& outFileNameGen,
                                         const bool batch,
                                         const bool debug) {
  m_settings->setProjectPages(m_pageSelectionAccessor.projectPages());
  ImageViewTab lastTab(TAB_OUTPUT);
  if (m_optionsWidget.get() != nullptr) {
    lastTab = m_optionsWidget->lastTab();
  }
  return std::make_shared<Task>(std::static_pointer_cast<Filter>(shared_from_this()), m_settings,
                                std::move(thumbnailCache), pageId, outFileNameGen, lastTab, batch, debug);
}

std::shared_ptr<CacheDrivenTask> Filter::createCacheDrivenTask(const OutputFileNameGenerator& outFileNameGen) {
  m_settings->setProjectPages(m_pageSelectionAccessor.projectPages());
  return std::make_shared<CacheDrivenTask>(m_settings, outFileNameGen);
}

void Filter::loadDefaultSettings(const PageInfo& pageInfo) {
  if (!m_settings->isParamsNull(pageInfo.id()))
    return;

  m_settings->setParams(pageInfo.id(), Utils::buildDefaultParams());
}

bool Filter::fillZoneTabActive() {
  return m_optionsWidget->lastTab() == TAB_FILL_ZONES;
}
ImageViewTab Filter::lastTab() const {
  return m_optionsWidget.get() ? m_optionsWidget->lastTab() : TAB_OUTPUT;
}
void Filter::setLastTab(const ImageViewTab tab) {
  if (m_optionsWidget.get())
    m_optionsWidget->setLastTab(tab);
}
void Filter::markOutputRefreshed(const PageId& page) {
  m_optionsWidget->markOutputRefreshed(page);
}
void Filter::connectFillZonesEdited(QObject* receiver, const char* slot) {
  QObject::connect(m_optionsWidget.get(), SIGNAL(fillZonesEdited(const PageId&)), receiver, slot, Qt::UniqueConnection);
}

OptionsWidget* Filter::optionsWidget() {
  return m_optionsWidget.get();
}

QWidget* Filter::optionsPanel() {
  return m_optionsWidget.get();
}

std::vector<PageOrderOption> Filter::pageOrderOptions() const {
  return m_pageOrderOptions;
}

int Filter::selectedPageOrder() const {
  return m_selectedPageOrder;
}

void Filter::selectPageOrder(int option) {
  assert((unsigned) option < m_pageOrderOptions.size());
  m_selectedPageOrder = option;
}
}  // namespace output