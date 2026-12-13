// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.


#ifndef SCANTAILOR_OUTPUT_FILLZONEEDITOR_H_
#define SCANTAILOR_OUTPUT_FILLZONEEDITOR_H_

#include <unordered_map>
#include <utility>
#include <vector>
#include <QColor>
#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <boost/function.hpp>
#include <memory>
#include <atomic>
#include <set>
#include <map>
#include "Zone.h"
#include "ZoneSet.h"

#include "ColorPickupInteraction.h"
#include "TextureSourceInteraction.h"
#include "DragHandler.h"
#include "EditableSpline.h"
#include "EditableZoneSet.h"
#include "ImagePixmapUnion.h"
#include "NonCopyable.h"
#include "PageId.h"
#include "ZoneEditorBase.h"
#include "ZoneInteractionContext.h"
#include "ZoomHandler.h"

class InteractionState;
class QPainter;
class QTimer;
class PageSelectionAccessor;

namespace output {
class Settings;
struct FillPreviewState;

class FillPreviewDelivery : public QObject {
  Q_OBJECT
 signals:
  void completed(quint64 revision,
                 const QImage& image,
                 const QImage& thumbnail,
                 const QRect& area,
                 const QSize& size,
                 const QString& error);
};

class FillZoneEditor : public ZoneEditorBase {
  Q_OBJECT
 public:
  // Check programs reach private state only through this class (FillZoneEditorTestAccess.h).
  class TestAccess;

  FillZoneEditor(const QImage& image,
                 const ImagePixmapUnion& downscaledVersion,
                 const boost::function<QPointF(const QPointF&)>& origToImage,
                 const boost::function<QPointF(const QPointF&)>& imageToOrig,
                 const PageId& pageId,
                 std::shared_ptr<Settings> settings,
                 const QImage& renderedPreview = QImage());

  ~FillZoneEditor() override;
  QWidget* createNamedFillBar(QWidget* parent);
  void setPageSelectionAccessor(const PageSelectionAccessor& accessor);
  void setTextureEvidence(const QImage& original, const QPolygonF& outputCrop);
  /** Marks the area without scanned paper, so automatic texture samples avoid it. */
  void setOffcutArea(const QPolygonF& outputCrop);
  // Background replacement is on: solid zones are drawn as the output shows them, the fill
  // colour blended with this background (a white fill shows the background paper).
  void setPaperBackground(const QImage& background, int opacity);
  void setOriginalDpm(int x, int y) {
    m_originalDpmX = x;
    m_originalDpmY = y;
  }
  const QImage& baseImage() const { return m_baseImage; }
  const PageId& pageId() const { return m_pageId; }
  /** Zones whose outlines stay hidden (full-screen preview mode): the zones that exist on arrival at the page. */
  void setQuietZones(const ZoneSet& zones);
  void clearQuietZones();
  bool isQuiet(const EditableSpline::Ptr& spline) const;
  /** For checks: how many of the editor's zones are quiet, and how many it has. */
  std::pair<int, int> quietCounts() const;
  /** Shows a message for the user in the status bar and emits noticeShown. */
  void notice(const QString& text);
  QPointF toOriginal(const QPointF& p) const { return m_imageToOrig(p); }
  /**
   * Esc belongs to the editor while it is in the middle of something Esc cancels: drawing a
   * polygon, dragging a rectangle, picking a color, choosing a texture source. Each of them holds
   * the interaction state.
   */
  bool escapeWanted() const { return interactionState().captured(); }


 public slots:
  void mergeChangesToSource();

 signals:

  void invalidateThumbnail(const PageId& pageId);
  void solidThumbnailPreview(const QImage&);
  void reloadRequested();
  // The source image was changed on disk, so the project should be saved. The window queues the save, so it
  // happens after the merge has returned.
  void projectSaveRequested();
  // Saved zones changed and no reload follows: the final output is now stale.
  void zonesSaved(const PageId& pageId);
  /** A message for the user (not a hint for the current action). */
  void noticeShown(const QString& text);
  void sourceMerged(const ImageId& imageId, const QImage& image);

 protected:
  void mousePressEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void onPaint(QPainter& painter, const InteractionState& interaction) override;

 private slots:

  void commitZones();

  void updateRequested();

 private:
  bool m_spotClick = false;
  /** Zones present before the latest action; a commit that adds exactly one zone arms m_lastCreated. */
  std::vector<EditableSpline::Ptr> m_zonesBefore;
  std::weak_ptr<EditableSpline> m_lastCreated;
  // The user did something else: forget the zone that could be undone, here and in the settings.
  void rememberZones();
  // Only restarts this editor's own bookkeeping; the settings keep the recent zone for a rebuilt editor.
  void resetZoneTracking();
  void noteCreatedZone();
  // A processing run rebuilds the editor; the zone drawn just before it is found again in the settings.
  void adoptRecentZone();
  QPolygonF originalOutline(const EditableSpline& spline) const;
  bool removeLastCreatedZone();
  void createInverseRectangle(const QPolygonF& rect);
  class MenuCustomizer;
  void refreshNamedFillBar();
  void storeSelectedFill(int slot);
  QWidget* m_namedBar = nullptr;
  std::weak_ptr<EditableSpline> m_selectedFill;
  void rebuildTexturePreview();
  QSize interactivePreviewSize() const;
  void restoreSavedZones();
  void deleteAllFillZones();
  void dropUnfinishedZone();
  void deleteAllProjectFillZones();
  void showTextureConversionScope();
  void convertTextureFillsToWhite(const std::set<PageId>& pages);
  void applyNamedFill(int slot);
  void showNamedFillScope(int slot, bool remove);
  void applyNamedFillToPages(int slot, const std::set<PageId>& pages, bool remove);
  Zone editableFillZone(const Zone& zone, bool searchSamples = true) const;
  void searchTextureSamples();
  void searchTextureSamplesNow();
  void applyTextureSamples(const EditableSpline::Ptr& spline, std::vector<QPolygonF> donors);
  bool m_outputPreview = false;  // showing the saved output (1.0.79)
  std::shared_ptr<std::atomic<quint64>> m_sampleRevision = std::make_shared<std::atomic<quint64>>(0);
  std::shared_ptr<PageSelectionAccessor> m_pageSelectionAccessor;
  InteractionHandler* saveNamedFill(const EditableZoneSet::Zone&, InteractionState&);
  InteractionHandler* joinConnected(const EditableZoneSet::Zone&, InteractionState&);
  InteractionHandler* configureTextureFeather(const EditableZoneSet::Zone& zone, InteractionState& interaction);
  InteractionHandler* selectTextureSource(const EditableZoneSet::Zone& zone, InteractionState& interaction);
  InteractionHandler* regenerateTexture(const EditableZoneSet::Zone& zone, InteractionState& interaction);


  using ColorAdapter = QColor (*)(const QColor&);

  InteractionHandler* createContextMenuInteraction(InteractionState& interaction);

  InteractionHandler* createColorPickupInteraction(const EditableZoneSet::Zone& zone, InteractionState& interaction);

  static QColor toOpaque(const QColor& color);

  static QColor toGrayscale(const QColor& color);

  static QColor toBlackWhite(const QColor& color);

  static ColorAdapter colorAdapterFor(const QImage& image);

  DragHandler m_dragHandler;
  ZoomHandler m_zoomHandler;

  ColorAdapter m_colorAdapter;
  QImage m_textureEvidence, m_missingPaperMask, m_offcutArea;
  // Background replacement: the background and, per fill colour, the page as the output shows it.
  QImage m_paperBackground;
  int m_paperOpacity = 100;
  std::map<QRgb, QImage> m_paperLayers;
  QImage paperLayer(const QColor& color);
  QImage m_baseImage, m_texturePreview;
  std::shared_ptr<FillPreviewState> m_previewState;
  QSize m_requestedPreviewSize;
  QTimer* m_qualityTimer = nullptr;
  std::shared_ptr<std::atomic<quint64>> m_previewPresented = std::make_shared<std::atomic<quint64>>(0);
  QRect m_lastPreviewArea;
  TextureSourceInteraction m_textureSourceInteraction;
  std::shared_ptr<FillPreviewDelivery> m_previewDelivery;
  std::shared_ptr<std::atomic<quint64>> m_previewRevision = std::make_shared<std::atomic<quint64>>(0);
  quint64 m_previewCompleted = 0;
  bool m_textureAllowed = false;
  // Toggle in the bar: drawn and Ctrl+Shift-drag zones get an automatic texture (Color mode only) or a solid fill.
  bool m_texturedNewZones = true;
  PropertySet drawnZoneProperties(const QPolygonF& target);
  int m_originalDpmX = 0, m_originalDpmY = 0;
  ColorPickupInteraction m_colorPickupInteraction;

  boost::function<QPointF(const QPointF&)> m_origToImage;
  boost::function<QPointF(const QPointF&)> m_imageToOrig;
  PageId m_pageId;
  struct QuietZone {
    QRectF box;
    std::vector<QPointF> corners;
  };
  std::vector<QuietZone> m_quietZones;  // the zones the page had when it was opened (full-screen Fill zones)
  struct QuietAnswer {
    int size = 0;
    QRectF box;
    bool quiet = false;
  };
  mutable std::unordered_map<const EditableSpline*, QuietAnswer> m_quietCache;
  std::shared_ptr<Settings> m_settings;
};
}  // namespace output
#endif  // ifndef SCANTAILOR_OUTPUT_FILLZONEEDITOR_H_
