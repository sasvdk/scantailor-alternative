#include <Constants.h>
#include <core/ApplicationSettings.h>
#include <core/UpdatesPausedForDialog.h>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QScrollArea>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include "PerformanceDiagnostics.h"
// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "FillZoneEditor.h"
#include "OutputTabBar.h"
#include "PageSelectionAccessor.h"
#include "filters/output/ApplyColorsDialog.h"
#include "filters/output/FillZoneComparator.h"
#include "filters/output/restoration/FillZoneMerge.h"

#include <QFileInfo>
#include <QInputDialog>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPointer>
#include <QRunnable>
#include <QShortcut>
#include <QThreadPool>
#include <QTimer>
#include <boost/bind/bind.hpp>
#include <cmath>
#include <cstdio>
#include <utility>
#include "ImageLoader.h"
#include "IsolatedSpot.h"
#include "filters/output/restoration/PaperTexture.h"
#include "filters/output/restoration/TextureFill.h"

#include "ImagePresentation.h"
#include "ImageTransformation.h"
#include "OutputMargins.h"
#include "Zone.h"
#include "ZoneContextMenuInteraction.h"
#include "ZoneOutline.h"
#include "ZoneSet.h"
#include "filters/output/RenderParams.h"
#include "filters/output/Settings.h"

namespace output {
struct PreviewFill {
  QPolygonF target, source;
  std::vector<QPolygonF> extras;
  QColor color;
  bool texture, grainOnly;
  quint32 seed;
  double feather;
  bool operator==(const PreviewFill& b) const {
    return target == b.target && source == b.source && extras == b.extras && color == b.color && texture == b.texture
           && grainOnly == b.grainOnly && seed == b.seed && feather == b.feather;
  }
};
// Accessed only by the serialized preview worker. Never shares its mutable
// canvas with the GUI; deliveries contain only the changed rectangle.
struct FillPreviewState {
  QImage base, mask, evidence, canvas;
  std::vector<PreviewFill> fills;
  QSize size;
  qint64 evidenceKey = 0, maskKey = 0;
  quint64 revision = 0;
  bool valid = false, expansive = false;
};
class FillZoneEditor::MenuCustomizer {
 private:
  using StdMenuItems = ZoneContextMenuInteraction::StandardMenuItems;

 public:
  explicit MenuCustomizer(FillZoneEditor* editor) : m_editor(editor) {}

  std::vector<ZoneContextMenuItem> operator()(const EditableZoneSet::Zone& zone, const StdMenuItems& stdItems);

 private:
  FillZoneEditor* m_editor;
};


FillZoneEditor::FillZoneEditor(const QImage& image,
                               const ImagePixmapUnion& downscaledVersion,
                               const boost::function<QPointF(const QPointF&)>& origToImage,
                               const boost::function<QPointF(const QPointF&)>& imageToOrig,
                               const PageId& pageId,
                               std::shared_ptr<Settings> settings,
                               const QImage& renderedPreview)
    : ZoneEditorBase(image, downscaledVersion, ImagePresentation(QTransform(), QRectF(image.rect())), OutputMargins()),
      m_dragHandler(*this),
      m_zoomHandler(*this),
      m_colorAdapter(colorAdapterFor(image)),
      m_baseImage(image),
      m_textureSourceInteraction(*this),
      m_colorPickupInteraction(zones(), context()),
      m_origToImage(origToImage),
      m_imageToOrig(imageToOrig),
      m_pageId(pageId),
      m_settings(std::move(settings)) {
  m_previewState = std::make_shared<FillPreviewState>();
  m_previewDelivery
      = std::shared_ptr<FillPreviewDelivery>(new FillPreviewDelivery, [](FillPreviewDelivery* p) { p->deleteLater(); });
  connect(
      m_previewDelivery.get(), &FillPreviewDelivery::completed, this,
      [this](quint64 revision, const QImage& image, const QImage& thumbnail, const QRect& area, const QSize& size,
             const QString& error) {
        if (revision != m_previewRevision->load()) {
          PerformanceDiagnostics::event("texture.preview", 0, "discarded_delivery");
          return;
        }
        m_previewCompleted = revision;
        if (!error.isEmpty()) {
          notice(error);
          return;
        }
        if (size.isEmpty())
          m_texturePreview = QImage();
        else {
          if (m_texturePreview.size() != size) {
            m_texturePreview = QImage(size, QImage::Format_RGB32);
            m_texturePreview.fill(Qt::white);
          }
          {
            QPainter painter(&m_texturePreview);
            painter.setCompositionMode(QPainter::CompositionMode_Source);
            painter.drawImage(area.topLeft(), image);
          }
        }
        m_lastPreviewArea = area;
        m_previewPresented->store(revision);
        PerformanceDiagnostics::event("texture.preview", 0, "displayed");
        if (!thumbnail.isNull()) {
          emit solidThumbnailPreview(thumbnail);
          emit invalidateThumbnail(m_pageId);
        }
        update();
      },
      Qt::QueuedConnection);
  zones().setDefaultProperties(m_settings->defaultFillZoneProperties());
  const auto params = m_settings->getParams(pageId);
  const auto common = params.colorParams().colorCommonOptions();
  m_textureAllowed = params.colorParams().colorMode() == COLOR_GRAYSCALE;


  context().pageMenuItems = [this] {
    std::vector<ZoneContextMenuItem> items;
    for (int i = 0; i < 5; ++i) {
      auto preset = m_settings->namedFill(i);
      if (!preset.zones.empty())
        items.emplace_back(tr("Apply fill preset %1: %2").arg(i + 1).arg(preset.name), [this, i](InteractionState&) {
          applyNamedFill(i);
          return context().createDefaultInteraction();
        });
    }
    return items;
  };
  context().deleteAllZonesCommand = [this] { deleteAllFillZones(); };
  if (QFileInfo(m_pageId.imageId().filePath()).suffix().compare("psd", Qt::CaseInsensitive) != 0)
    context().mergeSourceCommand = [this] { mergeChangesToSource(); };
  context().setRectangleDragEnabled(true);
  context().inverseRectangleCommand = [this](const QPolygonF& rect) { createInverseRectangle(rect); };
  m_texturedNewZones = ApplicationSettings::getInstance().isTexturedNewZonesEnabled();
  context().newZoneProperties = [this](const QPolygonF& target) { return drawnZoneProperties(target); };
  context().pageAreaProvider = [this] { return QRectF(m_baseImage.rect()); };
  context().removeLastCreatedZone = [this] { return removeLastCreatedZone(); };
  context().outlineHidden = [this](const EditableSpline::Ptr& spline) { return isQuiet(spline); };
  setMouseTracking(true);
  for (int slot = 0; slot < 5; ++slot) {
    auto shortcut = new QShortcut(QKeySequence(QString::number(slot + 1)), this);
    shortcut->setContext(Qt::WindowShortcut);
    connect(shortcut, &QShortcut::activated, this, [this, slot] {
      if (!interactionState().captured()) {
        rememberZones();
        applyNamedFill(slot);
      }
    });
  }

  context().setContextMenuInteractionCreator(
      boost::bind(&FillZoneEditor::createContextMenuInteraction, this, boost::placeholders::_1));

  connect(&zones(), SIGNAL(committed()), SLOT(commitZones()));
  // After commitZones, which may restore the saved zones instead.
  connect(&zones(), &EditableZoneSet::committed, this, [this] { noteCreatedZone(); });

  makeLastFollower(*context().createDefaultInteraction());

  rootInteractionHandler().makeLastFollower(*this);

  // We want these handlers after zone interaction handlers,
  // as some of those have their own drag and zoom handlers,
  // which need to get events before these standard ones.
  rootInteractionHandler().makeLastFollower(m_dragHandler);
  rootInteractionHandler().makeLastFollower(m_zoomHandler);

  // The paper sample of a preset's automatic texture fill is searched after the page is shown,
  // in the background (1.0.79): it took 0.3-0.4 s per page on the UI thread.
  bool searchLater = false;
  for (const Zone& zone : m_settings->fillZonesForPage(pageId)) {
    auto resolved = editableFillZone(zone, false);
    {
      auto prop = resolved.properties().locateOrDefault<FillColorProperty>();
      searchLater |= prop->textureEnabled() && prop->automaticTextureSource();
    }
    auto spline = std::make_shared<EditableSpline>(resolved.spline());
    zones().addZone(spline, resolved.properties());
    if (m_textureAllowed && resolved.properties().locateOrDefault<FillColorProperty>()->textureEnabled()) {
      auto defaults = resolved.properties();
      defaults.locateOrCreate<FillColorProperty>()->setNamedFillId(QString());
      zones().setDefaultProperties(defaults);
    }
  }
  adoptRecentZone();
  m_qualityTimer = new QTimer(this);
  m_qualityTimer->setSingleShot(true);
  m_qualityTimer->setInterval(120);
  connect(m_qualityTimer, &QTimer::timeout, this, [this] {
    if (!m_outputPreview && interactivePreviewSize() != m_requestedPreviewSize)
      rebuildTexturePreview();
  });
  // A saved output that is up to date already shows every fill: keep it until a zone changes
  // (1.0.79), instead of rendering the texture preview again behind it.
  if (!renderedPreview.isNull() && renderedPreview.size() == image.size()) {
    m_texturePreview = renderedPreview;
    m_outputPreview = true;
  } else
    rebuildTexturePreview();
  if (searchLater)
    QTimer::singleShot(0, this, [this] { searchTextureSamples(); });
}

// Background search for the paper samples of automatic texture fills (1.0.79).
void FillZoneEditor::searchTextureSamples() {
  struct Job {
    EditableSpline::Ptr spline;
    QPolygonF target;
  };
  std::vector<Job> jobs;
  for (const auto& zone : zones()) {
    auto prop = zone.properties()->locateOrDefault<FillColorProperty>();
    if (prop->textureEnabled() && prop->automaticTextureSource())
      jobs.push_back({zone.spline(), zone.spline()->toPolygon()});
  }
  if (jobs.empty())
    return;
  const auto revision = ++*m_sampleRevision;
  const auto state = m_sampleRevision;
  QPointer<FillZoneEditor> self(this);
  const QImage base = m_baseImage, offcut = m_offcutArea;
  QThreadPool::globalInstance()->start(QRunnable::create([jobs, revision, state, self, base, offcut] {
    std::vector<std::vector<QPolygonF>> found;
    for (const auto& job : jobs) {
      if (state->load() != revision)
        return;
      try {
        found.push_back(findMarginTextureSources(base, job.target, 0.0, {}, offcut));
      } catch (const std::exception&) {
        found.push_back({});
      }
    }
    QMetaObject::invokeMethod(
        qApp,
        [jobs, found, revision, state, self] {
          if (!self || state->load() != revision)
            return;
          for (size_t i = 0; i < jobs.size(); ++i)
            self->applyTextureSamples(jobs[i].spline, found[i]);
          self->update();
        },
        Qt::QueuedConnection);
  }));
}

void FillZoneEditor::applyTextureSamples(const EditableSpline::Ptr& spline, std::vector<QPolygonF> donors) {
  if (donors.empty())
    return;
  for (const auto& zone : zones()) {
    if (zone.spline() != spline)
      continue;
    auto prop = zone.properties()->locateOrCreate<FillColorProperty>();
    if (!prop->automaticTextureSource())
      return;
    for (auto& donor : donors)
      for (auto& p : donor)
        p = m_imageToOrig(p);
    const bool grain = prop->textureGrainOnly();
    prop->setTextureSources(donors);
    prop->setTextureGrainOnly(grain);
    prop->setAutomaticTextureSource(false);
    return;
  }
}

// Before anything uses a zone's samples: search them now for zones still waiting.
void FillZoneEditor::searchTextureSamplesNow() {
  bool waiting = false;
  for (const auto& zone : zones()) {
    auto prop = zone.properties()->locateOrDefault<FillColorProperty>();
    waiting |= prop->textureEnabled() && prop->automaticTextureSource();
  }
  if (!waiting)
    return;
  ++*m_sampleRevision;  // the background result is no longer needed
  for (const auto& zone : zones()) {
    auto prop = zone.properties()->locateOrDefault<FillColorProperty>();
    if (!prop->textureEnabled() || !prop->automaticTextureSource())
      continue;
    std::vector<QPolygonF> donors;
    try {
      donors = findMarginTextureSources(m_baseImage, zone.spline()->toPolygon(), 0.0, {}, m_offcutArea);
    } catch (const std::exception&) {
    }
    applyTextureSamples(zone.spline(), donors);
  }
}

FillZoneEditor::~FillZoneEditor() {
  ++*m_previewRevision;
  // Texture source coordinates belong to this page, never another page.
  PropertySet defaults = zones().defaultProperties();
  defaults.locateOrCreate<FillColorProperty>()->setTextureEnabled(false);
  defaults.locateOrCreate<FillColorProperty>()->setNamedFillId(QString());
  m_settings->setDefaultFillZoneProperties(defaults);
}

void FillZoneEditor::onPaint(QPainter& painter, const InteractionState& interaction) {
  if (m_qualityTimer && !m_outputPreview && interactivePreviewSize() != m_requestedPreviewSize
      && !m_qualityTimer->isActive())
    m_qualityTimer->start();
  if (m_colorPickupInteraction.isActive(interaction)) {
    return;
  }

  painter.setRenderHint(QPainter::Antialiasing, false);

  painter.setPen(Qt::NoPen);

  painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
  const bool renderedAll = !m_texturePreview.isNull() && !m_textureSourceInteraction.active(interaction);
  if (renderedAll)
    painter.drawImage(QRectF(m_baseImage.rect()), m_texturePreview, QRectF(m_texturePreview.rect()));


  for (const EditableZoneSet::Zone& zone : zones()) {
    using FCP = FillColorProperty;
    auto property = zone.properties()->locateOrDefault<FCP>();
    if (property->textureEnabled()) {
      if (isQuiet(zone.spline()))
        continue;
      QPen zonePen(QColor(255, 170, 0), 1.5);
      zonePen.setCosmetic(true);
      painter.setPen(zonePen);
      painter.setBrush(Qt::NoBrush);
      painter.drawPath(zoneAreaPath(zone.spline()->toPolygon()));
      double pixelsPerMM
          = m_baseImage.dotsPerMeterX() > 0 ? m_baseImage.dotsPerMeterX() / 1000.0 : 300.0 / constants::INCH2MM;
      if (property->textureFeatherMM() > 0) {
        QPainterPath area;
        area.addPolygon(zone.spline()->toPolygon());
        QPainterPathStroker stroke;
        stroke.setWidth(2 * property->textureFeatherMM() * pixelsPerMM);
        stroke.setJoinStyle(Qt::RoundJoin);
        QPen band(QColor(255, 210, 80), 1, Qt::DashLine);
        band.setCosmetic(true);
        painter.setPen(band);
        painter.drawPath(area.united(stroke.createStroke(area)));
      }
      QPen samplePen(QColor(0, 220, 220), 1.5, Qt::DashLine);
      samplePen.setCosmetic(true);
      painter.setPen(samplePen);
      for (const auto& donor : property->textureSources()) {
        QPolygonF sample;
        for (auto point : donor)
          sample << m_origToImage(point);
        painter.drawPolygon(sample);
      }
      painter.setPen(Qt::NoPen);
      continue;
    }
    // Solid fills must be present on the first frame, even when the supplied
    // preview is an editing base that has not had these zones composited yet.
    const QColor color(property->color());
    const QImage layer = paperLayer(m_colorAdapter(color));
    if (layer.isNull())
      painter.setBrush(m_colorAdapter(color));
    else
      painter.setBrush(QBrush(layer));  // image coordinates: the layer lines up with the page
    painter.drawPolygon(zone.spline()->toPolygon(), Qt::WindingFill);
  }
}

InteractionHandler* FillZoneEditor::createContextMenuInteraction(InteractionState& interaction) {
  // Return a standard ZoneContextMenuInteraction but with a customized menu.
  return ZoneContextMenuInteraction::create(context(), interaction, MenuCustomizer(this));
}

InteractionHandler* FillZoneEditor::createColorPickupInteraction(const EditableZoneSet::Zone& zone,
                                                                 InteractionState& interaction) {
  m_colorPickupInteraction.startInteraction(zone, interaction);
  return &m_colorPickupInteraction;
}

namespace {
// The distinct corners of an outline, in no particular order: a zone saved and read back can start
// at another corner, run the other way, and an outline with a hole ("fill outside a rectangle")
// can repeat other corners where its two rings meet (1.0.98).
std::vector<QPointF> distinctCorners(const QPolygonF& polygon) {
  std::vector<QPointF> corners;
  for (const QPointF& p : polygon) {
    bool seen = false;
    for (const QPointF& c : corners)
      if (std::abs(c.x() - p.x()) <= 0.05 && std::abs(c.y() - p.y()) <= 0.05) {
        seen = true;
        break;
      }
    if (!seen)
      corners.push_back(p);
  }
  return corners;
}
bool sameCorners(const std::vector<QPointF>& a, const std::vector<QPointF>& b) {
  if (a.size() != b.size())
    return false;
  for (const QPointF& p : a) {
    bool found = false;
    for (const QPointF& q : b)
      if (std::abs(q.x() - p.x()) <= 0.05 && std::abs(q.y() - p.y()) <= 0.05) {
        found = true;
        break;
      }
    if (!found)
      return false;
  }
  return true;
}
bool sameBox(const QRectF& a, const QRectF& b) {
  return std::abs(a.left() - b.left()) <= 0.05 && std::abs(a.top() - b.top()) <= 0.05
         && std::abs(a.right() - b.right()) <= 0.05 && std::abs(a.bottom() - b.bottom()) <= 0.05;
}
}  // namespace

void FillZoneEditor::setQuietZones(const ZoneSet& zones) {
  m_quietZones.clear();
  m_quietCache.clear();
  for (const auto& zone : zones) {
    const QPolygonF polygon = EditableSpline(editableFillZone(zone, false).spline()).toPolygon();
    m_quietZones.push_back({polygon.boundingRect(), distinctCorners(polygon)});
  }
  update();
}
void FillZoneEditor::notice(const QString& text) {
  // A message for the user (a refused Ctrl-click, "applied", …), not a hint for the current
  // action: the status bar shows it, and full-screen Fill zones shows it over the page (1.0.98).
  ensureStatusTip(text);
  emit noticeShown(text);
}
std::pair<int, int> FillZoneEditor::quietCounts() const {
  int quiet = 0, all = 0;
  for (const auto& zone : const_cast<FillZoneEditor*>(this)->zones()) {
    ++all;
    if (isQuiet(zone.spline()))
      ++quiet;
  }
  return {quiet, all};
}
void FillZoneEditor::clearQuietZones() {
  m_quietZones.clear();
  m_quietCache.clear();
  update();
}
bool FillZoneEditor::isQuiet(const EditableSpline::Ptr& spline) const {
  if (m_quietZones.empty() || !spline)
    return false;
  const QPolygonF polygon = spline->toPolygon();
  if (polygon.isEmpty())
    return false;
  const QRectF box = polygon.boundingRect();
  // Painting and every mouse move ask for each zone: the answer is kept per zone until its outline
  // changes (another point count or box).
  auto cached = m_quietCache.find(spline.get());
  if (cached != m_quietCache.end() && cached->second.size == int(polygon.size()) && sameBox(cached->second.box, box))
    return cached->second.quiet;
  bool quiet = false;
  std::vector<QPointF> corners;
  bool cornersMade = false;
  for (const QuietZone& zone : m_quietZones) {
    if (!sameBox(zone.box, box))
      continue;
    if (!cornersMade) {
      corners = distinctCorners(polygon);
      cornersMade = true;
    }
    if (sameCorners(corners, zone.corners)) {
      quiet = true;
      break;
    }
  }
  m_quietCache[spline.get()] = {int(polygon.size()), box, quiet};
  return quiet;
}

void FillZoneEditor::restoreSavedZones() {
  std::vector<EditableSpline::Ptr> old;
  for (const auto& zone : zones())
    old.push_back(zone.spline());
  for (const auto& spline : old)
    zones().removeZone(spline);
  for (const auto& zone : m_settings->fillZonesForPage(m_pageId)) {
    auto resolved = editableFillZone(zone);
    zones().addZone(std::make_shared<EditableSpline>(resolved.spline()), resolved.properties());
  }
  resetZoneTracking();
  rebuildTexturePreview();
  update();
}
void FillZoneEditor::mergeChangesToSource() {
  if (zones().begin() == zones().end()) {
    QMessageBox::information(this, tr("Merge changes into source image"), tr("There are no fill zones on this page."));
    return;
  }
  if (m_pageId.imageId().isMultiPageFile()) {
    QMessageBox::information(this, tr("Merge changes into source image"),
                             tr("Merging into a multipage source file is not supported. The source was not changed."));
    return;
  }
  const auto path = m_pageId.imageId().filePath();
  QString text = tr(
      "Merge this page's fill-zone repairs into the source image?\n\nA byte-for-byte backup will be saved beside the "
      "source. Page dimensions and visual orientation are retained. Deskew, cropping, offcut filling, grayscale "
      "conversion and background replacement are not merged. The merged zones will be cleared and STA will save the "
      "project. Image metadata may not all be retained.");
  const auto ext = QFileInfo(path).suffix().toLower();
  if (ext == "jpg" || ext == "jpeg")
    text += tr(
        "\n\nJPEG must be recompressed, which can change pixels outside the repairs. The original JPEG will remain in "
        "the backup.");
  text += "\n\n" + path;
  if (QMessageBox::question(this, tr("Merge changes into source image"), text, QMessageBox::Yes | QMessageBox::Cancel,
                            QMessageBox::Cancel)
      != QMessageBox::Yes)
    return;
  try {
    ZoneSet resolved;
    for (const auto& zone : zones())
      resolved.add(Zone(SerializableSpline(*zone.spline()).transformed(m_imageToOrig), *zone.properties()));
    const FillZoneMergeResult merged = mergeFillZonesIntoSource(path, resolved, m_originalDpmX, m_originalDpmY);
    if (!merged.success) {
      QMessageBox::warning(this, tr("Merge failed"), merged.error);
      return;
    }
    const QString backup = merged.backupPath;
    m_settings->setFillZones(m_pageId, ZoneSet());
    for (auto sub : {PageId::SINGLE_PAGE, PageId::LEFT_PAGE, PageId::RIGHT_PAGE})
      m_settings->removeOutputParams(PageId(m_pageId.imageId(), sub));
    restoreSavedZones();
    emit sourceMerged(m_pageId.imageId(), ImageLoader::load(m_pageId.imageId()));
    emit invalidateThumbnail(m_pageId);
    QMessageBox::information(
        this, tr("Fill repairs merged"),
        tr("The source image has been updated and the merged fill zones cleared.\n\nBackup:\n%1").arg(backup));
    emit projectSaveRequested();
    emit reloadRequested();
  } catch (const std::exception& error) {
    QMessageBox::warning(this, tr("Merge failed"), QString::fromUtf8(error.what()));
  }
}
void FillZoneEditor::dropUnfinishedZone() {
  // A click on the page starts a polygon zone; a menu command ends it rather than being ignored.
  if (context().cancelZoneCreation)
    context().cancelZoneCreation();
}
void FillZoneEditor::deleteAllFillZones() {
  if (zones().begin() == zones().end())
    return;
  if (QMessageBox::question(this, tr("Delete all fill zones"), tr("Delete all fill zones on this page?"),
                            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel)
      != QMessageBox::Yes)
    return;
  std::vector<EditableSpline::Ptr> old;
  for (const auto& zone : zones())
    old.push_back(zone.spline());
  for (const auto& spline : old)
    zones().removeZone(spline);
  zones().commit();
}
void FillZoneEditor::deleteAllProjectFillZones() {
  if (!m_pageSelectionAccessor || interactionState().captured())
    return;
  if (QMessageBox::question(this, tr("Delete all fill zones"),
                            tr("Delete all fill zones from all pages? Saved fill presets will remain available."),
                            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel)
      != QMessageBox::Yes)
    return;
  for (const auto& page : m_pageSelectionAccessor->projectPages()) {
    if (page.id() == m_pageId || m_settings->fillZonesForPage(page.id()).empty())
      continue;
    m_settings->setFillZones(page.id(), ZoneSet());
    emit invalidateThumbnail(page.id());
  }
  std::vector<EditableSpline::Ptr> old;
  for (const auto& zone : zones())
    old.push_back(zone.spline());
  for (const auto& spline : old)
    zones().removeZone(spline);
  if (!old.empty())
    zones().commit();
}
void FillZoneEditor::commitZones() {
  auto countConflicts = [this](const std::vector<QPolygonF>& targets, const std::vector<QPolygonF>& sources) {
    int count = 0;
    for (const auto& source : sources)
      for (const auto& target : targets) {
        try {
          validateTextureSource(m_baseImage.size(), target, source);
        } catch (const std::runtime_error&) {
          ++count;
        }
      }
    return count;
  };
  std::vector<QPolygonF> targets, sources, oldTargets, oldSources;
  for (const auto& zone : this->zones()) {
    targets.push_back(zone.spline()->toPolygon());
    auto prop = zone.properties()->locateOrDefault<FillColorProperty>();
    if (prop->textureEnabled())
      for (const auto& donor : prop->textureSources()) {
        QPolygonF source;
        for (auto p : donor)
          source << m_origToImage(p);
        sources.push_back(source);
      }
  }
  for (const auto& zone : m_settings->fillZonesForPage(m_pageId)) {
    oldTargets.push_back(fillZonePolygon(zone, m_origToImage, m_baseImage.size()));
    auto resolved = editableFillZone(zone);
    auto prop = resolved.properties().locateOrDefault<FillColorProperty>();
    if (prop->textureEnabled())
      for (const auto& donor : prop->textureSources()) {
        QPolygonF source;
        for (auto p : donor)
          source << m_origToImage(p);
        oldSources.push_back(source);
      }
  }
  const int conflicts = countConflicts(targets, sources);
  if (conflicts && conflicts >= countConflicts(oldTargets, oldSources)) {
    restoreSavedZones();
    QMessageBox::warning(this, tr("Fill zone conflicts with a texture source"),
                         tr("This edit was not saved because it makes a texture source invalid. Your previous zones "
                            "and texture settings have been kept. Select another source first."));
    return;
  }
  ZoneSet zones;

  for (const EditableZoneSet::Zone& zone : this->zones()) {
    const SerializableSpline spline = SerializableSpline(*zone.spline()).transformed(m_imageToOrig);
    zones.add(Zone(spline, *zone.properties()));
  }

  m_settings->setFillZones(m_pageId, zones);

  m_settings->markFillThumbnailPreview(m_pageId);
  rebuildTexturePreview();
  const auto params = m_settings->getParams(m_pageId);
  const auto common = params.colorParams().colorCommonOptions();
  bool onlySolid = sources.empty() && oldSources.empty();
  emit invalidateThumbnail(m_pageId);
  update();
  // Solid fills are already painted above the clean base. Keep the editor alive;
  // final output remains stale until the next Output task saves the repairs.
  if (params.colorParams().colorMode() == PAPER_GRAYSCALE && (!onlySolid || common.paperTexture().enabled))
    emit reloadRequested();
  else
    emit zonesSaved(m_pageId);
}

void FillZoneEditor::showTextureConversionScope() {
  if (!m_pageSelectionAccessor || interactionState().captured())
    return;
  auto* dialog = new ApplyColorsDialog(this, m_pageId, *m_pageSelectionAccessor, true, true);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(tr("Convert textured fills to white fills"));
  connect(dialog, static_cast<void (ApplyColorsDialog::*)(const std::set<PageId>&)>(&ApplyColorsDialog::accepted), this,
          &FillZoneEditor::convertTextureFillsToWhite);
  dialog->show();
}
void FillZoneEditor::convertTextureFillsToWhite(const std::set<PageId>& pages) {
  bool current = false;
  for (const auto& page : pages)
    if (m_settings->convertTexturedFillZonesToWhite(page)) {
      if (page != m_pageId)
        emit invalidateThumbnail(page);
      current |= page == m_pageId;
    }
  if (current) {
    m_settings->markFillThumbnailPreview(m_pageId);
    restoreSavedZones();
    emit invalidateThumbnail(m_pageId);
  }
}

void FillZoneEditor::updateRequested() {
  update();
}

QColor FillZoneEditor::toOpaque(const QColor& color) {
  QColor adapted(color);
  adapted.setAlpha(0xff);
  return adapted;
}

QColor FillZoneEditor::toGrayscale(const QColor& color) {
  const int gray = qGray(color.rgb());
  return QColor(gray, gray, gray);
}

QColor FillZoneEditor::toBlackWhite(const QColor& color) {
  const int gray = qGray(color.rgb());
  return gray < 128 ? Qt::black : Qt::white;
}

FillZoneEditor::ColorAdapter FillZoneEditor::colorAdapterFor(const QImage& image) {
  switch (image.format()) {
    case QImage::Format_Mono:
    case QImage::Format_MonoLSB:
      return &FillZoneEditor::toBlackWhite;
    case QImage::Format_Indexed8:
      if (image.allGray()) {
        return &FillZoneEditor::toGrayscale;
      }
      // fall through
    default:
      return &FillZoneEditor::toOpaque;
  }
}

/*=========================== MenuCustomizer =========================*/

std::vector<ZoneContextMenuItem> FillZoneEditor::MenuCustomizer::operator()(const EditableZoneSet::Zone& zone,
                                                                            const StdMenuItems& stdItems) {
  std::vector<ZoneContextMenuItem> items;
  items.reserve(4);
  items.emplace_back(tr("Solid fill: pick color"), boost::bind(&FillZoneEditor::createColorPickupInteraction, m_editor,
                                                               zone, boost::placeholders::_1));
  items.emplace_back(tr("Texture fill: select source area…"),
                     boost::bind(&FillZoneEditor::selectTextureSource, m_editor, zone, boost::placeholders::_1));
  if (zone.properties()->locateOrDefault<FillColorProperty>()->textureEnabled()) {
    items.emplace_back(tr("Texture fill: feather…"),
                       boost::bind(&FillZoneEditor::configureTextureFeather, m_editor, zone, boost::placeholders::_1));
    items.emplace_back(tr("Regenerate texture"),
                       boost::bind(&FillZoneEditor::regenerateTexture, m_editor, zone, boost::placeholders::_1));
  }
  items.emplace_back(tr("Join connected fill zones"),
                     boost::bind(&FillZoneEditor::joinConnected, m_editor, zone, boost::placeholders::_1));
  items.emplace_back(tr("Save as fill preset…"),
                     boost::bind(&FillZoneEditor::saveNamedFill, m_editor, zone, boost::placeholders::_1));

  items.push_back(stdItems.deleteItem);
  return items;
}
void FillZoneEditor::setTextureEvidence(const QImage& original, const QPolygonF& outputCrop) {
  if (original.isNull())
    return;
  QPolygonF from{QPointF(0, 0), QPointF(original.width(), 0), QPointF(original.width(), original.height()),
                 QPointF(0, original.height())},
      to;
  for (auto p : from)
    to << m_origToImage(p);
  QTransform map;
  if (!QTransform::quadToQuad(from, to, map))
    return;
  m_textureEvidence = QImage(m_baseImage.size(), QImage::Format_RGB32);
  m_textureEvidence.fill(Qt::black);
  {
    QPainter p(&m_textureEvidence);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setTransform(map);
    p.drawImage(QPointF(), original);
  }
  m_missingPaperMask = QImage(m_baseImage.size(), QImage::Format_Grayscale8);
  m_missingPaperMask.fill(255);
  {
    QPainter p(&m_missingPaperMask);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::black);
    p.drawPolygon(outputCrop, Qt::WindingFill);
  }
}
void FillZoneEditor::setOffcutArea(const QPolygonF& outputCrop) {
  m_offcutArea = QImage(m_baseImage.size(), QImage::Format_Grayscale8);
  m_offcutArea.fill(255);
  QPainter p(&m_offcutArea);
  p.setPen(Qt::NoPen);
  p.setBrush(Qt::black);
  p.drawPolygon(outputCrop, Qt::WindingFill);
}
QSize FillZoneEditor::interactivePreviewSize() const {
  const auto t = imageToWidget();
  const double screen = std::hypot(t.m11(), t.m12()) * devicePixelRatioF();
  double floor = 1600.0 / std::max(m_baseImage.width(), m_baseImage.height());
  // The synthesis kernel needs an eight-pixel donor. Small samples must keep
  // sufficient resolution even when the page is zoomed out.
  for (const auto& zone : zones()) {
    auto prop = zone.properties()->locateOrDefault<FillColorProperty>();
    if (!m_textureAllowed || !prop->textureEnabled())
      continue;
    for (const auto& source : prop->textureSources()) {
      if (source.size() != 4)
        continue;
      for (int i = 0; i < 4; ++i) {
        double edge = QLineF(m_origToImage(source[i]), m_origToImage(source[(i + 1) % 4])).length();
        if (edge > 0)
          floor = std::max(floor, 9.0 / edge);
      }
    }
  }
  double scale = 1.0;
  const double desired = screen >= .5 ? 1.0 : std::max(floor, screen * 1.5);
  while (scale * .5 >= desired)
    scale *= .5;
  return QSize(std::max(1, qRound(m_baseImage.width() * scale)), std::max(1, qRound(m_baseImage.height() * scale)));
}
void FillZoneEditor::setPaperBackground(const QImage& background, int opacity) {
  m_paperBackground = background;
  m_paperOpacity = opacity;
  m_paperLayers.clear();
  if (!m_outputPreview)
    rebuildTexturePreview();
  update();
}

QImage FillZoneEditor::paperLayer(const QColor& color) {
  if (m_paperBackground.isNull() || m_baseImage.isNull())
    return QImage();
  const auto found = m_paperLayers.find(color.rgb());
  if (found != m_paperLayers.end())
    return found->second;
  // The output applies solid fills, then blends the background over the whole page: a fill of
  // this colour ends up exactly as this colour blended with the background.
  QImage page(m_baseImage.size(), QImage::Format_RGB32);
  page.fill(color);
  page.setDotsPerMeterX(m_baseImage.dotsPerMeterX());
  page.setDotsPerMeterY(m_baseImage.dotsPerMeterY());
  QImage layer;
  try {
    layer = blendPaperTexture(page, m_paperBackground, m_paperOpacity);
  } catch (const std::exception&) {
    layer = QImage();
  }
  m_paperLayers[color.rgb()] = layer;
  return layer;
}

void FillZoneEditor::rebuildTexturePreview() {
  m_outputPreview = false;
  searchTextureSamplesNow();
  const auto revision = ++*m_previewRevision;
  const QSize size = interactivePreviewSize();
  m_requestedPreviewSize = size;
  QTransform map;
  map.scale(double(size.width()) / m_baseImage.width(), double(size.height()) / m_baseImage.height());
  std::vector<PreviewFill> fills;
  bool textured = false;
  for (const auto& zone : zones()) {
    const auto prop = zone.properties()->locateOrDefault<FillColorProperty>();
    QPolygonF source;
    for (auto point : prop->textureSource())
      source << m_origToImage(point);
    const bool texture = m_textureAllowed && prop->textureEnabled();
    textured |= texture;
    std::vector<QPolygonF> extras;
    for (const auto& donor : prop->extraTextureSources()) {
      QPolygonF mapped;
      for (auto point : donor)
        mapped << m_origToImage(point);
      extras.push_back(map.map(mapped));
    }
    fills.push_back({map.map(zone.spline()->toPolygon()), map.map(source), extras, m_colorAdapter(prop->color()),
                     texture, prop->textureGrainOnly(), prop->textureSeed(), prop->textureFeatherMM()});
  }
  std::vector<QImage> layers;
  for (const auto& fill : fills)
    layers.push_back(fill.texture ? QImage() : paperLayer(fill.color));
  const auto state = m_previewRevision;
  const auto delivery = m_previewDelivery;
  const auto cache = m_previewState;
  const auto presented = m_previewPresented;
  const QImage base = m_baseImage, mask = m_missingPaperMask, evidence = m_textureEvidence;
  const double ppm = (base.dotsPerMeterX() > 0 ? base.dotsPerMeterX() / 1000.0 : 300.0 / constants::INCH2MM)
                     * double(size.width()) / base.width();
  static QThreadPool pool;
  static const bool configured = []() {
    pool.setMaxThreadCount(1);
    return true;
  }();
  (void) configured;
  QElapsedTimer queued;
  queued.start();
  if (!textured) {
    // Solid zones already paint directly over the base in the GUI. Only their
    // small thumbnail needs background work, never a full RGB page canvas.
    m_texturePreview = QImage();
    pool.start(QRunnable::create([fills = std::move(fills), layers, state, delivery, cache, revision, base, size] {
      if (state->load() != revision)
        return;
      cache->valid = false;
      cache->canvas = QImage();
      cache->base = QImage();
      cache->evidence = QImage();
      cache->mask = QImage();
      auto thumbnail = base.scaled(QSize(256, 256), Qt::KeepAspectRatio, Qt::SmoothTransformation)
                           .convertToFormat(QImage::Format_RGB32);
      {
        QPainter p(&thumbnail);
        p.setPen(Qt::NoPen);
        p.scale(double(thumbnail.width()) / size.width(), double(thumbnail.height()) / size.height());
        for (size_t i = 0; i < fills.size(); ++i) {
          const auto& fill = fills[i];
          if (layers[i].isNull())
            p.setBrush(fill.color);
          else
            p.setBrush(QBrush(layers[i].scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)));
          p.drawPolygon(fill.target, Qt::WindingFill);
        }
      }
      if (state->load() == revision)
        emit delivery->completed(revision, QImage(), thumbnail, QRect(), QSize(), QString());
    }));
    return;
  }
  pool.start(QRunnable::create([queued, fills = std::move(fills), layers, state, delivery, cache, revision, base, mask,
                                evidence, size, ppm, presented] {
    PerformanceDiagnostics::event("texture.preview.queue", queued.nsecsElapsed() / 1e6, "started");
    PerformanceDiagnostics::Scope timing("texture.preview.render");
    auto cancel = [&] {
      if (state->load() != revision)
        throw std::runtime_error("Preview superseded");
    };
    try {
      cancel();
      const bool fullDelivery = cache->revision != presented->load();
      const bool fresh = !cache->valid || cache->size != size || cache->evidenceKey != evidence.cacheKey()
                         || cache->maskKey != mask.cacheKey();
      if (fresh) {
        cache->base = (base.size() == size ? base : base.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation))
                          .convertToFormat(QImage::Format_RGB32);
        cache->mask = mask.isNull() ? QImage() : mask.scaled(size, Qt::IgnoreAspectRatio, Qt::FastTransformation);
        cache->evidence
            = evidence.isNull() ? QImage() : evidence.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        cache->canvas = cache->base.copy();
        cache->size = size;
        cache->evidenceKey = evidence.cacheKey();
        cache->maskKey = mask.cacheKey();
      }
      auto bounds = [&](const PreviewFill& f) {
        double pad = f.texture ? f.feather * ppm + 3 : 2;
        QRect box
            = f.target.boundingRect().adjusted(-pad, -pad, pad, pad).toAlignedRect().intersected(cache->canvas.rect());
        // Missing corners can grow beyond a zone and into synthetic offcuts.
        // Edge repairs use the established full-page path to retain this behaviour.
        if (f.texture
            && (box.left() <= 0 || box.top() <= 0 || box.right() >= size.width() - 1
                || box.bottom() >= size.height() - 1))
          return cache->canvas.rect();
        return box;
      };
      QRect dirty = (fresh || (cache->expansive && fills != cache->fills)) ? cache->canvas.rect() : QRect();
      if (!fresh)
        for (size_t i = 0; i < std::max(fills.size(), cache->fills.size()); ++i) {
          if (i < fills.size() && i < cache->fills.size() && fills[i] == cache->fills[i])
            continue;
          if (i < fills.size())
            dirty = dirty.united(bounds(fills[i]));
          if (i < cache->fills.size())
            dirty = dirty.united(bounds(cache->fills[i]));
        }
      // Include complete overlapping zones, preserving their ordered blending.
      bool expanded = true;
      while (expanded) {
        expanded = false;
        for (const auto& fill : fills) {
          auto box = bounds(fill);
          if (box.intersects(dirty) && !dirty.contains(box)) {
            dirty = dirty.united(box);
            expanded = true;
          }
        }
      }
      dirty = dirty.intersected(cache->canvas.rect());
      int replayed = 0;
      bool restart = true;
      bool expansive = false;
      while (restart && !dirty.isEmpty()) {
        restart = false;
        {
          QPainter p(&cache->canvas);
          p.setCompositionMode(QPainter::CompositionMode_Source);
          p.drawImage(dirty, cache->base, dirty);
        }
        for (size_t index = 0; index < fills.size(); ++index) {
          const auto& fill = fills[index];
          cancel();
          if (!bounds(fill).intersects(dirty))
            continue;
          ++replayed;
          if (fill.texture) {
            auto affected
                = applyTextureFillPreview(cache->canvas, cache->base, fill.target, fill.source, fill.seed, cancel,
                                          fill.feather, ppm, cache->mask, cache->evidence, fill.extras, fill.grainOnly);
            if (affected == cache->canvas.rect())
              expansive = true;
            if (!dirty.contains(affected)) {
              dirty = cache->canvas.rect();
              restart = true;
              break;
            }
          } else {
            QPainter p(&cache->canvas);
            p.setPen(Qt::NoPen);
            if (layers[index].isNull())
              p.setBrush(fill.color);
            else
              p.setBrush(QBrush(layers[index].scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)));
            p.drawPolygon(fill.target, Qt::WindingFill);
          }
        }
      }
      cancel();
      cache->fills = fills;
      cache->valid = true;
      cache->expansive = expansive;
      cache->revision = revision;
      auto thumbnail = (dirty.isEmpty() && !fullDelivery && !fresh)
                           ? QImage()
                           : cache->canvas.scaled(QSize(256, 256), Qt::KeepAspectRatio, Qt::SmoothTransformation);
      PerformanceDiagnostics::event("texture.preview.area", 0, fresh ? "full" : "incremental",
                                    QString("%1/%2 pixels; %3 zones; %4x%5")
                                        .arg(qint64(dirty.width()) * dirty.height())
                                        .arg(qint64(size.width()) * size.height())
                                        .arg(replayed)
                                        .arg(size.width())
                                        .arg(size.height()),
                                    qint64(dirty.width()) * dirty.height() * 4);
      timing.finish("complete");
      const auto delivered = (fresh || fullDelivery) ? cache->canvas.rect() : dirty;
      emit delivery->completed(revision, delivered.isEmpty() ? QImage() : cache->canvas.copy(delivered), thumbnail,
                               delivered, size, QString());
    } catch (const std::exception& error) {
      cache->valid = false;
      timing.finish(state->load() == revision ? "failed" : "discarded");
      if (state->load() == revision)
        emit delivery->completed(revision, QImage(), QImage(), QRect(), size, QString::fromUtf8(error.what()));
    }
  }));
}
InteractionHandler* FillZoneEditor::configureTextureFeather(const EditableZoneSet::Zone& zone, InteractionState&) {
  auto prop = zone.properties()->locateOrCreate<FillColorProperty>();
  bool ok = false;
  double mm = QInputDialog::getDouble(this, tr("Texture fill feather"),
                                      tr("Blend width OUTSIDE the fill zone (mm):\nKeep this band clear of text and "
                                         "artwork. Zero disables feathering."),
                                      prop->textureFeatherMM(), 0, 20, 1, &ok);
  if (ok) {
    prop->setTextureFeatherMM(mm);
    {
      auto defaults = *zone.properties();
      defaults.locateOrCreate<FillColorProperty>()->setNamedFillId(QString());
      zones().setDefaultProperties(defaults);
    }
    zones().commit();
  }
  return context().createDefaultInteraction();
}
InteractionHandler* FillZoneEditor::selectTextureSource(const EditableZoneSet::Zone& zone,
                                                        InteractionState& interaction) {
  if (!m_textureAllowed) {
    QMessageBox::information(this, tr("Texture fill"),
                             tr("Texture fill is available in Color mode. Color to grayscale replaces the paper that "
                                "texture fill needs to sample."));
    return context().createDefaultInteraction();
  }
  m_textureSourceInteraction.start(zone, interaction);
  return &m_textureSourceInteraction;
}
InteractionHandler* FillZoneEditor::regenerateTexture(const EditableZoneSet::Zone& zone, InteractionState&) {
  zone.properties()->locateOrCreate<FillColorProperty>()->regenerateTexture();
  zones().commit();
  return context().createDefaultInteraction();
}

namespace {
// Qt rewinds inner contours with bridge edges, retaining holes under winding fill.
// Boolean operations return odd-even contours. Normalize their orientation
// before storing them in the editor's winding-fill spline representation.
QPolygonF windingPolygon(const QPainterPath& path) {
  const auto contours = path.toSubpathPolygons();
  QPolygonF polygon;
  for (int i = 0; i < contours.size(); ++i) {
    auto contour = contours[i];
    if (contour.size() < 3)
      continue;
    int depth = 0;
    for (int j = 0; j < contours.size(); ++j)
      if (i != j && contours[j].containsPoint(contour.front(), Qt::OddEvenFill))
        ++depth;
    double area = 0;
    for (int k = 0; k < contour.size(); ++k) {
      auto a = contour[k], b = contour[(k + 1) % contour.size()];
      area += a.x() * b.y() - b.x() * a.y();
    }
    if ((area > 0) != (depth % 2 == 0))
      std::reverse(contour.begin(), contour.end());
    if (contour.front() != contour.back())
      contour << contour.front();
    if (polygon.isEmpty())
      polygon = contour;
    else {
      const auto anchor = polygon.front();
      polygon << contour.front();
      polygon += contour;
      polygon << anchor;
    }
  }
  return polygon;
}
}  // namespace

InteractionHandler* FillZoneEditor::joinConnected(const EditableZoneSet::Zone& selected, InteractionState&) {
  QPainterPath joined;
  joined.setFillRule(Qt::WindingFill);
  joined.addPolygon(selected.spline()->toPolygon());
  joined.closeSubpath();
  std::vector<EditableSpline::Ptr> connected{selected.spline()};
  bool changed = true;
  while (changed) {
    changed = false;
    for (const auto& zone : zones()) {
      if (std::find(connected.begin(), connected.end(), zone.spline()) != connected.end())
        continue;
      QPainterPath candidate;
      candidate.setFillRule(Qt::WindingFill);
      candidate.addPolygon(zone.spline()->toPolygon());
      candidate.closeSubpath();
      if (joined.intersected(candidate).isEmpty())
        continue;
      joined = joined.united(candidate);
      connected.push_back(zone.spline());
      changed = true;
    }
  }
  if (connected.size() < 2) {
    QMessageBox::information(this, tr("Join connected fill zones"),
                             tr("No overlapping fill zones connect to this zone."));
    return context().createDefaultInteraction();
  }
  const QPolygonF polygon = windingPolygon(joined);
  if (polygon.size() < 3)
    return context().createDefaultInteraction();
  PropertySet properties = *selected.properties();
  const auto identity = properties.locateOrDefault<FillColorProperty>()->namedFillId();
  bool samePreset = !identity.isEmpty();
  for (const auto& zone : zones())
    if (std::find(connected.begin(), connected.end(), zone.spline()) != connected.end()
        && zone.properties()->locateOrDefault<FillColorProperty>()->namedFillId() != identity)
      samePreset = false;
  if (!samePreset)
    properties.locateOrCreate<FillColorProperty>()->setNamedFillId(QString());
  for (const auto& spline : connected)
    zones().removeZone(spline);
  zones().addZone(std::make_shared<EditableSpline>(SerializableSpline(polygon)), properties);
  zones().commit();
  return context().createDefaultInteraction();
}
InteractionHandler* FillZoneEditor::saveNamedFill(const EditableZoneSet::Zone& zone, InteractionState&) {
  const UpdatesPausedForDialog paused(this);
  QStringList choices;
  for (int i = 0; i < 5; ++i) {
    auto p = m_settings->namedFill(i);
    choices << tr("%1: %2").arg(i + 1).arg(p.zones.empty() ? tr("Empty") : p.name);
  }
  bool ok = false;
  auto choice = QInputDialog::getItem(this, tr("Fill preset"), tr("Choose hotkey (an existing slot will be replaced):"),
                                      choices, 0, false, &ok);
  if (!ok)
    return context().createDefaultInteraction();
  int slot = choices.indexOf(choice);
  auto name = QInputDialog::getText(this, tr("Fill preset"), tr("Name:"), QLineEdit::Normal,
                                    m_settings->namedFill(slot).name, &ok)
                  .trimmed();
  if (ok && !name.isEmpty()) {
    QPolygonF normalized;
    for (auto p : zone.spline()->toPolygon())
      normalized << QPointF(p.x() / m_baseImage.width(), p.y() / m_baseImage.height());
    Settings::NamedFill preset;
    preset.name = name;
    preset.id = m_settings->namedFill(slot).id;
    preset.zones.add(Zone(SerializableSpline(normalized), *zone.properties()));
    m_settings->setNamedFill(slot, preset);
    zone.properties()->locateOrCreate<FillColorProperty>()->setNamedFillId(m_settings->namedFill(slot).id);
    zones().commit();
    refreshNamedFillBar();
    notice(tr("Saved %1 on key %2. Save the project to keep it.").arg(name).arg(slot + 1));
  }
  return context().createDefaultInteraction();
}
void FillZoneEditor::applyNamedFill(int slot) {
  const auto preset = m_settings->namedFill(slot);
  if (preset.zones.empty())
    return;
  try {
    std::vector<std::pair<QPolygonF, PropertySet>> pending;
    std::vector<QPolygonF> exclusions;
    for (const auto& zone : zones())
      exclusions.push_back(zone.spline()->toPolygon());
    for (const auto& zone : preset.zones) {
      QPolygonF target;
      for (auto p : zone.spline().toPolygon())
        target << QPointF(p.x() * m_baseImage.width(), p.y() * m_baseImage.height());
      bool duplicate = false;
      QPainterPath targetPath;
      targetPath.addPolygon(target);
      for (const auto& existing : zones()) {
        QPainterPath existingPath;
        existingPath.addPolygon(existing.spline()->toPolygon());
        if (targetPath.subtracted(existingPath).isEmpty() && existingPath.subtracted(targetPath).isEmpty()) {
          const auto identity = existing.properties()->locateOrDefault<FillColorProperty>()->namedFillId();
          if (identity.isEmpty() || identity == preset.id)
            duplicate = true;
        }
      }
      if (duplicate)
        continue;
      auto properties = zone.properties();
      auto prop = properties.locateOrCreate<FillColorProperty>();
      prop->setNamedFillId(preset.id);
      prop->setOutputRelative(false);
      prop->setAutomaticTextureSource(false);
      if (prop->textureEnabled()) {
        if (!m_textureAllowed)
          throw std::runtime_error("This texture preset requires Color mode.");
        const bool grain = prop->textureGrainOnly();
        auto donors = findMarginTextureSources(m_baseImage, target, 0.0, {}, m_offcutArea);
        for (auto& donor : donors)
          for (auto& p : donor)
            p = m_imageToOrig(p);
        prop->setTextureSources(donors);
        prop->setTextureGrainOnly(grain);
      }
      pending.emplace_back(target, properties);
      exclusions.push_back(target);
    }
    for (const auto& entry : pending)
      zones().addZone(std::make_shared<EditableSpline>(SerializableSpline(entry.first)), entry.second);
    if (!pending.empty())
      zones().commit();
    notice(pending.empty() ? tr("%1 is already applied.").arg(preset.name) : tr("%1 applied.").arg(preset.name));
  } catch (const std::exception& e) {
    QMessageBox::information(this, tr("Fill preset"), QString::fromUtf8(e.what()));
  }
}

void FillZoneEditor::setPageSelectionAccessor(const PageSelectionAccessor& accessor) {
  m_pageSelectionAccessor = std::make_shared<PageSelectionAccessor>(accessor);
}
Zone FillZoneEditor::editableFillZone(const Zone& zone, bool searchSamples) const {
  const auto target = fillZonePolygon(zone, m_origToImage, m_baseImage.size());
  auto properties = zone.properties();
  auto prop = properties.locateOrCreate<FillColorProperty>();
  if (searchSamples && prop->textureEnabled() && prop->automaticTextureSource()) {
    std::vector<QPolygonF> blocked;
    for (const auto& other : m_settings->fillZonesForPage(m_pageId))
      blocked.push_back(fillZonePolygon(other, m_origToImage, m_baseImage.size()));
    auto donors = findMarginTextureSources(m_baseImage, target, 0.0, {}, m_offcutArea);
    for (auto& donor : donors)
      for (auto& p : donor)
        p = m_imageToOrig(p);
    const bool grain = prop->textureGrainOnly();
    prop->setTextureSources(donors);
    prop->setTextureGrainOnly(grain);
    prop->setAutomaticTextureSource(false);
  }
  prop->setOutputRelative(false);
  return Zone(SerializableSpline(target), properties);
}
void FillZoneEditor::showNamedFillScope(int slot, bool remove) {
  if (!m_pageSelectionAccessor || interactionState().captured())
    return;
  auto* dialog = new ApplyColorsDialog(this, m_pageId, *m_pageSelectionAccessor, true);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(remove ? tr("Remove %1 from pages").arg(m_settings->namedFill(slot).name)
                                : tr("Apply %1").arg(m_settings->namedFill(slot).name));
  connect(dialog, static_cast<void (ApplyColorsDialog::*)(const std::set<PageId>&)>(&ApplyColorsDialog::accepted), this,
          [this, slot, remove](const std::set<PageId>& pages) { applyNamedFillToPages(slot, pages, remove); });
  dialog->show();
}
void FillZoneEditor::applyNamedFillToPages(int slot, const std::set<PageId>& pages, bool remove) {
  const auto preset = m_settings->namedFill(slot);
  if (preset.zones.empty())
    return;
  int changed = 0, skipped = 0, legacyPending = 0;
  for (const auto& page : pages) {
    if (page == m_pageId)
      continue;
    const auto result = m_settings->changeNamedFillForPage(page, preset, remove);
    if (result.skipped)
      ++skipped;
    if (result.legacyPending)
      ++legacyPending;
    if (result.changed)
      ++changed;
    if (result.changed || result.legacyPending)
      emit invalidateThumbnail(page);
  }
  if (pages.count(m_pageId)) {
    if (!remove)
      applyNamedFill(slot);
    else {
      std::vector<EditableSpline::Ptr> removed;
      for (const auto& zone : zones()) {
        auto prop = zone.properties()->locateOrDefault<FillColorProperty>();
        bool matches = prop->namedFillId() == preset.id;
        // Legacy zones have no provenance. Only an unchanged exact match is
        // safe to adopt; an edited or joined shape must never be guessed.
        if (prop->namedFillId().isEmpty())
          for (const auto& item : preset.zones) {
            QPolygonF target;
            for (auto point : item.spline().toPolygon())
              target << QPointF(point.x() * m_baseImage.width(), point.y() * m_baseImage.height());
            QPainterPath a, b;
            a.setFillRule(Qt::WindingFill);
            b.setFillRule(Qt::WindingFill);
            a.addPolygon(target);
            b.addPolygon(zone.spline()->toPolygon());
            auto templateProp = item.properties().locateOrDefault<FillColorProperty>();
            if (a.subtracted(b).isEmpty() && b.subtracted(a).isEmpty() && prop->color() == templateProp->color()
                && prop->textureEnabled() == templateProp->textureEnabled())
              matches = true;
          }
        if (matches)
          removed.push_back(zone.spline());
      }
      for (const auto& spline : removed)
        zones().removeZone(spline);
      if (!removed.empty()) {
        ++changed;
        zones().commit();
      }
    }
  }
  notice(remove ? tr("%1 removed from %2 page(s). %3 older page(s) will be checked when opened or output. The preset "
                     "is still available.")
                      .arg(preset.name)
                      .arg(changed)
                      .arg(legacyPending)
                : tr("%1 applied. %n incompatible page(s) skipped.", nullptr, int(skipped)).arg(preset.name));
}

void FillZoneEditor::rememberZones() {
  m_settings->clearRecentFillZone();
  resetZoneTracking();
}

void FillZoneEditor::resetZoneTracking() {
  m_lastCreated.reset();
  m_zonesBefore.clear();
  for (const auto& zone : zones())
    m_zonesBefore.push_back(zone.spline());
}

QPolygonF FillZoneEditor::originalOutline(const EditableSpline& spline) const {
  return SerializableSpline(spline).transformed(m_imageToOrig).toPolygon();
}

namespace {
// The outline went through image and original coordinates and back, and a rebuilt editor may start the ring at
// another corner, so compare the vertices as a set with a small tolerance.
bool sameVertices(const QPolygonF& first, const QPolygonF& second) {
  constexpr double tolerance = 1e-3;
  if (first.size() != second.size())
    return false;
  for (const QPointF& point : first) {
    bool found = false;
    for (const QPointF& other : second)
      found = found || (point - other).manhattanLength() <= tolerance;
    if (!found)
      return false;
  }
  return true;
}
}  // namespace

void FillZoneEditor::adoptRecentZone() {
  QPolygonF recent;
  if (m_settings->recentFillZone(m_pageId, recent)) {
    for (const auto& zone : zones()) {
      if (sameVertices(originalOutline(*zone.spline()), recent)) {
        m_lastCreated = zone.spline();
        return;
      }
    }
  }
  // Another page, or the zone is gone: nothing to undo any more.
  m_settings->clearRecentFillZone();
}

void FillZoneEditor::noteCreatedZone() {
  std::vector<EditableSpline::Ptr> added;
  for (const auto& zone : zones())
    if (std::find(m_zonesBefore.begin(), m_zonesBefore.end(), zone.spline()) == m_zonesBefore.end())
      added.push_back(zone.spline());
  // Only a single new zone counts; joins, presets with several zones and edits do not.
  if (added.size() == 1) {
    m_lastCreated = added.front();
    m_settings->setRecentFillZone(m_pageId, originalOutline(*added.front()));
  } else {
    m_lastCreated.reset();
    m_settings->clearRecentFillZone();
  }
  m_zonesBefore.clear();
  for (const auto& zone : zones())
    m_zonesBefore.push_back(zone.spline());
}

bool FillZoneEditor::removeLastCreatedZone() {
  const auto last = m_lastCreated.lock();
  if (!last || interactionState().captured())
    return false;
  bool present = false;
  for (const auto& zone : zones())
    if (zone.spline() == last)
      present = true;
  m_lastCreated.reset();
  m_settings->clearRecentFillZone();
  if (!present)
    return false;
  zones().removeZone(last);
  zones().commit();
  notice(tr("The new fill zone was removed."));
  update();
  return true;
}

void FillZoneEditor::createInverseRectangle(const QPolygonF& rect) {
  const QRectF page(m_baseImage.rect());
  const QRectF inner = rect.boundingRect().intersected(page);
  if (inner.width() < 1 || inner.height() < 1 || inner == page) {
    notice(tr("Drag the rectangle inside the page; everything outside it becomes the fill zone."));
    return;
  }
  QPainterPath outer;
  outer.setFillRule(Qt::WindingFill);
  outer.addRect(page);
  QPainterPath hole;
  hole.addRect(inner);
  const QPolygonF polygon = windingPolygon(outer.subtracted(hole));
  if (polygon.size() < 3)
    return;
  zones().addZone(std::make_shared<EditableSpline>(SerializableSpline(polygon)), drawnZoneProperties(polygon));
  zones().commit();
}

PropertySet FillZoneEditor::drawnZoneProperties(const QPolygonF& target) {
  PropertySet properties = zones().defaultProperties();
  auto prop = properties.locateOrCreate<FillColorProperty>();
  prop->setNamedFillId(QString());
  if (m_textureAllowed && m_texturedNewZones) {
    // A sample the last zone used (chosen by hand, or found for it) carries over, as before.
    if (prop->textureEnabled() && !prop->textureSources().empty() && !prop->automaticTextureSource())
      return properties;
    // Otherwise an automatic texture: paper found for this zone, copied as it is (full texture).
    try {
      auto donors = findMarginTextureSources(m_baseImage, target, 0.0, {}, m_offcutArea);
      for (auto& donor : donors)
        for (auto& p : donor)
          p = m_imageToOrig(p);
      prop->setTextureSources(donors);
      prop->setTextureGrainOnly(false);
      if (prop->textureFeatherMM() <= 0)
        prop->setTextureFeatherMM(2);
      return properties;
    } catch (const std::exception&) {
      notice(tr("No clean paper was found for a texture, so this zone has a solid fill."));
    }
  }
  prop->setTextureEnabled(false);
  return properties;
}

void FillZoneEditor::mousePressEvent(QMouseEvent* event) {
  searchTextureSamplesNow();
  rememberZones();
  if (event->button() == Qt::LeftButton && event->modifiers() == Qt::ControlModifier
      && !interactionState().captured()) {
    m_spotClick = true;
    event->accept();
    try {
      const double ppm
          = m_baseImage.dotsPerMeterX() > 0 ? m_baseImage.dotsPerMeterX() / 1000. : 300. / constants::INCH2MM;
      const auto map = imageToWidget();
      const double scale = std::max(.01, std::hypot(map.m11(), map.m12()));
      auto target
          = isolatedSpotZone(m_baseImage, widgetToImage().map(event->position()), ppm, std::max(.9 * ppm, 8. / scale));
      // Refused only when the mark itself is already filled: its center inside a zone. A spot zone
      // that merely overlaps a neighbor's edge is fine (both fill that strip), so a speck close to
      // the edge of a "fill outside rectangle" hole can be removed too (1.0.69).
      const QPointF mark = target.boundingRect().center();
      for (const auto& zone : zones())
        if (zone.spline()->toPolygon().containsPoint(mark, Qt::WindingFill))
          throw std::runtime_error("This mark is already inside a fill zone. Edit that zone instead.");
      PropertySet properties;
      auto prop = properties.locateOrCreate<FillColorProperty>();
      if (m_textureAllowed) {
        auto donors = findMarginTextureSources(m_baseImage, target, 0.0, {}, m_offcutArea);
        for (auto& donor : donors)
          for (auto& p : donor)
            p = m_imageToOrig(p);
        prop->setTextureSources(donors);
        prop->setTextureGrainOnly(true);
        prop->setTextureFeatherMM(.15);
      } else
        prop->setColor(Qt::white);
      zones().addZone(std::make_shared<EditableSpline>(SerializableSpline(target)), properties);
      zones().commit();
    } catch (const std::exception& error) {
      notice(QString::fromUtf8(error.what()));
    }
    return;
  }

  if (event->button() == Qt::LeftButton && !interactionState().captured()) {
    m_selectedFill.reset();
    const auto point = widgetToImage().map(event->position());
    for (const auto& zone : zones())
      if (zone.spline()->toPolygon().containsPoint(point, Qt::WindingFill))
        m_selectedFill = zone.spline();
  }
  ImageViewBase::mousePressEvent(event);
}
void FillZoneEditor::mouseReleaseEvent(QMouseEvent* event) {
  if (m_spotClick && event->button() == Qt::LeftButton) {
    m_spotClick = false;
    event->accept();
    return;
  }
  ImageViewBase::mouseReleaseEvent(event);
}
QWidget* FillZoneEditor::createNamedFillBar(QWidget* parent) {
  // Built by the shared Output tab bar, so it looks like the Dewarping bar.
  const auto parts = tabbar::create(parent, "namedFillBar", "namedFillButtons", "namedFillScroll", "namedFillHint",
                                    tr("Click: polygon  •  Shift-drag: rectangle  •  Ctrl+Shift-drag: fill outside "
                                       "rectangle  •  Ctrl-click: isolated spot"));
  m_namedBar = parts.bar;
  auto* hint = parts.hint;
  hint->setToolTip(
      tr("Polygon: click to place vertices, then click the first vertex to close. Escape cancels.\n"
         "Ctrl+Shift-drag, started outside any zone: everything on the page outside the rectangle becomes "
         "one fill zone, so all four margins are filled at once.\n"
         "Right after creating a zone, Esc, Del or Backspace removes it.\n"
         "Click inside an existing zone to select it for Add or Replace."));
  refreshNamedFillBar();
  return m_namedBar;
}
void FillZoneEditor::storeSelectedFill(int slot) {
  auto selected = m_selectedFill.lock();
  for (const auto& zone : zones())
    if (zone.spline() == selected) {
      const UpdatesPausedForDialog paused(this);
      bool ok = false;
      auto previous = m_settings->namedFill(slot);
      auto name = previous.name;
      if (previous.zones.empty())
        name = QInputDialog::getText(this, tr("Fill preset"), tr("Name:"), QLineEdit::Normal, QString(), &ok).trimmed();
      else
        ok = QMessageBox::question(this, tr("Replace fill preset"), tr("Replace %1 with the selected zone?").arg(name))
             == QMessageBox::Yes;
      if (!ok || name.isEmpty())
        return;
      QPolygonF normalized;
      for (auto point : zone.spline()->toPolygon())
        normalized << QPointF(point.x() / m_baseImage.width(), point.y() / m_baseImage.height());
      Settings::NamedFill preset;
      preset.name = name;
      preset.id = m_settings->namedFill(slot).id;
      preset.zones.add(Zone(SerializableSpline(normalized), *zone.properties()));
      m_settings->setNamedFill(slot, preset);
      zone.properties()->locateOrCreate<FillColorProperty>()->setNamedFillId(m_settings->namedFill(slot).id);
      zones().commit();
      refreshNamedFillBar();
      setFocus();
      return;
    }
  QMessageBox::information(this, tr("Select a fill zone"),
                           tr("Click inside an existing fill zone to select it, then use Add or Replace."));
}
void FillZoneEditor::refreshNamedFillBar() {
  if (!m_namedBar)
    return;
  auto* row = m_namedBar->findChild<QWidget*>("namedFillButtons");
  auto* layout = qobject_cast<QHBoxLayout*>(row->layout());
  while (auto* item = layout->takeAt(0)) {
    if (item->widget())
      item->widget()->deleteLater();
    delete item;
  }
  layout->addWidget(tabbar::caption(row, tr("Presets")));
  int empty = -1;
  for (int slot = 0; slot < 5; ++slot) {
    auto preset = m_settings->namedFill(slot);
    if (preset.zones.empty()) {
      if (empty < 0)
        empty = slot;
      continue;
    }
    auto* button = new QToolButton(row);
    button->setObjectName(QString("namedFillSlot%1").arg(slot + 1));
    button->setText(QString("%1  %2").arg(slot + 1).arg(preset.name));
    button->setPopupMode(QToolButton::MenuButtonPopup);
    button->setStyleSheet(
        "QToolButton { padding-left: 8px; padding-right: 22px; } QToolButton::menu-button { width: 14px; }");
    button->setFocusPolicy(Qt::NoFocus);
    button->setToolTip(tr("Apply %1 (key %2)").arg(preset.name).arg(slot + 1));
    auto* menu = new QMenu(button);
    button->setMenu(menu);
    connect(button, &QToolButton::clicked, this, [this, slot] {
      if (!interactionState().captured()) {
        applyNamedFill(slot);
        setFocus();
      }
    });
    connect(menu->addAction(tr("Apply to…")), &QAction::triggered, this,
            [this, slot] { showNamedFillScope(slot, false); });
    connect(menu->addAction(tr("Remove from pages…")), &QAction::triggered, this,
            [this, slot] { showNamedFillScope(slot, true); });
    menu->addSeparator();
    connect(menu->addAction(tr("Rename…")), &QAction::triggered, this, [this, slot] {
      const UpdatesPausedForDialog paused(this);
      auto p = m_settings->namedFill(slot);
      bool ok = false;
      auto name = QInputDialog::getText(this, tr("Rename fill preset"), tr("Name:"), QLineEdit::Normal, p.name, &ok)
                      .trimmed();
      if (ok && !name.isEmpty()) {
        p.name = name;
        m_settings->setNamedFill(slot, p);
        refreshNamedFillBar();
      }
    });
    connect(menu->addAction(tr("Replace with selected zone…")), &QAction::triggered, this,
            [this, slot] { storeSelectedFill(slot); });
    connect(menu->addAction(tr("Delete preset…")), &QAction::triggered, this, [this, slot] {
      const UpdatesPausedForDialog paused(this);
      if (QMessageBox::question(this, tr("Delete preset"),
                                tr("Delete this saved preset? Zones already applied to pages will remain."))
          == QMessageBox::Yes) {
        m_settings->setNamedFill(slot, Settings::NamedFill());
        refreshNamedFillBar();
      }
    });
    button->ensurePolished();
    // Reserve text plus a separate menu-arrow region, including styled themes.
    button->setMinimumWidth(button->fontMetrics().horizontalAdvance(button->text())
                            + button->style()->pixelMetric(QStyle::PM_MenuButtonIndicator, nullptr, button) + 40);
    button->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    layout->addWidget(button);
  }
  auto* operations = new QToolButton(row);
  operations->setObjectName("addNamedFill");
  operations->setText(tr("Fill zone operations"));
  operations->setPopupMode(QToolButton::InstantPopup);
  operations->setFocusPolicy(Qt::TabFocus); /* (1.0.93) reachable with Tab, but a mouse click still leaves focus in the
                                               editor so keys 1-5 keep working */
  operations->setStyleSheet("QToolButton { padding-left: 8px; padding-right: 22px; }");
  operations->setMinimumWidth(operations->fontMetrics().horizontalAdvance(operations->text()) + 40);
  auto* operationsMenu = new QMenu(operations);
  operations->setMenu(operationsMenu);
  auto* add = operationsMenu->addAction(tr("Add"));
  add->setEnabled(empty >= 0);
  connect(add, &QAction::triggered, this, [this, empty] {
    dropUnfinishedZone();
    if (empty >= 0 && !interactionState().captured())
      storeSelectedFill(empty);
  });
  operationsMenu->addSeparator();
  connect(operationsMenu->addAction(tr("Delete all fill zones from this page")), &QAction::triggered, this, [this] {
    dropUnfinishedZone();
    if (!interactionState().captured())
      deleteAllFillZones();
  });
  auto* deleteProject = operationsMenu->addAction(tr("Delete all fill zones from all pages"));
  deleteProject->setEnabled(bool(m_pageSelectionAccessor));
  connect(deleteProject, &QAction::triggered, this, &FillZoneEditor::deleteAllProjectFillZones);
  if (m_textureAllowed) {
    auto* separator = operationsMenu->addSeparator();
    auto* convert = operationsMenu->addAction(tr("Convert textured fills to white fills…"));
    convert->setObjectName("convertTexturedFills");
    connect(convert, &QAction::triggered, this, &FillZoneEditor::showTextureConversionScope);
    auto updateConversion = [this, separator, convert] {
      bool found = false;
      if (m_pageSelectionAccessor)
        for (const auto& page : m_pageSelectionAccessor->projectPages())
          if (m_settings->hasTexturedFillZones(page.id())) {
            found = true;
            break;
          }
      separator->setVisible(found);
      convert->setVisible(found);
    };
    updateConversion();
    connect(operationsMenu, &QMenu::aboutToShow, this, updateConversion);
  }
  layout->addWidget(operations);
  // What new drawn zones (click, Shift-drag, Ctrl+Shift-drag) are filled with.
  layout->addSpacing(12);
  layout->addWidget(tabbar::caption(row, tr("New zones")));
  std::vector<QToolButton*> kind;
  auto* kindGroup = tabbar::group(
      row, {tr("Solid"), tr("Textured")},
      {tr("New zones get a solid fill (the default fill color, normally white)."),
       tr("New zones get a texture of paper found automatically on the page (Color mode).")},
      m_textureAllowed && m_texturedNewZones ? 1 : 0,
      [this](int index) {
        m_texturedNewZones = index == 1;
        ApplicationSettings::getInstance().setTexturedNewZonesEnabled(m_texturedNewZones);
        setFocus();
      },
      &kind);
  kindGroup->setObjectName("newZoneKind");
  if (!m_textureAllowed) {
    kindGroup->setEnabled(false);
    kindGroup->setToolTip(tr("Available in color mode. In this mode new zones get a solid fill."));
  }
  layout->addWidget(kindGroup);
  layout->addStretch();
  // Same height as every Output tab bar; computed from the font, so safe during this rebuild
  // (the live row still holds the deleted buttons and not yet shown new ones).
  tabbar::finish(m_namedBar);
}
}  // namespace output
