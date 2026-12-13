// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "Settings.h"
#include <QDomDocument>
#include <QPainterPath>
#include <QUuid>
#include "PageSequence.h"
#include "filters/output/restoration/TextureFill.h"

#include "../../Utils.h"
#include "AbstractRelinker.h"
#include "FillColorProperty.h"
#include "PictureLayerProperty.h"
#include "RelinkablePath.h"

using namespace core;

namespace output {
Settings::Settings()
    : m_defaultPictureZoneProps(initialPictureZoneProps()), m_defaultFillZoneProps(initialFillZoneProps()) {}

Settings::~Settings() = default;
Settings::NamedFill Settings::namedFill(int slot) const {
  const QMutexLocker locker(&m_mutex);
  return m_namedFills.at(slot);
}
void Settings::setNamedFill(int slot, const NamedFill& fill) {
  const QMutexLocker locker(&m_mutex);
  auto saved = fill;
  if (!saved.zones.empty() && saved.id.isEmpty())
    saved.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  m_namedFills.at(slot) = saved;
}

Settings::NamedFillChange Settings::changeNamedFillForPage(const PageId& page, const NamedFill& preset, bool remove) {
  // Keep page changes and deferred legacy removal atomic with respect to
  // background output/cache workers resolving old project geometry.
  const QMutexLocker lock(&m_mutex);
  NamedFillChange result;
  const auto found = m_perPageFillZones.find(page);
  const ZoneSet existing = found == m_perPageFillZones.end() ? ZoneSet() : found->second;
  ZoneSet updated;
  bool present = false;
  for (const auto& zone : existing) {
    const auto property = zone.properties().locateOrDefault<FillColorProperty>();
    if (property->namedFillId() == preset.id)
      present = true;
    if (remove && property->namedFillId().isEmpty())
      result.legacyPending = true;
    if (remove && property->namedFillId() == preset.id)
      result.changed = true;
    else
      updated.add(zone);
  }
  if (!remove && !present) {
    bool texture = false;
    for (const auto& zone : preset.zones)
      if (zone.properties().locateOrDefault<FillColorProperty>()->textureEnabled())
        texture = true;
    const auto params = m_perPageParams.find(page);
    const auto mode = params == m_perPageParams.end() ? Params().colorParams().colorMode()
                                                      : params->second.colorParams().colorMode();
    if (texture && mode != COLOR_GRAYSCALE) {
      result.skipped = true;
      return result;
    }
    for (const auto& zone : preset.zones) {
      auto properties = zone.properties();
      auto property = properties.locateOrCreate<FillColorProperty>();
      property->setNamedFillId(preset.id);
      property->setOutputRelative(true);
      property->setAutomaticTextureSource(property->textureEnabled());
      updated.add(Zone(zone.spline(), properties));
      result.changed = true;
    }
  }
  if (result.changed)
    Utils::mapSetValue(m_perPageFillZones, page, updated);
  if (result.legacyPending) {
    auto& pending = m_legacyNamedFillRemovals[page];
    bool queued = false;
    for (const auto& item : pending)
      if (item.id == preset.id)
        queued = true;
    if (!queued)
      pending.push_back(preset);
    m_perPageOutputParams.erase(page);
  }
  if (result.changed || result.legacyPending) {
    m_fillThumbnailPreviews.erase(page);
    m_toneThumbnailPreviews.erase(page);
  }
  return result;
}

std::vector<Settings::NamedFill> Settings::legacyNamedFillRemovals(const PageId& page) const {
  const QMutexLocker lock(&m_mutex);
  auto it = m_legacyNamedFillRemovals.find(page);
  return it == m_legacyNamedFillRemovals.end() ? std::vector<NamedFill>() : it->second;
}
void Settings::queueLegacyNamedFillRemoval(const PageId& page, const NamedFill& fill) {
  const QMutexLocker lock(&m_mutex);
  auto& pending = m_legacyNamedFillRemovals[page];
  for (const auto& item : pending)
    if (item.id == fill.id)
      return;
  pending.push_back(fill);
}
void Settings::resolveLegacyNamedFillRemovals(const PageId& page,
                                              const boost::function<QPointF(const QPointF&)>& map,
                                              const QSize& size) {
  const QMutexLocker lock(&m_mutex);
  auto it = m_legacyNamedFillRemovals.find(page);
  if (it == m_legacyNamedFillRemovals.end())
    return;
  auto fills = m_perPageFillZones.find(page);
  if (fills != m_perPageFillZones.end()) {
    ZoneSet retained;
    for (const auto& zone : fills->second) {
      auto property = zone.properties().locateOrDefault<FillColorProperty>();
      bool remove = false;
      if (property->namedFillId().isEmpty())
        for (const auto& preset : it->second)
          for (const auto& target : preset.zones) {
            QPolygonF polygon;
            for (auto point : target.spline().toPolygon())
              polygon << QPointF(point.x() * size.width(), point.y() * size.height());
            QPainterPath a, b;
            a.setFillRule(Qt::WindingFill);
            b.setFillRule(Qt::WindingFill);
            a.addPolygon(polygon);
            b.addPolygon(fillZonePolygon(zone, map, size));
            const auto templateProperty = target.properties().locateOrDefault<FillColorProperty>();
            // Small serialization round-off is harmless, but no size/proximity
            // heuristic is allowed to mistake a changed repair for this preset.
            const auto difference = a.subtracted(b).united(b.subtracted(a));
            const auto box = difference.boundingRect();
            const bool equal = difference.isEmpty() || (box.width() < 1e-6 && box.height() < 1e-6);
            if (equal && property->color() == templateProperty->color()
                && property->textureEnabled() == templateProperty->textureEnabled())
              remove = true;
          }
      if (!remove)
        retained.add(zone);
    }
    fills->second = retained;
  }
  m_legacyNamedFillRemovals.erase(it);
}

void Settings::setContentLayoutProvider(std::function<QString(const PageId&)> provider) {
  const QMutexLocker locker(&m_mutex);
  m_contentLayoutProvider = std::move(provider);
}
QString Settings::edgeCleanupSignature(const PageId& page, const Params& params) const {
  const auto& paper = params.colorParams().colorCommonOptions().paperRestoration();
  if (params.colorParams().colorMode() != PAPER_GRAYSCALE || !paper.enabled || paper.margins != 2
      || params.dewarpingOptions().dewarpingMode() != OFF)
    return {};
  std::function<QString(const PageId&)> provider;
  {
    const QMutexLocker locker(&m_mutex);
    provider = m_contentLayoutProvider;
  }
  return provider ? provider(page) : QString();
}

void Settings::clear() {
  const QMutexLocker locker(&m_mutex);

  initialPictureZoneProps().swap(m_defaultPictureZoneProps);
  initialFillZoneProps().swap(m_defaultFillZoneProps);
  m_namedFills = {};
  m_legacyNamedFillRemovals.clear();
  m_projectBackgrounds = {};
  m_backgroundsConfigured = false;
  m_projectOrdinals.clear();
  m_perPageParams.clear();
  m_perPageOutputParams.clear();
  m_perPagePictureZones.clear();
  m_perPageFillZones.clear();
  m_fillThumbnailPreviews.clear();
  m_toneThumbnailPreviews.clear();
  m_perPageOutputProcessingParams.clear();
  m_keptFiles.clear();
}

void Settings::noteKeptFile(const QString& filePath) {
  const QMutexLocker locker(&m_mutex);
  if (!m_keptFiles.contains(filePath)) {
    m_keptFiles << filePath;
  }
}

QStringList Settings::keptFiles() const {
  const QMutexLocker locker(&m_mutex);
  return m_keptFiles;
}

void Settings::performRelinking(const AbstractRelinker& relinker) {
  const QMutexLocker locker(&m_mutex);

  PerPageParams newParams;
  PerPageOutputParams newOutputParams;
  PerPageZones newPictureZones;
  PerPageZones newFillZones;
  PerPageOutputProcessingParams newOutputProcessingParams;

  for (const PerPageParams::value_type& kv : m_perPageParams) {
    const RelinkablePath oldPath(kv.first.imageId().filePath(), RelinkablePath::File);
    PageId newPageId(kv.first);
    newPageId.imageId().setFilePath(relinker.substitutionPathFor(oldPath));
    auto params = kv.second;
    auto color = params.colorParams();
    auto common = color.colorCommonOptions();
    auto texture = common.paperTexture();
    if (!texture.first.isEmpty())
      texture.first = relinker.substitutionPathFor(RelinkablePath(texture.first, RelinkablePath::File));
    if (!texture.second.isEmpty())
      texture.second = relinker.substitutionPathFor(RelinkablePath(texture.second, RelinkablePath::File));
    common.setPaperTexture(texture);
    color.setColorCommonOptions(common);
    params.setColorParams(color);
    newParams.insert(PerPageParams::value_type(newPageId, params));
  }

  for (const PerPageOutputParams::value_type& kv : m_perPageOutputParams) {
    const RelinkablePath oldPath(kv.first.imageId().filePath(), RelinkablePath::File);
    PageId newPageId(kv.first);
    newPageId.imageId().setFilePath(relinker.substitutionPathFor(oldPath));
    newOutputParams.insert(PerPageOutputParams::value_type(newPageId, kv.second));
  }

  for (const PerPageZones::value_type& kv : m_perPagePictureZones) {
    const RelinkablePath oldPath(kv.first.imageId().filePath(), RelinkablePath::File);
    PageId newPageId(kv.first);
    newPageId.imageId().setFilePath(relinker.substitutionPathFor(oldPath));
    newPictureZones.insert(PerPageZones::value_type(newPageId, kv.second));
  }

  for (const PerPageZones::value_type& kv : m_perPageFillZones) {
    const RelinkablePath oldPath(kv.first.imageId().filePath(), RelinkablePath::File);
    PageId newPageId(kv.first);
    newPageId.imageId().setFilePath(relinker.substitutionPathFor(oldPath));
    newFillZones.insert(PerPageZones::value_type(newPageId, kv.second));
  }

  for (const PerPageOutputProcessingParams::value_type& kv : m_perPageOutputProcessingParams) {
    const RelinkablePath oldPath(kv.first.imageId().filePath(), RelinkablePath::File);
    PageId newPageId(kv.first);
    newPageId.imageId().setFilePath(relinker.substitutionPathFor(oldPath));
    newOutputProcessingParams.insert(PerPageOutputProcessingParams::value_type(newPageId, kv.second));
  }

  if (!m_projectBackgrounds.first.isEmpty())
    m_projectBackgrounds.first
        = relinker.substitutionPathFor(RelinkablePath(m_projectBackgrounds.first, RelinkablePath::File));
  if (!m_projectBackgrounds.second.isEmpty())
    m_projectBackgrounds.second
        = relinker.substitutionPathFor(RelinkablePath(m_projectBackgrounds.second, RelinkablePath::File));
  decltype(m_legacyNamedFillRemovals) relinkedRemovals;
  for (const auto& entry : m_legacyNamedFillRemovals) {
    auto page = entry.first;
    page.imageId().setFilePath(
        relinker.substitutionPathFor(RelinkablePath(page.imageId().filePath(), RelinkablePath::File)));
    relinkedRemovals.emplace(page, entry.second);
  }
  m_legacyNamedFillRemovals.swap(relinkedRemovals);
  m_perPageParams.swap(newParams);
  m_perPageOutputParams.swap(newOutputParams);
  m_perPagePictureZones.swap(newPictureZones);
  m_perPageFillZones.swap(newFillZones);
  m_perPageOutputProcessingParams.swap(newOutputProcessingParams);
  m_toneThumbnailPreviews.clear();
}  // Settings::performRelinking

void Settings::setProjectPages(const PageSequence& pages) {
  const QMutexLocker locker(&m_mutex);
  decltype(m_projectOrdinals) ordinals;
  int ordinal = 0;
  for (const auto& page : pages)
    ordinals[page.id()] = ordinal++;
  // Creating a cache task refreshes this list even when order is unchanged.
  // Only actual parity/order changes invalidate a completed tone thumbnail.
  if (ordinals != m_projectOrdinals)
    m_toneThumbnailPreviews.clear();
  m_projectOrdinals.swap(ordinals);
}
PaperTextureOptions Settings::projectBackgrounds() const {
  const QMutexLocker locker(&m_mutex);
  return m_projectBackgrounds;
}
void Settings::setProjectBackgrounds(const PaperTextureOptions& options) {
  const QMutexLocker locker(&m_mutex);
  m_projectBackgrounds = {};
  m_projectBackgrounds.first = options.first;
  m_projectBackgrounds.second = options.second;
  m_projectBackgrounds.twoBackgrounds = options.twoBackgrounds;
  m_backgroundsConfigured = true;
  m_toneThumbnailPreviews.clear();
}
QStringList Settings::backgroundFiles() const {
  const QMutexLocker locker(&m_mutex);
  QStringList files;
  const auto addOptions = [&files](const PaperTextureOptions& options) {
    for (const QString& path : {options.first, options.second}) {
      if (!path.isEmpty() && !files.contains(path)) {
        files << path;
      }
    }
  };
  if (m_backgroundsConfigured) {
    addOptions(m_projectBackgrounds);
  } else {
    for (const auto& entry : m_perPageParams) {
      addOptions(entry.second.colorParams().colorCommonOptions().paperTexture());
    }
  }
  files.sort();  // The per-page map has no order.
  return files;
}
void Settings::migrateProjectBackgrounds(const PageSequence& pages) {
  const QMutexLocker locker(&m_mutex);
  // Use project order, never hash-map or last-viewed-page order.
  for (const auto& page : pages) {
    auto it = m_perPageParams.find(page.id());
    if (it == m_perPageParams.end())
      continue;
    const auto& t = it->second.colorParams().colorCommonOptions().paperTexture();
    if (!t.first.isEmpty() || !t.second.isEmpty()) {
      m_projectBackgrounds = t;
      break;
    }
  }
  m_projectBackgrounds.enabled = false;
  m_projectBackgrounds.skip = false;
  m_projectBackgrounds.opacity = 89;
  m_backgroundsConfigured = true;
  m_toneThumbnailPreviews.clear();
  for (auto& item : m_perPageParams) {
    auto color = item.second.colorParams();
    auto common = color.colorCommonOptions();
    auto t = common.paperTexture();
    t.enabled = t.enabled && !t.skip;
    t.skip = false;
    common.setPaperTexture(t);
    color.setColorCommonOptions(common);
    item.second.setColorParams(color);
  }
}
QString Settings::texturePath(const PageId& pageId) const {
  const QMutexLocker locker(&m_mutex);
  auto it = m_perPageParams.find(pageId);
  if (it == m_perPageParams.end())
    return {};
  const auto& color = it->second.colorParams();
  const auto& t = color.colorCommonOptions().paperTexture();
  if (color.colorMode() != PAPER_GRAYSCALE || !color.colorCommonOptions().paperRestoration().enabled || !t.enabled
      || t.skip)
    return {};
  const auto& backgrounds = m_backgroundsConfigured ? m_projectBackgrounds : t;
  if (!backgrounds.twoBackgrounds)
    return backgrounds.first;
  auto index = m_projectOrdinals.find(pageId);
  if (index == m_projectOrdinals.end())
    return {};  // No guessed parity for an unknown page.
  return index->second % 2 == 0 ? backgrounds.first : backgrounds.second;
}

Params Settings::getParams(const PageId& pageId) const {
  const QMutexLocker locker(&m_mutex);

  const auto it(m_perPageParams.find(pageId));
  auto params = it != m_perPageParams.end() ? it->second : Params();
  if (m_backgroundsConfigured) {
    auto color = params.colorParams();
    auto common = color.colorCommonOptions();
    auto t = common.paperTexture();
    t.first = m_projectBackgrounds.first;
    t.second = m_projectBackgrounds.second;
    t.twoBackgrounds = m_projectBackgrounds.twoBackgrounds;
    common.setPaperTexture(t);
    color.setColorCommonOptions(common);
    params.setColorParams(color);
  }
  return params;
}

void Settings::setParams(const PageId& pageId, const Params& params) {
  const QMutexLocker locker(&m_mutex);
  m_toneThumbnailPreviews.erase(pageId);
  const auto& t = params.colorParams().colorCommonOptions().paperTexture();
  if (!m_backgroundsConfigured && (!t.first.isEmpty() || !t.second.isEmpty())) {
    m_projectBackgrounds = t;
    m_backgroundsConfigured = true;
  }
  Utils::mapSetValue(m_perPageParams, pageId, params);
}

void Settings::setColorParams(const PageId& pageId, const ColorParams& prms) {
  const QMutexLocker locker(&m_mutex);
  m_toneThumbnailPreviews.erase(pageId);
  const auto& t = prms.colorCommonOptions().paperTexture();
  if (!m_backgroundsConfigured && (!t.first.isEmpty() || !t.second.isEmpty())) {
    m_projectBackgrounds = t;
    m_backgroundsConfigured = true;
  }

  const auto it(m_perPageParams.find(pageId));
  if (it == m_perPageParams.end()) {
    Params params;
    params.setColorParams(prms);
    m_perPageParams.insert(it, PerPageParams::value_type(pageId, params));
  } else {
    it->second.setColorParams(prms);
  }
}

void Settings::setPictureShapeOptions(const PageId& pageId, PictureShapeOptions pictureShapeOptions) {
  const QMutexLocker locker(&m_mutex);

  const auto it(m_perPageParams.find(pageId));
  if (it == m_perPageParams.end()) {
    Params params;
    params.setPictureShapeOptions(pictureShapeOptions);
    m_perPageParams.insert(it, PerPageParams::value_type(pageId, params));
  } else {
    it->second.setPictureShapeOptions(pictureShapeOptions);
  }
}

void Settings::setDpi(const PageId& pageId, const Dpi& dpi) {
  const QMutexLocker locker(&m_mutex);

  const auto it(m_perPageParams.find(pageId));
  if (it == m_perPageParams.end()) {
    Params params;
    params.setOutputDpi(dpi);
    m_perPageParams.insert(it, PerPageParams::value_type(pageId, params));
  } else {
    it->second.setOutputDpi(dpi);
  }
}

void Settings::setDewarpingOptions(const PageId& pageId, const DewarpingOptions& opt) {
  const QMutexLocker locker(&m_mutex);

  const auto it(m_perPageParams.find(pageId));
  if (it == m_perPageParams.end()) {
    Params params;
    params.setDewarpingOptions(opt);
    m_perPageParams.insert(it, PerPageParams::value_type(pageId, params));
  } else {
    it->second.setDewarpingOptions(opt);
  }
}

void Settings::setSplittingOptions(const PageId& pageId, const SplittingOptions& opt) {
  const QMutexLocker locker(&m_mutex);

  const auto it(m_perPageParams.find(pageId));
  if (it == m_perPageParams.end()) {
    Params params;
    params.setSplittingOptions(opt);
    m_perPageParams.insert(it, PerPageParams::value_type(pageId, params));
  } else {
    it->second.setSplittingOptions(opt);
  }
}

void Settings::setDistortionModel(const PageId& pageId, const dewarping::DistortionModel& model) {
  const QMutexLocker locker(&m_mutex);

  const auto it(m_perPageParams.find(pageId));
  if (it == m_perPageParams.end()) {
    Params params;
    params.setDistortionModel(model);
    m_perPageParams.insert(it, PerPageParams::value_type(pageId, params));
  } else {
    it->second.setDistortionModel(model);
  }
}

void Settings::setDepthPerception(const PageId& pageId, const DepthPerception& depthPerception) {
  const QMutexLocker locker(&m_mutex);

  const auto it(m_perPageParams.find(pageId));
  if (it == m_perPageParams.end()) {
    Params params;
    params.setDepthPerception(depthPerception);
    m_perPageParams.insert(it, PerPageParams::value_type(pageId, params));
  } else {
    it->second.setDepthPerception(depthPerception);
  }
}

void Settings::setDespeckleLevel(const PageId& pageId, double level) {
  const QMutexLocker locker(&m_mutex);

  const auto it(m_perPageParams.find(pageId));
  if (it == m_perPageParams.end()) {
    Params params;
    params.setDespeckleLevel(level);
    m_perPageParams.insert(it, PerPageParams::value_type(pageId, params));
  } else {
    it->second.setDespeckleLevel(level);
  }
}

std::unique_ptr<OutputParams> Settings::getOutputParams(const PageId& pageId) const {
  const QMutexLocker locker(&m_mutex);
  if (m_legacyNamedFillRemovals.count(pageId))
    return nullptr;

  const auto it(m_perPageOutputParams.find(pageId));
  if (it != m_perPageOutputParams.end()) {
    return std::make_unique<OutputParams>(it->second);
  } else {
    return nullptr;
  }
}

void Settings::removeOutputParams(const PageId& pageId) {
  const QMutexLocker locker(&m_mutex);
  m_perPageOutputParams.erase(pageId);
}

void Settings::setOutputParams(const PageId& pageId, const OutputParams& params) {
  const QMutexLocker locker(&m_mutex);
  Utils::mapSetValue(m_perPageOutputParams, pageId, params);
}

ZoneSet Settings::pictureZonesForPage(const PageId& pageId) const {
  const QMutexLocker locker(&m_mutex);

  const auto it(m_perPagePictureZones.find(pageId));
  if (it != m_perPagePictureZones.end()) {
    return it->second;
  } else {
    return ZoneSet();
  }
}

ZoneSet Settings::fillZonesForPage(const PageId& pageId) const {
  const QMutexLocker locker(&m_mutex);

  const auto it(m_perPageFillZones.find(pageId));
  if (it != m_perPageFillZones.end()) {
    return it->second;
  } else {
    return ZoneSet();
  }
}

void Settings::setPictureZones(const PageId& pageId, const ZoneSet& zones) {
  const QMutexLocker locker(&m_mutex);
  Utils::mapSetValue(m_perPagePictureZones, pageId, zones);
}

bool Settings::hasTexturedFillZones(const PageId& pageId) const {
  const QMutexLocker locker(&m_mutex);
  auto it = m_perPageFillZones.find(pageId);
  if (it == m_perPageFillZones.end())
    return false;
  for (const auto& zone : it->second)
    if (zone.properties().locateOrDefault<FillColorProperty>()->textureEnabled())
      return true;
  return false;
}
bool Settings::convertTexturedFillZonesToWhite(const PageId& pageId) {
  const QMutexLocker locker(&m_mutex);
  auto it = m_perPageFillZones.find(pageId);
  if (it == m_perPageFillZones.end())
    return false;
  ZoneSet converted;
  bool changed = false;
  for (const auto& zone : it->second) {
    PropertySet properties(zone.properties());
    auto prop = properties.locateOrCreate<FillColorProperty>();
    if (prop->textureEnabled()) {
      prop->setTextureEnabled(false);
      prop->setAutomaticTextureSource(false);
      prop->setColor(Qt::white);
      changed = true;
    }
    converted.add(Zone(zone.spline(), properties));
  }
  if (changed) {
    it->second = converted;
    m_fillThumbnailPreviews.erase(pageId);
    m_toneThumbnailPreviews.erase(pageId);
  }
  return changed;
}
void Settings::setFillZones(const PageId& pageId, const ZoneSet& zones) {
  const QMutexLocker locker(&m_mutex);
  Utils::mapSetValue(m_perPageFillZones, pageId, zones);
  m_fillThumbnailPreviews.erase(pageId);
  m_toneThumbnailPreviews.erase(pageId);
}

void Settings::markFillThumbnailPreview(const PageId& page) {
  const QMutexLocker lock(&m_mutex);
  m_fillThumbnailPreviews[page] = true;
}
void Settings::setRecentFillZone(const PageId& page, const QPolygonF& outline) {
  const QMutexLocker lock(&m_mutex);
  m_recentFillZone = std::make_pair(page, outline);
}

void Settings::clearRecentFillZone() {
  const QMutexLocker lock(&m_mutex);
  m_recentFillZone.reset();
}

bool Settings::recentFillZone(const PageId& page, QPolygonF& outline) const {
  const QMutexLocker lock(&m_mutex);
  if (!m_recentFillZone || !(m_recentFillZone->first == page))
    return false;
  outline = m_recentFillZone->second;
  return true;
}

bool Settings::hasFillThumbnailPreview(const PageId& page) const {
  const QMutexLocker lock(&m_mutex);
  return m_fillThumbnailPreviews.count(page) != 0;
}

ColorParams Settings::effectiveColorParamsLocked(const PageId& page) const {
  const auto it = m_perPageParams.find(page);
  auto color = it == m_perPageParams.end() ? Params().colorParams() : it->second.colorParams();
  if (m_backgroundsConfigured) {
    auto common = color.colorCommonOptions();
    auto texture = common.paperTexture();
    texture.first = m_projectBackgrounds.first;
    texture.second = m_projectBackgrounds.second;
    texture.twoBackgrounds = m_projectBackgrounds.twoBackgrounds;
    common.setPaperTexture(texture);
    color.setColorCommonOptions(common);
  }
  return color;
}
void Settings::markToneThumbnailPreview(const PageId& page) {
  const QMutexLocker lock(&m_mutex);
  m_toneThumbnailPreviews[page] = effectiveColorParamsLocked(page);
}
bool Settings::hasToneThumbnailPreview(const PageId& page) const {
  const QMutexLocker lock(&m_mutex);
  const auto it = m_toneThumbnailPreviews.find(page);
  if (it == m_toneThumbnailPreviews.end())
    return false;
  // Compare all colour settings, including shared background choices. Exact
  // serialization avoids silently ignoring an option absent from a partial
  // preview comparison. Source/output stamps and geometry are checked by the
  // caller; no exported OutputParams are modified here.
  QDomDocument saved, current;
  saved.appendChild(it->second.toXml(saved, "colors"));
  current.appendChild(effectiveColorParamsLocked(page).toXml(current, "colors"));
  return saved.toByteArray() == current.toByteArray();
}


PropertySet Settings::defaultPictureZoneProperties() const {
  const QMutexLocker locker(&m_mutex);
  return m_defaultPictureZoneProps;
}

PropertySet Settings::defaultFillZoneProperties() const {
  const QMutexLocker locker(&m_mutex);
  return m_defaultFillZoneProps;
}

void Settings::setDefaultPictureZoneProperties(const PropertySet& props) {
  const QMutexLocker locker(&m_mutex);
  m_defaultPictureZoneProps = props;
}

void Settings::setDefaultFillZoneProperties(const PropertySet& props) {
  const QMutexLocker locker(&m_mutex);
  m_defaultFillZoneProps = props;
}

PropertySet Settings::initialPictureZoneProps() {
  PropertySet props;
  props.locateOrCreate<PictureLayerProperty>()->setLayer(PictureLayerProperty::ZONEPAINTER2);
  return props;
}

PropertySet Settings::initialFillZoneProps() {
  PropertySet props;
  props.locateOrCreate<FillColorProperty>()->setColor(Qt::white);
  return props;
}

OutputProcessingParams Settings::getOutputProcessingParams(const PageId& pageId) const {
  const QMutexLocker locker(&m_mutex);

  const auto it(m_perPageOutputProcessingParams.find(pageId));
  if (it != m_perPageOutputProcessingParams.end()) {
    return it->second;
  } else {
    return OutputProcessingParams();
  }
}

void Settings::setOutputProcessingParams(const PageId& pageId, const OutputProcessingParams& outputProcessingParams) {
  const QMutexLocker locker(&m_mutex);
  Utils::mapSetValue(m_perPageOutputProcessingParams, pageId, outputProcessingParams);
}

bool Settings::isParamsNull(const PageId& pageId) const {
  const QMutexLocker locker(&m_mutex);
  return m_perPageParams.find(pageId) == m_perPageParams.end();
}

void Settings::setBlackOnWhite(const PageId& pageId, const bool blackOnWhite) {
  const QMutexLocker locker(&m_mutex);

  const auto it(m_perPageParams.find(pageId));
  if (it == m_perPageParams.end()) {
    Params params;
    params.setBlackOnWhite(blackOnWhite);
    m_perPageParams.insert(it, PerPageParams::value_type(pageId, params));
  } else {
    it->second.setBlackOnWhite(blackOnWhite);
  }
}
}  // namespace output
