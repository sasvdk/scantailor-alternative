// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_OUTPUT_SETTINGS_H_
#define SCANTAILOR_OUTPUT_SETTINGS_H_

#include <DistortionModel.h>

#include <QMutex>
#include <QPolygonF>
#include <QStringList>
#include <array>
#include <boost/function.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>

#include "ColorParams.h"
#include "DewarpingOptions.h"
#include "Dpi.h"
#include "NonCopyable.h"
#include "OutputParams.h"
#include "OutputProcessingParams.h"
#include "PageId.h"
#include "Params.h"
#include "PropertySet.h"
#include "ZoneSet.h"

class AbstractRelinker;
class PageSequence;

namespace output {
class Params;

class Settings {
  DECLARE_NON_COPYABLE(Settings)

 public:
  struct NamedFill {
    QString name;
    ZoneSet zones;
    QString id;
  };
  struct NamedFillChange {
    bool changed = false, legacyPending = false, skipped = false;
  };
  NamedFillChange changeNamedFillForPage(const PageId& page, const NamedFill& preset, bool remove);
  NamedFill namedFill(int slot) const;
  void setNamedFill(int slot, const NamedFill& fill);
  // Old projects have no instance identity. Exact-match removal is resolved
  // when the destination's real output mapping becomes available.
  std::vector<NamedFill> legacyNamedFillRemovals(const PageId& page) const;
  void queueLegacyNamedFillRemoval(const PageId& page, const NamedFill& fill);
  void resolveLegacyNamedFillRemovals(const PageId& page,
                                      const boost::function<QPointF(const QPointF&)>& map,
                                      const QSize& size);
  Settings();

  virtual ~Settings();

  void clear();

  // Output files STA left in place because it did not write them (or they changed since). Pages render on
  // worker threads, so both calls lock. The list lives as long as the project's settings.
  void noteKeptFile(const QString& filePath);
  QStringList keptFiles() const;

  void setContentLayoutProvider(std::function<QString(const PageId&)> provider);
  QString edgeCleanupSignature(const PageId& page, const Params& params) const;

  void performRelinking(const AbstractRelinker& relinker);

  Params getParams(const PageId& pageId) const;
  void setProjectPages(const PageSequence& pages);
  QString texturePath(const PageId& pageId) const;
  PaperTextureOptions projectBackgrounds() const;
  void setProjectBackgrounds(const PaperTextureOptions& options);
  void migrateProjectBackgrounds(const PageSequence& pages);
  // Every paper background file the project points to, each once, sorted. Once the project has
  // its own backgrounds they replace the per-page paths; before that the per-page paths are what pages use.
  QStringList backgroundFiles() const;

  void setParams(const PageId& pageId, const Params& params);

  bool isParamsNull(const PageId& pageId) const;

  void setColorParams(const PageId& pageId, const ColorParams& prms);

  void setPictureShapeOptions(const PageId& pageId, PictureShapeOptions pictureShapeOptions);

  void setDpi(const PageId& pageId, const Dpi& dpi);

  void setDewarpingOptions(const PageId& pageId, const DewarpingOptions& opt);

  void setSplittingOptions(const PageId& pageId, const SplittingOptions& opt);

  void setDistortionModel(const PageId& pageId, const dewarping::DistortionModel& model);

  void setDepthPerception(const PageId& pageId, const DepthPerception& depthPerception);

  void setDespeckleLevel(const PageId& pageId, double level);

  std::unique_ptr<OutputParams> getOutputParams(const PageId& pageId) const;

  void removeOutputParams(const PageId& pageId);

  void setOutputParams(const PageId& pageId, const OutputParams& params);

  ZoneSet pictureZonesForPage(const PageId& pageId) const;

  ZoneSet fillZonesForPage(const PageId& pageId) const;

  void setPictureZones(const PageId& pageId, const ZoneSet& zones);

  void setFillZones(const PageId& pageId, const ZoneSet& zones);
  bool hasTexturedFillZones(const PageId& pageId) const;
  bool convertTexturedFillZonesToWhite(const PageId& pageId);
  void markFillThumbnailPreview(const PageId& page);
  // The fill zone the user has just drawn (outline in original-image coordinates). Runtime only, never saved:
  // it lets the rebuilt editor of the same page still undo that zone with Backspace or Esc.
  void setRecentFillZone(const PageId& page, const QPolygonF& outline);
  void clearRecentFillZone();
  // False unless the record belongs to this page.
  bool recentFillZone(const PageId& page, QPolygonF& outline) const;
  bool hasFillThumbnailPreview(const PageId& page) const;
  // Session-only thumbnail freshness; these never make an exported TIFF current.
  void markToneThumbnailPreview(const PageId& page);
  bool hasToneThumbnailPreview(const PageId& page) const;

  /**
   * For now, default zone properties are not persistent.
   * They may become persistent later though.
   */
  PropertySet defaultPictureZoneProperties() const;

  PropertySet defaultFillZoneProperties() const;

  void setDefaultPictureZoneProperties(const PropertySet& props);

  void setDefaultFillZoneProperties(const PropertySet& props);

  OutputProcessingParams getOutputProcessingParams(const PageId& pageId) const;

  void setOutputProcessingParams(const PageId& pageId, const OutputProcessingParams& outputProcessingParams);

  void setBlackOnWhite(const PageId& pageId, bool blackOnWhite);

 private:
  using PerPageParams = std::unordered_map<PageId, Params>;
  using PerPageOutputParams = std::unordered_map<PageId, OutputParams>;
  using PerPageZones = std::unordered_map<PageId, ZoneSet>;
  using PerPageOutputProcessingParams = std::unordered_map<PageId, OutputProcessingParams>;

  static PropertySet initialPictureZoneProps();

  static PropertySet initialFillZoneProps();
  ColorParams effectiveColorParamsLocked(const PageId& page) const;

  std::function<QString(const PageId&)> m_contentLayoutProvider;
  mutable QMutex m_mutex;
  QStringList m_keptFiles;
  std::unordered_map<PageId, int> m_projectOrdinals;
  std::array<NamedFill, 5> m_namedFills;
  std::unordered_map<PageId, std::vector<NamedFill>> m_legacyNamedFillRemovals;
  PaperTextureOptions m_projectBackgrounds;
  bool m_backgroundsConfigured = false;
  PerPageParams m_perPageParams;
  PerPageOutputParams m_perPageOutputParams;
  PerPageZones m_perPagePictureZones;
  PerPageZones m_perPageFillZones;
  std::unordered_map<PageId, bool> m_fillThumbnailPreviews;
  std::optional<std::pair<PageId, QPolygonF>> m_recentFillZone;
  std::unordered_map<PageId, ColorParams> m_toneThumbnailPreviews;
  PropertySet m_defaultPictureZoneProps;
  PropertySet m_defaultFillZoneProps;
  PerPageOutputProcessingParams m_perPageOutputProcessingParams;
};
}  // namespace output
#endif  // ifndef SCANTAILOR_OUTPUT_SETTINGS_H_
