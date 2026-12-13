#include <QDataStream>
#include <QDateTime>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QPair>
#include <QThread>
#include <QVBoxLayout>
#include <QWaitCondition>
#include "AppLog.h"
#include "OutputCleanup.h"
#include "OutputParams.h"
#include "OutputWriteError.h"
#include "PerformanceDiagnostics.h"
#include "filters/output/render/FillEditingCache.h"
// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include <QDomDocument>
#include <QLocale>
#include <QSlider>
#include <QStackedWidget>
#include <QToolButton>
#include "Task.h"
#include "filters/output/editing/OutputTabBar.h"
#include "filters/output/render/GrayscaleTonePreview.h"
#include "filters/output/restoration/TextureFill.h"

#include <DewarpingPointMapper.h>
#include <PolygonUtils.h>
#include <UnitsProvider.h>
#include <core/TiffWriter.h>

#include <QDir>
#include <QVBoxLayout>
#include <QPushButton>
#include "FillColorProperty.h"
#include <boost/bind/bind.hpp>
#include <utility>

#include <QApplication>
#include <QElapsedTimer>
#include <QMessageBox>
#include <QShortcut>
#include <QStatusTipEvent>
#include "../../Utils.h"
#include "DebugImagesImpl.h"
#include "DisabledReason.h"
#include "Dpm.h"
#include "ErrorWidget.h"
#include "FillZoneComparator.h"
#include "Filter.h"
#include "FilterData.h"
#include "FilterUiInterface.h"
#include "ImageLoader.h"
#include "OptionsWidget.h"
#include "OutputFileWrites.h"
#include "OutputFreshness.h"
#include "PictureZoneComparator.h"
#include "ProcessPlan.h"
#include "RenderParams.h"
#include "Settings.h"
#include "TaskStatus.h"
#include "TextureFailurePlan.h"
#include "ThumbnailPixmapCache.h"
#include "Utils.h"
#include "filters/output/editing/DespeckleView.h"
#include "filters/output/editing/DewarpingView.h"
#include "filters/output/editing/FillZoneEditor.h"
#include "filters/output/editing/ImageView.h"
#include "filters/output/editing/PictureZoneEditor.h"
#include "filters/output/editing/TabbedImageView.h"
#include "filters/output/render/DespeckleState.h"
#include "filters/output/render/DespeckleVisualization.h"
#include "filters/output/render/OutputGenerator.h"
#include "filters/output/render/OutputImageBuilder.h"
#include "filters/output/render/OutputImageWithForeground.h"
#include "filters/output/render/OutputImageWithOriginalBackground.h"
#include "filters/output/restoration/PaperTexture.h"

using namespace imageproc;
using namespace dewarping;

namespace output {
namespace {
QImage timedPreview(const QImage& image, const QString& label) {
  QElapsedTimer timer;
  timer.start();
  auto result = ImageView::createDownscaledImage(image);
  PerformanceDiagnostics::event("preview.downscale", timer.nsecsElapsed() / 1e6, "complete", label);
  return result;
}
}  // namespace
class TextureErrorResult : public FilterResult {
 public:
  TextureErrorResult(std::shared_ptr<Filter> filter,
                     PageFailure failure,
                     QString message,
                     std::function<void()> recover = {},
                     std::function<void()> repair = {},
                     std::function<void()> edit = {})
      : m_filter(std::move(filter)),
        m_failure(std::move(failure)),
        m_message(std::move(message)),
        m_recover(std::move(recover)),
        m_repair(std::move(repair)),
        m_edit(std::move(edit)) {}
  std::shared_ptr<AbstractFilter> filter() override { return m_filter; }
  PageFailure failure() const override { return m_failure; }
  void updateUI(FilterUiInterface* ui) override {
    m_filter->optionsWidget()->postUpdateUI();
    ui->setOptionsWidget(m_filter->optionsWidget(), FilterUiInterface::KEEP_OWNERSHIP);
    if (!m_recover) {
      ui->setImageWidget(new ErrorWidget(m_message.toHtmlEscaped()), FilterUiInterface::TRANSFER_OWNERSHIP);
      return;
    }
    auto* panel = new QWidget;
    auto* layout = new QVBoxLayout(panel);
    layout->addWidget(new ErrorWidget(m_message.toHtmlEscaped()));
    if (m_edit) {
      auto* edit = new QPushButton(QObject::tr("Open Fill Zones to fix sources manually"), panel);
      layout->addWidget(edit);
      QObject::connect(edit, &QPushButton::clicked, panel, [callback = m_edit] { callback(); });
    }
    if (m_repair) {
      auto* repair = new QPushButton(QObject::tr("Find replacement sources and keep texture fills"), panel);
      layout->addWidget(repair);
      QObject::connect(repair, &QPushButton::clicked, panel, [callback = m_repair] { callback(); });
    }
    auto* recover = new QPushButton(QObject::tr("Switch texture zones on this page back to solid fill"), panel);
    layout->addWidget(recover);
    layout->addStretch();
    QObject::connect(recover, &QPushButton::clicked, panel, [callback = m_recover] { callback(); });
    ui->setImageWidget(panel, FilterUiInterface::TRANSFER_OWNERSHIP);
  }

 private:
  std::shared_ptr<Filter> m_filter;
  PageFailure m_failure;
  QString m_message;
  std::function<void()> m_recover, m_repair, m_edit;
};
class Task::UiUpdater : public FilterResult {
  Q_DECLARE_TR_FUNCTIONS(output::Task::UiUpdater)
 public:
  UiUpdater(std::shared_ptr<Filter> filter,
            std::shared_ptr<Settings> settings,
            std::unique_ptr<DebugImages> dbgImg,
            const Params& params,
            const ImageTransformation& xform,
            const QRect& virtContentRect,
            const PageId& pageId,
            const QImage& origImage,
            const QImage& outputImage,
            const QImage& fillZoneBaseImage,
            const BinaryImage& pictureMask,
            const DespeckleState& despeckleState,
            const DespeckleVisualization& despeckleVisualization,
            bool batch,
            bool debug,
            std::shared_ptr<ThumbnailPixmapCache> sourceThumbnailCache,
            ImageViewTab activeTab,
            QString outputFilePath = QString(),
            QImage toneBase = QImage(),
            QImage toneBackground = QImage(),
            QImage fillBackground = QImage(),
            int fillBackgroundOpacity = 100);

  void updateUI(FilterUiInterface* ui) override;

  std::shared_ptr<AbstractFilter> filter() override { return m_filter; }

 private:
  using TabRects = std::unordered_map<ImageViewTab, QRectF, std::hash<int>>;
  struct PointMappers {
    boost::function<QPointF(const QPointF&)> origToOutput;
    boost::function<QPointF(const QPointF&)> outputToOrig;
  };

  // The sections of updateUI. They are members so that tr() keeps the context output::Task::UiUpdater.
  void attachTonePreview(ImageView* imageView, OptionsWidget* optWidget);
  std::unique_ptr<QWidget> buildDewarpingTab(OptionsWidget* optWidget, TabRects& rects);
  void addDewarpingModeAndDepth(const tabbar::Parts& parts, OptionsWidget* optWidget);
  void addDewarpingButtons(const tabbar::Parts& parts, OptionsWidget* optWidget);
  void addDewarpingViewSwitch(const tabbar::Parts& parts,
                              OptionsWidget* optWidget,
                              QStackedWidget* stack,
                              const QString& gridHint,
                              const QString& resultHint,
                              bool resultView);
  std::unique_ptr<QWidget> buildPictureZonesTab(OptionsWidget* optWidget, TabRects& rects);
  PointMappers pointMappers() const;
  std::unique_ptr<QWidget> buildFillZonesTab(OptionsWidget* optWidget,
                                             const PointMappers& mappers,
                                             TabRects& rects,
                                             FillZoneEditor** fillEditor);
  std::unique_ptr<QWidget> buildDespeckleTab(OptionsWidget* optWidget, TabRects& rects);
  void installMergeShortcut(TabbedImageView* tabWidget,
                            FillZoneEditor* fillEditor,
                            const PointMappers& mappers,
                            OptionsWidget* optWidget);
  static void mergeFillZonesToSource(FillZoneEditor* fillEditor,
                                     const QImage& base,
                                     const PointMappers& mappers,
                                     const PageId& page,
                                     const std::shared_ptr<Settings>& settings,
                                     const std::shared_ptr<ThumbnailPixmapCache>& cache,
                                     OptionsWidget* optWidget,
                                     QWidget* parent,
                                     int dpmX,
                                     int dpmY);
  void installFillPresetKeys(QWidget* outputView, OptionsWidget* optWidget);
  static void applyFillPresetKey(int slot,
                                 const std::shared_ptr<Settings>& settings,
                                 const PageId& page,
                                 OptionsWidget* optWidget,
                                 QWidget* outputView);
  static void undoFillPresetKey(const std::shared_ptr<Settings>& settings,
                                const PageId& page,
                                OptionsWidget* optWidget,
                                QWidget* outputView);
  void addTabs(TabbedImageView* tabWidget,
               OptionsWidget* optWidget,
               std::unique_ptr<QWidget> outputView,
               std::unique_ptr<QWidget> pictureZoneEditor,
               std::unique_ptr<QWidget> fillZoneEditor,
               std::unique_ptr<QWidget> dewarpingView,
               std::unique_ptr<QWidget> despeckleView);

  std::shared_ptr<Filter> m_filter;
  std::shared_ptr<Settings> m_settings;
  std::unique_ptr<DebugImages> m_dbg;
  Params m_params;
  ImageTransformation m_xform;
  QRect m_virtContentRect;
  PageId m_pageId;
  QString m_outputFilePath;
  std::shared_ptr<ThumbnailPixmapCache> m_sourceThumbnailCache;
  QImage m_origImage;
  QImage m_downscaledOrigImage;
  QImage m_outputImage;
  QImage m_toneBase, m_toneBackground, m_fillBackground;
  int m_fillBackgroundOpacity = 100;
  QImage m_fillZoneBaseImage, m_downscaledFillZoneBaseImage;
  QImage m_downscaledOutputImage;
  BinaryImage m_pictureMask;
  DespeckleState m_despeckleState;
  DespeckleVisualization m_despeckleVisualization;
  bool m_batchProcessing;
  ImageViewTab m_activeTab;
  bool m_debug;
};


Task::Task(std::shared_ptr<Filter> filter,
           std::shared_ptr<Settings> settings,
           std::shared_ptr<ThumbnailPixmapCache> thumbnailCache,
           const PageId& pageId,
           const OutputFileNameGenerator& outFileNameGen,
           const ImageViewTab lastTab,
           const bool batch,
           const bool debug)
    : m_filter(std::move(filter)),
      m_settings(std::move(settings)),
      m_thumbnailCache(std::move(thumbnailCache)),
      m_pageId(pageId),
      m_outFileNameGen(outFileNameGen),
      m_lastTab(lastTab),
      m_batchProcessing(batch),
      m_debug(debug) {
  if (debug) {
    m_dbg = std::make_unique<DebugImagesImpl>();
  }
}

Task::~Task() = default;

namespace {
// The fill preset last applied with a number key in the Output tab, so Esc, Del or
// Backspace can remove it again. It survives the reload that shows the result, and is
// dropped when another tab is chosen, after the undo, or when it was for another page.
struct OutputPresetUndo {
  PageId page;
  Settings::NamedFill preset;
  bool armed = false;
};
OutputPresetUndo& outputPresetUndo() {
  static OutputPresetUndo undo;
  return undo;
}
void showOutputStatus(QWidget* view, const QString& text) {
  if (!view || !view->window())
    return;
  QStatusTipEvent tip(text);
  QApplication::sendEvent(view->window(), &tip);
}
}  // namespace

namespace {
// Serialises work on one output page across worker threads, so a Fill Zones
// render-ahead and the visit to that page never write its files at the same time.
// Re-entrant on the owning thread (process() calls itself for a second pass).
class PageWorkLock {
 public:
  PageWorkLock(QString key, const TaskStatus& status) : m_key(std::move(key)) {
    QMutexLocker locker(&mutex());
    auto& owners = table();
    for (;;) {
      auto it = owners.find(m_key);
      if (it == owners.end()) {
        owners.insert(m_key, {QThread::currentThread(), 1});
        return;
      }
      if (it->first == QThread::currentThread()) {
        ++it->second;
        return;
      }
      released().wait(&mutex(), 50);
      status.throwIfCancelled();
    }
  }
  ~PageWorkLock() {
    QMutexLocker locker(&mutex());
    auto it = table().find(m_key);
    if (it != table().end() && --it->second == 0) {
      table().erase(it);
      released().wakeAll();
    }
  }
  PageWorkLock(const PageWorkLock&) = delete;
  PageWorkLock& operator=(const PageWorkLock&) = delete;

 private:
  static QMutex& mutex() {
    static QMutex m;
    return m;
  }
  static QWaitCondition& released() {
    static QWaitCondition c;
    return c;
  }
  static QHash<QString, QPair<QThread*, int>>& table() {
    static QHash<QString, QPair<QThread*, int>> t;
    return t;
  }
  QString m_key;
};
}  // namespace

// What process() found out about a render: the image, or the page to show when a texture fill failed.
struct RenderAttempt {
  std::unique_ptr<OutputImage> image;  // Set when the render succeeded.
  FilterResultPtr failure;             // Set instead when a texture fill error page must be shown.
};

namespace {
class UnchangedOutput final : public FilterResult {
 public:
  explicit UnchangedOutput(std::shared_ptr<AbstractFilter> filter) : m_filter(std::move(filter)) {}
  void updateUI(FilterUiInterface*) override {}
  std::shared_ptr<AbstractFilter> filter() override { return m_filter; }

 private:
  std::shared_ptr<AbstractFilter> m_filter;
};

// A view that shows a page whose output was not written: it looks like \p inner but counts as a failed page.
class FailedView final : public FilterResult {
 public:
  FailedView(FilterResultPtr inner, PageFailure failure) : m_inner(std::move(inner)), m_failure(std::move(failure)) {}
  void updateUI(FilterUiInterface* ui) override { m_inner->updateUI(ui); }
  std::shared_ptr<AbstractFilter> filter() override { return m_inner->filter(); }
  PageFailure failure() const override { return m_failure; }

 private:
  FilterResultPtr m_inner;
  PageFailure m_failure;
};

QImage loadImageIgnoringErrors(const QString& path) {
  try {
    return ImageLoader::load(path);
  } catch (const std::bad_alloc&) {
    throw;
  } catch (const std::exception&) {
  }
  return QImage();
}

QImage loadSplitLayers(const ProcessPlan& plan) {
  OutputImageBuilder imageBuilder;
  QFile foregroundFile(plan.paths.foreground);
  if (foregroundFile.open(QIODevice::ReadOnly)) {
    imageBuilder.setForegroundImage(ImageLoader::load(plan.paths.foreground));
  }
  QFile backgroundFile(plan.paths.background);
  if (backgroundFile.open(QIODevice::ReadOnly)) {
    imageBuilder.setBackgroundImage(ImageLoader::load(plan.paths.background));
  }
  if (plan.renderParams.originalBackground()) {
    QFile originalBackgroundFile(plan.paths.originalBackground);
    if (originalBackgroundFile.open(QIODevice::ReadOnly)) {
      imageBuilder.setOriginalBackgroundImage(ImageLoader::load(plan.paths.originalBackground));
    }
  }
  return *imageBuilder.build();
}

// Loads the stored output and the masks the current tab needs. Returns false when the page must be rendered again.
bool loadExportedOutput(const ProcessPlan& plan, PageImages& images) {
  {
    PerformanceDiagnostics::Scope readOutput("output.load", plan.paths.output);
    images.output = ImageLoader::load(plan.paths.output);
    readOutput.finish(images.output.isNull() ? "failed" : "complete");
  }
  if (images.output.isNull() && plan.renderParams.splitOutput()) {
    images.output = loadSplitLayers(plan);
  }
  if (images.output.isNull()) {
    return false;
  }

  if (plan.needPictureEditor) {
    QFile automaskFile(plan.paths.automask);
    if (automaskFile.open(QIODevice::ReadOnly)) {
      images.automask = BinaryImage(ImageLoader::load(plan.paths.automask));
    }
    if (images.automask.isNull() || images.automask.size() != images.output.size()) {
      return false;
    }
  }

  if (plan.needSpecklesImage) {
    QFile specklesFile(plan.paths.speckles);
    if (specklesFile.open(QIODevice::ReadOnly)) {
      images.speckles = BinaryImage(ImageLoader::load(plan.paths.speckles));
    }
    if (images.speckles.isNull()) {
      return false;
    }
  }
  return true;
}

void openFillZonesTab(const std::shared_ptr<Filter>& filter) {
  filter->optionsWidget()->tabChanged(TAB_FILL_ZONES);
  emit filter->optionsWidget()->reloadRequested();
}

// Gives every texture zone a new source where its old one no longer fits, and keeps the texture fills.
void repairTextureSources(const std::shared_ptr<Settings>& settings,
                          const PageId& page,
                          const std::shared_ptr<Filter>& filter,
                          const QImage& source) {
  try {
    auto saved = settings->fillZonesForPage(page);
    std::vector<QPolygonF> exclusions;
    for (const auto& zone : saved)
      exclusions.push_back(zone.spline().toPolygon());
    ZoneSet fixed;
    for (const auto& zone : saved) {
      PropertySet props = zone.properties();
      auto prop = props.locateOrCreate<FillColorProperty>();
      bool invalid = false;
      if (prop->textureEnabled())
        for (const auto& target : saved) {
          try {
            validateTextureSource(source.size(), target.spline().toPolygon(), prop->textureSource());
          } catch (const std::runtime_error&) {
            invalid = true;
          }
        }
      if (invalid)
        prop->setTextureSource(findMarginTextureSource(source, zone.spline().toPolygon(), exclusions));
      fixed.add(Zone(zone.spline(), props));
    }
    settings->setFillZones(page, fixed);
    settings->removeOutputParams(page);
    emit filter->optionsWidget()->reloadRequested();
  } catch (const std::exception& error) {
    QMessageBox::warning(filter->optionsWidget(), QObject::tr("Texture sources unchanged"),
                         QString::fromUtf8(error.what()));
  }
}

void switchTextureZonesToSolid(const std::shared_ptr<Settings>& settings,
                               const PageId& page,
                               const std::shared_ptr<Filter>& filter) {
  ZoneSet solid;
  for (const auto& zone : settings->fillZonesForPage(page)) {
    PropertySet props = zone.properties();
    props.locateOrCreate<FillColorProperty>()->setTextureEnabled(false);
    solid.add(Zone(zone.spline(), props));
  }
  settings->setFillZones(page, solid);
  settings->removeOutputParams(page);
  emit filter->optionsWidget()->reloadRequested();
}

void writeSplitLayers(const OutputImage& image, const ProcessPlan& plan, ExportWrites& writes) {
  auto* outputImageWithForeground = dynamic_cast<const OutputImageWithForeground*>(&image);

  QDir().mkdir(plan.paths.foregroundDir);
  QDir().mkdir(plan.paths.backgroundDir);
  if (!writes.writeTiff(plan.paths.foreground, outputImageWithForeground->getForegroundImage())
      || !writes.writeTiff(plan.paths.background, outputImageWithForeground->getBackgroundImage())) {
    writes.invalidateParams = true;
  }

  if (plan.renderParams.originalBackground()) {
    auto* outputImageWithOrigBg = dynamic_cast<const OutputImageWithOriginalBackground*>(&image);

    QDir().mkdir(plan.paths.originalBackgroundDir);
    if (!writes.writeTiff(plan.paths.originalBackground, outputImageWithOrigBg->getOriginalBackgroundImage())) {
      writes.invalidateParams = true;
    }
  }
}

// Deletes an output file only if it is still the one STA recorded for it. Anything else in the output
// folder (a file from another program or an edited copy) stays, and the log names it. The settings keep the
// list so Project info can tell the user.
void removeOwnFileOrLog(Settings& settings, const QString& filePath, const OutputFileParams* recorded) {
  if (!cleanup::removeOwnOutputFile(filePath, recorded)) {
    AppLog::write(QStringLiteral("warning"),
                  QStringLiteral("output file kept, it is not as STA wrote it: ") + filePath);
    settings.noteKeptFile(QDir::toNativeSeparators(filePath));
  }
}

// \p previous is what STA stored for the page before this render; the new record replaces it afterwards.
void removeUnusedLayerFiles(Settings& settings, const ProcessPlan& plan, const OutputParams* previous) {
  if (!plan.renderParams.originalBackground()) {
    removeOwnFileOrLog(settings, plan.paths.originalBackground,
                       previous ? &previous->originalBackgroundFileParams() : nullptr);
  }
  if (!plan.renderParams.splitOutput()) {
    removeOwnFileOrLog(settings, plan.paths.foreground, previous ? &previous->foregroundFileParams() : nullptr);
    removeOwnFileOrLog(settings, plan.paths.background, previous ? &previous->backgroundFileParams() : nullptr);
  }
}

void writePageMasks(const ProcessPlan& plan, const ExportTargets& targets, PageImages& images, ExportWrites& writes) {
  if (targets.speckles && images.speckles.isNull()) {
    // Even if despeckling didn't actually take place, we still need
    // to write an empty speckles file.  Making it a special case
    // is simply not worth it.
    BinaryImage(images.output.size(), WHITE).swap(images.speckles);
  }

  if (targets.automask) {
    // Note that QDir::mkdir() will fail if the parent directory,
    // that is $OUT/cache doesn't exist. We want that behaviour,
    // as otherwise when loading a project from a different machine,
    // a whole bunch of bogus directories would be created.
    QDir().mkdir(plan.paths.automaskDir);
    // Also note that QDir::mkdir() will fail if the directory already exists,
    // so we ignore its return value here.
    if (!writes.writeTiff(plan.paths.automask, images.automask.toQImage())) {
      writes.invalidateParams = true;
    }
  }
  if (targets.speckles) {
    if (!core::Utils::makePath(plan.paths.specklesDir)) {
      writes.invalidateParams = true;
      writes.unwrittenFiles << plan.paths.speckles;
    } else if (!writes.writeTiff(plan.paths.speckles, images.speckles.toQImage())) {
      writes.invalidateParams = true;
    }
  }
}
}  // namespace

FilterResultPtr Task::checkRequiredPaperTexture(const Params& params) const {
  const auto& texture = params.colorParams().colorCommonOptions().paperTexture();
  const bool textureRequired = params.colorParams().colorMode() == PAPER_GRAYSCALE
                               && params.colorParams().colorCommonOptions().paperRestoration().enabled
                               && texture.enabled && !texture.skip;
  if (!textureRequired) {
    return nullptr;
  }
  try {
    QString path = m_settings->texturePath(m_pageId);
    if (path.isEmpty()) {
      throw std::runtime_error("Choose the required paper background in Color to grayscale.");
    }
    loadPaperTexture(path);
  } catch (const std::runtime_error& e) {
    const QString path = m_settings->texturePath(m_pageId);
    const PageFailure failure{PageFailureReason::PaperBackgroundMissing, QDir::toNativeSeparators(path)};
    return std::make_shared<TextureErrorResult>(m_filter, failure, QString::fromUtf8(e.what()) + "\n" + path);
  }
  return nullptr;
}

QImage Task::loadNeutralToneBase(const ProcessPlan& plan) const {
  const auto path = neutralToneCachePath(plan, m_settings->getParams(m_pageId));
  QImage neutralToneBase;
  if (validateFillEditingCache(path, plan.generator.outputImageSize())) {
    neutralToneBase = loadImageIgnoringErrors(path);
    if (neutralToneBase.size() != plan.generator.outputImageSize() || neutralToneBase.depth() != 8
        || !neutralToneBase.isGrayscale())
      neutralToneBase = QImage();
  }
  return neutralToneBase;
}

QImage Task::loadReusablePaperBase(const ProcessPlan& plan) const {
  QImage reusableBase = loadImageIgnoringErrors(paperBaseCachePath(plan, m_settings->getParams(m_pageId)));
  if (reusableBase.size() != plan.generator.outputImageSize())
    reusableBase = QImage();
  return reusableBase;
}

bool Task::reuseSolidFillPreview(const TaskStatus& status, const ProcessPlan& plan, PageImages& images) {
  const auto stored = m_settings->getOutputParams(m_pageId);
  const bool storedMatches = stored && stored->outputImageParams().matches(plan.imageParams)
                             && PictureZoneComparator::equal(stored->pictureZones(), plan.pictureZones)
                             && stored->sourceFileParams().matches(OutputFileParams(plan.exportedFiles.source))
                             && plan.exportedFiles.output.exists()
                             && stored->outputFileParams().matches(OutputFileParams(plan.exportedFiles.output));
  if (!storedMatches) {
    return false;
  }
  images.output
      = OutputGenerator::applySolidFillZones(images.reusableBase, plan.fillZones, plan.xform.transform(), status);
  m_thumbnailCache->recreateThumbnail(ImageId(plan.paths.output), images.output);
  m_settings->markFillThumbnailPreview(m_pageId);
  PerformanceDiagnostics::event("timing.legacy", 0, "measured", "solid fill preview reused; export deferred");
  return true;
}

std::unique_ptr<OutputImage> Task::renderFromToneBase(const TaskStatus& status,
                                                      const ProcessPlan& plan,
                                                      const PageImages& images) const {
  const auto paper = plan.common.paperRestoration();
  const auto texture = plan.common.paperTexture();
  QImage background;
  if (texture.enabled && !texture.skip)
    background = loadPaperTexture(m_settings->texturePath(m_pageId));
  auto composed
      = composeGrayscaleTone(images.neutralToneBase, paper.tone, paper.whitePoint, !plan.params.isBlackOnWhite(),
                             plan.fillZones, plan.xform.transform(), background, texture.opacity, status);
  auto outputImage = OutputImageBuilder().setImage(composed).build();
  PerformanceDiagnostics::event("tone.base", 0, "reused");
  return outputImage;
}

void Task::writePaperBaseCache(const ProcessPlan& plan, const QImage& paperBase) const {
  if (plan.reusableSolidBase
      || validateFillEditingCache(paperBaseCachePath(plan, m_settings->getParams(m_pageId)),
                                  plan.generator.outputImageSize())) {
    return;
  }
  PerformanceDiagnostics::Scope cacheTiming("paper_base.write");
  const auto cachePath = paperBaseCachePath(plan, m_settings->getParams(m_pageId));
  QDir().mkpath(QFileInfo(cachePath).absolutePath());
  writeCacheImage(cachePath, paperBase);
  cacheTiming.finish("complete");
}

std::unique_ptr<OutputImage> Task::renderFromPaperBase(const TaskStatus& status,
                                                       const FilterData& data,
                                                       ProcessPlan& plan,
                                                       PageImages& images,
                                                       DistortionModel& distortionModel) {
  if (images.reusableBase.isNull() || (plan.toneEligible && images.neutralToneBase.isNull())) {
    ZoneSet emptyFills;
    images.reusableBase = plan.generator
                              .process(status, data, plan.pictureZones, emptyFills, distortionModel,
                                       plan.params.depthPerception(), nullptr, nullptr, nullptr, m_pageId, m_settings,
                                       nullptr, true, plan.toneEligible ? &images.neutralToneBase : nullptr)
                              ->toImage();
    writePaperBaseCache(plan, images.reusableBase);
    PerformanceDiagnostics::event("paper_base", 0, "rendered");
  } else {
    PerformanceDiagnostics::event("paper_base", 0, "reused");
  }
  auto composed
      = OutputGenerator::applySolidFillZones(images.reusableBase, plan.fillZones, plan.xform.transform(), status);
  const auto texture = plan.common.paperTexture();
  if (texture.enabled && !texture.skip) {
    QImage background;
    {
      PerformanceDiagnostics::Scope load("paper_background.load");
      background = loadPaperTexture(m_settings->texturePath(m_pageId));
      load.finish("complete");
    }
    PerformanceDiagnostics::Scope blend("paper_background.blend");
    composed = blendPaperTexture(composed, background, texture.opacity);
    blend.finish("complete");
  }
  return OutputImageBuilder().setImage(composed).build();
}

std::unique_ptr<OutputImage> Task::renderFull(const TaskStatus& status,
                                              const FilterData& data,
                                              ProcessPlan& plan,
                                              PageImages& images,
                                              DistortionModel& distortionModel,
                                              const ExportTargets& targets) {
  return plan.generator.process(status, data, plan.pictureZones, plan.fillZones, distortionModel,
                                plan.params.depthPerception(), targets.automask ? &images.automask : nullptr,
                                targets.speckles ? &images.speckles : nullptr, m_dbg.get(), m_pageId, m_settings,
                                (!m_debug && !plan.fillZones.empty()) ? &images.capturedBase : nullptr, false,
                                plan.toneEligible ? &images.neutralToneBase : nullptr);
}

RenderAttempt Task::renderOutput(const TaskStatus& status,
                                 const FilterData& data,
                                 ProcessPlan& plan,
                                 PageImages& images,
                                 DistortionModel& distortionModel,
                                 const ExportTargets& targets) {
  RenderAttempt attempt;
  try {
    switch (chooseRenderRoute(plan, !images.neutralToneBase.isNull())) {
      case RenderRoute::FromToneBase:
        attempt.image = renderFromToneBase(status, plan, images);
        break;
      case RenderRoute::FromPaperBase:
        attempt.image = renderFromPaperBase(status, data, plan, images, distortionModel);
        break;
      case RenderRoute::Full:
        attempt.image = renderFull(status, data, plan, images, distortionModel, targets);
        break;
    }
  } catch (const std::runtime_error& e) {
    attempt.failure = textureFailureResult(status, data, plan, distortionModel, e);
  }
  return attempt;
}

FilterResultPtr Task::fillZonesRecoveryView(const TaskStatus& status,
                                            const FilterData& data,
                                            const ProcessPlan& plan,
                                            const DistortionModel& distortionModel) {
  ZoneSet empty, pictures = plan.pictureZones;
  auto model = distortionModel;
  auto clean = plan.generator
                   .process(status, data, pictures, empty, model, plan.params.depthPerception(), nullptr, nullptr,
                            nullptr, m_pageId, m_settings)
                   ->toImage();
  auto recoveryParams = m_settings->getParams(m_pageId);
  recoveryParams.setDistortionModel(model);
  // No output is written on this path, so the page is reported as failed although its view is the editor.
  auto view = std::make_shared<UiUpdater>(
      m_filter, m_settings, std::move(m_dbg), recoveryParams, plan.xform, plan.generator.outputContentRect(), m_pageId,
      data.origImage(), clean, clean, BinaryImage(), DespeckleState(clean, BinaryImage(), 0, plan.params.outputDpi()),
      DespeckleVisualization(), false, m_debug, m_thumbnailCache, TAB_FILL_ZONES);
  return std::make_shared<FailedView>(std::move(view), PageFailure{PageFailureReason::TextureFill, QString()});
}

FilterResultPtr Task::textureFailureResult(const TaskStatus& status,
                                           const FilterData& data,
                                           const ProcessPlan& plan,
                                           const DistortionModel& distortionModel,
                                           const std::runtime_error& error) {
  const QString message = QString::fromUtf8(error.what());
  // The type of the error decides, never its wording. Do not overwrite output with a silent fallback: offer a
  // recovery that leaves zone shapes editable if crop/DPI changes invalidate a sample.
  TextureFailureContext context;
  context.paperGrayscale = plan.params.colorParams().colorMode() == COLOR_GRAYSCALE;
  context.batchProcessing = m_batchProcessing;
  context.onFillZonesTab = m_lastTab == TAB_FILL_ZONES;
  const TextureFailurePlan outcome = planTextureFailure(error, context);
  const PageFailure failure{outcome.reason, QString()};
  if (outcome.showFillZones) {
    return fillZonesRecoveryView(status, data, plan, distortionModel);
  }
  auto settings = m_settings;
  auto page = m_pageId;
  auto filter = m_filter;
  std::function<void()> edit;
  if (outcome.offerEdit)
    edit = [filter] { openFillZonesTab(filter); };
  std::function<void()> repair;
  if (outcome.offerRepair)
    repair
        = [settings, page, filter, source = data.origImage()] { repairTextureSources(settings, page, filter, source); };
  std::function<void()> recover;
  if (outcome.offerSolidFill)
    recover = [settings, page, filter] { switchTextureZonesToSolid(settings, page, filter); };
  return std::make_shared<TextureErrorResult>(filter, failure, message, recover, repair, edit);
}

void Task::reloadParamsAfterRender(ProcessPlan& plan, const DistortionModel& distortionModel) {
  plan.params = m_settings->getParams(m_pageId);

  if (((plan.params.dewarpingOptions().dewarpingMode() == AUTO)
       || (plan.params.dewarpingOptions().dewarpingMode() == MARGINAL))
      && distortionModel.isValid()) {
    // A new distortion model was generated.
    // We need to save it to be able to modify it manually.
    plan.params.setDistortionModel(distortionModel);
    m_settings->setParams(m_pageId, plan.params);
    plan.imageParams.setDistortionModel(distortionModel);
  }
}

bool Task::needsSecondPassForLegacyFills(const ProcessPlan& plan, const DistortionModel& distortionModel) {
  if (m_settings->legacyNamedFillRemovals(m_pageId).empty()) {
    return false;
  }
  // An automatic dewarp model was not available before this pass. Use
  // the generated model on a second pass, before exporting anything.
  if (distortionModel.isValid()) {
    return true;
  }
  m_settings->resolveLegacyNamedFillRemovals(
      m_pageId, [transform = plan.xform.transform()](const QPointF& point) { return transform.map(point); },
      plan.generator.outputImageSize());
  return !FillZoneComparator::equal(plan.fillZones, m_settings->fillZonesForPage(m_pageId));
}

void Task::refreshImageParams(ProcessPlan& plan) const {
  // Saving refreshed params and output processing params.
  plan.imageParams.setBlackOnWhite(m_settings->getParams(m_pageId).isBlackOnWhite());
  plan.imageParams.setOutputProcessingParams(m_settings->getOutputProcessingParams(m_pageId));
}

bool Task::writeMainOutput(const ProcessPlan& plan, const QImage& image, ExportWrites& writes) {
  if (!writes.writeTiff(plan.paths.output, image)) {
    writes.invalidateParams = true;
    return false;
  }
  deleteMutuallyExclusiveOutputFiles();
  return true;
}

void Task::storeOutputParams(const ProcessPlan& plan, const ExportTargets& targets, const ExportWrites& writes) {
  if (writes.invalidateParams) {
    m_settings->removeOutputParams(m_pageId);
    if (!writes.unwrittenFiles.isEmpty()) {
      // Shown as a processing error naming the files; batch processing stops at this page.
      QStringList names;
      for (const QString& path : writes.unwrittenFiles) {
        names << QDir::toNativeSeparators(path);
      }
      throw OutputWriteError(QObject::tr("The output could not be written to:\n%1\n\n"
                                         "Check that the disk has free space, that the output folder can be written "
                                         "to, and that no other program keeps the files open.")
                                 .arg(names.join('\n')),
                             names);
    }
  } else {
    // Note that we can't reuse *_file_info objects
    // as we've just overwritten those files.
    const OutputParams outParams(
        plan.imageParams, OutputFileParams(plan.exportedFiles.source), OutputFileParams(QFileInfo(plan.paths.output)),
        plan.renderParams.splitOutput() ? OutputFileParams(QFileInfo(plan.paths.foreground)) : OutputFileParams(),
        plan.renderParams.splitOutput() ? OutputFileParams(QFileInfo(plan.paths.background)) : OutputFileParams(),
        plan.renderParams.originalBackground() ? OutputFileParams(QFileInfo(plan.paths.originalBackground))
                                               : OutputFileParams(),
        targets.automask ? OutputFileParams(QFileInfo(plan.paths.automask)) : OutputFileParams(),
        targets.speckles ? OutputFileParams(QFileInfo(plan.paths.speckles)) : OutputFileParams(), plan.pictureZones,
        plan.fillZones);

    m_settings->setOutputParams(m_pageId, outParams);
  }
}

FilterResultPtr Task::renderAndExport(const TaskStatus& status,
                                      const FilterData& data,
                                      const QPolygonF& contentRectPhys,
                                      ProcessPlan& plan,
                                      PageImages& images) {
  // Even in batch processing mode we should still write automask, because it
  // will be needed when we view the results back in interactive mode.
  // The same applies even more to speckles file, as we need it not only
  // for visualization purposes, but also for re-doing despeckling at
  // different levels without going through the whole output generation process.
  const ExportTargets targets = exportTargets(plan);  // From plan.params before the reload below.

  images.automask = BinaryImage();
  images.speckles = BinaryImage();

  // OutputGenerator will write a new distortion model
  // there, if dewarping mode is AUTO.
  DistortionModel distortionModel;
  if (plan.params.dewarpingOptions().dewarpingMode() == MANUAL) {
    distortionModel = plan.params.distortionModel();
  }

  // The record of the files STA wrote last time, read before storeOutputParams replaces it: it decides
  // which old layer files may be deleted.
  const std::unique_ptr<OutputParams> previousParams = m_settings->getOutputParams(m_pageId);

  ExportWrites writes;
  {
    RenderAttempt attempt = renderOutput(status, data, plan, images, distortionModel, targets);
    if (attempt.failure) {
      return attempt.failure;
    }

    reloadParamsAfterRender(plan, distortionModel);
    if (needsSecondPassForLegacyFills(plan, distortionModel)) {
      return process(status, data, contentRectPhys);
    }
    refreshImageParams(plan);

    if (plan.renderParams.splitOutput()) {
      writeSplitLayers(*attempt.image, plan, writes);
    }
    images.output = *attempt.image;
  }

  // The old layers go only after the main file is written, so a failed write leaves them in place.
  if (writeMainOutput(plan, images.output, writes)) {
    removeUnusedLayerFiles(*m_settings, plan, previousParams.get());
  }
  writePageMasks(plan, targets, images, writes);
  storeOutputParams(plan, targets, writes);  // Throws when a file could not be written.
  m_thumbnailCache->recreateThumbnail(ImageId(plan.paths.output), images.output);
  return nullptr;
}

QImage Task::renderCleanBase(const TaskStatus& status, const FilterData& data, const ProcessPlan& plan) const {
  ZoneSet pictures = plan.pictureZones, emptyFills;
  DistortionModel model = plan.params.distortionModel();
  return plan.generator
      .process(status, data, pictures, emptyFills, model, plan.params.depthPerception(), nullptr, nullptr, nullptr,
               m_pageId, m_settings)
      ->toImage();
}

QImage Task::buildFillZoneBase(const TaskStatus& status,
                               const FilterData& data,
                               const ProcessPlan& plan,
                               const PageImages& images) {
  if (!images.capturedBase.isNull()) {
    PerformanceDiagnostics::event("editing_base.capture", 0, "reused");
    return images.capturedBase;
  }
  if (plan.reusableSolidBase) {
    if (!images.reusableBase.isNull()) {
      return images.reusableBase;
    }
    if (plan.fillZones.empty()) {
      return images.output;
    }
    return renderCleanBase(status, data, plan);
  }
  if (plan.reusablePaperBase) {
    QImage cleanGray = images.reusableBase;
    if (cleanGray.isNull()) {
      cleanGray = loadImageIgnoringErrors(paperBaseCachePath(plan, m_settings->getParams(m_pageId)));
    }
    if (!cleanGray.isNull() && cleanGray.size() == plan.generator.outputImageSize()) {
      const auto texture = plan.common.paperTexture();
      const QImage base
          = texture.enabled && !texture.skip
                ? blendPaperTexture(cleanGray, loadPaperTexture(m_settings->texturePath(m_pageId)), texture.opacity)
                : cleanGray;
      PerformanceDiagnostics::event("paper_base", 0, "editing_reused");
      return base;
    }
    return renderCleanBase(status, data, plan);
  }
  const QImage base = renderCleanBase(status, data, plan);
  status.throwIfCancelled();
  return base;
}

QImage Task::fillZoneEditingBase(const TaskStatus& status,
                                 const FilterData& data,
                                 const ProcessPlan& plan,
                                 const PageImages& images,
                                 bool needReprocess) {
  // Solid grayscale repairs do not alter this base; retain it across edits.
  const QString cachePath = fillEditingBasePath(plan, m_settings->getParams(m_pageId));
  const QDir cacheDir(QFileInfo(cachePath).absolutePath());
  QImage cachedBase;
  if (!needReprocess || plan.reusableSolidBase) {
    cachedBase = loadImageIgnoringErrors(cachePath);
  }
  status.throwIfCancelled();
  if (!cachedBase.isNull() && cachedBase.size() == plan.generator.outputImageSize()) {
    stampFillEditingCache(cachePath, cachedBase.size());
    PerformanceDiagnostics::event("timing.legacy", 0, "measured", "fill editing base cache hit");
    return cachedBase;
  }

  const QImage base = buildFillZoneBase(status, data, plan, images);
  status.throwIfCancelled();
  if (core::Utils::makePath(cacheDir.absolutePath())) {
    PerformanceDiagnostics::Scope cacheTiming("editing_base.write");
    if (writeCacheImage(cachePath, base)) {
      // One owned cache version per output page. Never remove output or source files.
      removeOtherCacheVersions(cacheDir, plan.fillCachePrefix, cachePath);
    }
    cacheTiming.finish("complete");
  }
  return base;
}

void Task::storeNeutralToneBase(const TaskStatus& status,
                                const ProcessPlan& plan,
                                const QImage& neutralToneBase) const {
  // The cached source info is compared with a fresh one: the source must not have changed while rendering.
  if (!plan.toneEligible || neutralToneBase.isNull()
      || !OutputFileParams(plan.exportedFiles.source)
              .matches(OutputFileParams(QFileInfo(plan.exportedFiles.source.absoluteFilePath())))) {
    return;
  }
  status.throwIfCancelled();
  const auto path = neutralToneCachePath(plan, m_settings->getParams(m_pageId));
  if (validateFillEditingCache(path, neutralToneBase.size())) {
    return;
  }
  PerformanceDiagnostics::Scope timing("tone.base.write");
  const QDir dir(QFileInfo(path).absolutePath());
  if (core::Utils::makePath(dir.absolutePath()) && writeCacheImage(path, neutralToneBase)) {
    removeOtherCacheVersions(dir, plan.fillCachePrefix, path);
  }
  timing.finish("complete");
}

FilterResultPtr Task::makeUiResult(const FilterData& data,
                                   const ProcessPlan& plan,
                                   const PageImages& images,
                                   const QImage& fillZoneBase,
                                   const DespeckleState& despeckleState,
                                   const DespeckleVisualization& despeckleVisualization) {
  const ColorCommonOptions& common = plan.common;
  QImage toneBackground, fillBackground;
  if (!m_batchProcessing && m_lastTab == TAB_OUTPUT && !images.neutralToneBase.isNull() && common.paperTexture().enabled
      && !common.paperTexture().skip)
    toneBackground = loadPaperTexture(m_settings->texturePath(m_pageId));
  // The output blends the background over the page after solid fills are applied, so a white fill
  // shows background paper. The Fill Zones editor needs the same background to draw fills that way.
  // Same rule as the output (OutputGenerator::addPaperTexture): Color to grayscale with the paper
  // converted to grayscale.
  if (!m_batchProcessing && m_lastTab == TAB_FILL_ZONES && plan.params.colorParams().colorMode() == PAPER_GRAYSCALE
      && common.paperRestoration().enabled && common.paperTexture().enabled && !common.paperTexture().skip)
    fillBackground = loadPaperTexture(m_settings->texturePath(m_pageId));
  return std::make_shared<UiUpdater>(
      m_filter, m_settings, std::move(m_dbg), plan.params, plan.xform, plan.generator.outputContentRect(), m_pageId,
      data.origImage(), images.output, fillZoneBase, images.automask, despeckleState, despeckleVisualization,
      m_batchProcessing, m_debug, m_thumbnailCache, m_lastTab, plan.paths.output, images.neutralToneBase,
      toneBackground, fillBackground, common.paperTexture().opacity);
}

FilterResultPtr Task::process(const TaskStatus& status, const FilterData& data, const QPolygonF& contentRectPhys) {
  const PageWorkLock pageLock(m_outFileNameGen.filePathFor(m_pageId), status);
  QElapsedTimer pageTimer;
  pageTimer.start();
  status.throwIfCancelled();

  const Params params = m_settings->getParams(m_pageId);
  if (FilterResultPtr textureError = checkRequiredPaperTexture(params)) {
    return textureError;
  }
  const TaskMode mode{m_batchProcessing, m_lastTab, m_debug};
  ProcessPlan plan = buildProcessPlan(*m_settings, m_pageId, m_outFileNameGen, mode, params, data, contentRectPhys);
  bool needReprocess = !plan.freshness.current();
  if (m_batchProcessing && !needReprocess) {
    // A caller may bypass the batch preflight. Current exports still require
    // no TIFF decoding, editing-cache preparation or thumbnail recreation.
    PerformanceDiagnostics::event("output.task", pageTimer.nsecsElapsed() / 1e6, "unchanged_export");
    return std::make_shared<UnchangedOutput>(m_filter);
  }

  PageImages images;
  if (!needReprocess) {
    needReprocess = !loadExportedOutput(plan, images);
  }
  if (shouldLoadNeutralToneBase(plan, needReprocess)) {
    images.neutralToneBase = loadNeutralToneBase(plan);
  }
  if (needReprocess && plan.reusablePaperBase) {
    images.reusableBase = loadReusablePaperBase(plan);
  }
  // A Fill Zones revisit needs a current preview, not a recompressed export.
  // Keep the exported metadata stale so Output / batch output still saves repairs.
  if (needReprocess && mayReuseSolidFillPreview(plan, !images.reusableBase.isNull())
      && reuseSolidFillPreview(status, plan, images)) {
    needReprocess = false;
  }
  if (needReprocess) {
    if (FilterResultPtr earlyResult = renderAndExport(status, data, contentRectPhys, plan, images)) {
      return earlyResult;
    }
  }

  const ColorMode colorMode = plan.params.colorParams().colorMode();
  const bool showDespeckling = m_lastTab == TAB_DESPECKLING && (colorMode == BLACK_AND_WHITE || colorMode == MIXED);
  const DespeckleState despeckleState(showDespeckling ? images.output : QImage(),
                                      m_lastTab == TAB_DESPECKLING ? images.speckles : BinaryImage(),
                                      plan.params.despeckleLevel(), plan.params.outputDpi());
  DespeckleVisualization despeckleVisualization;
  if (showDespeckling) {
    // Because constructing DespeckleVisualization takes a noticeable
    // amount of time, we only do it if we are sure we'll need it.
    // Otherwise it will get constructed on demand.
    despeckleVisualization = despeckleState.visualize();
  }
  QImage fillZoneBase = images.output;
  if (needsFillZoneBase(plan, !images.capturedBase.isNull())) {
    fillZoneBase = fillZoneEditingBase(status, data, plan, images, needReprocess);
  }
  storeNeutralToneBase(status, plan, images.neutralToneBase);
  PerformanceDiagnostics::event("output.task", pageTimer.nsecsElapsed() / 1e6, needReprocess ? "processed" : "reused",
                                m_pageId.imageId().filePath());
  return makeUiResult(data, plan, images, fillZoneBase, despeckleState, despeckleVisualization);
}  // Task::process

/**
 * Delete output files mutually exclusive to m_pageId.
 */
void Task::deleteMutuallyExclusiveOutputFiles() {
  // Only a file STA recorded for the other variant is deleted (removeOwnFileOrLog).
  auto removeVariant = [this](PageId::SubPage subPage) {
    const PageId other(m_pageId.imageId(), subPage);
    const std::unique_ptr<OutputParams> recorded = m_settings->getOutputParams(other);
    removeOwnFileOrLog(*m_settings, m_outFileNameGen.filePathFor(other),
                       recorded ? &recorded->outputFileParams() : nullptr);
  };
  switch (m_pageId.subPage()) {
    case PageId::SINGLE_PAGE:
      removeVariant(PageId::LEFT_PAGE);
      removeVariant(PageId::RIGHT_PAGE);
      break;
    case PageId::LEFT_PAGE:
    case PageId::RIGHT_PAGE:
      removeVariant(PageId::SINGLE_PAGE);
      break;
  }
}

/*============================ Task::UiUpdater ==========================*/

Task::UiUpdater::UiUpdater(std::shared_ptr<Filter> filter,
                           std::shared_ptr<Settings> settings,
                           std::unique_ptr<DebugImages> dbgImg,
                           const Params& params,
                           const ImageTransformation& xform,
                           const QRect& virtContentRect,
                           const PageId& pageId,
                           const QImage& origImage,
                           const QImage& outputImage,
                           const QImage& fillZoneBaseImage,
                           const BinaryImage& pictureMask,
                           const DespeckleState& despeckleState,
                           const DespeckleVisualization& despeckleVisualization,
                           const bool batch,
                           const bool debug,
                           std::shared_ptr<ThumbnailPixmapCache> sourceThumbnailCache,
                           ImageViewTab activeTab,
                           QString outputFilePath,
                           QImage toneBase,
                           QImage toneBackground,
                           QImage fillBackground,
                           int fillBackgroundOpacity)
    : m_filter(std::move(filter)),
      m_settings(std::move(settings)),
      m_dbg(std::move(dbgImg)),
      m_params(params),
      m_xform(xform),
      m_virtContentRect(virtContentRect),
      m_pageId(pageId),
      m_outputFilePath(std::move(outputFilePath)),
      m_sourceThumbnailCache(std::move(sourceThumbnailCache)),
      m_origImage(origImage),
      m_downscaledOrigImage((activeTab == TAB_DEWARPING || activeTab == TAB_PICTURE_ZONES)
                                ? timedPreview(origImage, "source preview")
                                : QImage()),
      m_outputImage(outputImage),
      m_toneBase(std::move(toneBase)),
      m_toneBackground(std::move(toneBackground)),
      m_fillBackground(std::move(fillBackground)),
      m_fillBackgroundOpacity(fillBackgroundOpacity),
      m_fillZoneBaseImage(fillZoneBaseImage),
      // The views build these quick previews themselves if a paint ever needs one; pages are
      // drawn from the sharp version, so building them on every visit cost ~20 ms for nothing.
      m_downscaledFillZoneBaseImage(),
      m_downscaledOutputImage(),
      m_pictureMask(pictureMask),
      m_despeckleState(despeckleState),
      m_despeckleVisualization(despeckleVisualization),
      m_batchProcessing(batch),
      m_activeTab(activeTab),
      m_debug(debug) {}

void Task::UiUpdater::attachTonePreview(ImageView* imageView, OptionsWidget* optWidget) {
  if (m_toneBase.isNull() || m_debug
      || !grayscaleTonePreviewEligible(m_params, m_settings->fillZonesForPage(m_pageId))) {
    return;
  }
  const auto fills = m_settings->fillZonesForPage(m_pageId), pictures = m_settings->pictureZonesForPage(m_pageId);
  const auto config = m_params;
  const auto backgroundPath = m_settings->texturePath(m_pageId);
  const auto sourceStamp = OutputFileParams(QFileInfo(m_pageId.imageId().filePath()));
  auto* preview = new GrayscaleTonePreview(m_toneBase, fills, m_xform.transform(), m_toneBackground,
                                           m_params.colorParams().colorCommonOptions().paperTexture().opacity,
                                           !m_params.isBlackOnWhite(), imageView);
  auto compatible = [settings = m_settings, page = m_pageId, config, fills, pictures, backgroundPath, sourceStamp] {
    return sameGrayscaleToneContext(settings->getParams(page), config)
           && FillZoneComparator::equal(settings->fillZonesForPage(page), fills)
           && PictureZoneComparator::equal(settings->pictureZonesForPage(page), pictures)
           && settings->texturePath(page) == backgroundPath
           && sourceStamp.matches(OutputFileParams(QFileInfo(page.imageId().filePath())));
  };
  QObject::connect(optWidget, &OptionsWidget::grayscaleToneRequested, preview,
                   [preview, page = m_pageId, compatible](const PageId& changed, int tone, int white, bool* handled) {
                     if (changed == page && compatible()) {
                       preview->request(tone, white);
                       *handled = true;
                     }
                   });
  QObject::connect(preview, &GrayscaleTonePreview::ready, imageView,
                   [view = imageView, settings = m_settings, page = m_pageId, cache = m_sourceThumbnailCache,
                    path = m_outputFilePath, optWidget, compatible](const QImage& image, const QImage& small,
                                                                    const QImage& thumbnail, int tone, int white) {
                     const auto paper = settings->getParams(page).colorParams().colorCommonOptions().paperRestoration();
                     if (!compatible() || paper.tone != tone || paper.whitePoint != white)
                       return;
                     if (view->replaceImage(image, small)) {
                       if (!path.isEmpty()) {
                         cache->publishEditingThumbnail(ImageId(path), thumbnail);
                         settings->markToneThumbnailPreview(page);
                       }
                       emit optWidget->invalidateThumbnail(page);
                     }
                   });
  QObject::connect(preview, &GrayscaleTonePreview::failed, optWidget, &OptionsWidget::reloadRequested);
}

void Task::UiUpdater::addDewarpingModeAndDepth(const tabbar::Parts& parts, OptionsWidget* optWidget) {
  const DewarpingMode modes[] = {OFF, AUTO, MARGINAL, MANUAL};
  const DewarpingMode mode = m_params.dewarpingOptions().dewarpingMode();
  int current = 0;
  for (int i = 0; i < 4; ++i)
    if (modes[i] == mode)
      current = i;
  parts.row->addWidget(tabbar::caption(parts.bar, tr("Mode")));
  parts.row->addWidget(tabbar::group(
      parts.bar, {tr("Off"), tr("Auto"), tr("Marginal"), tr("Manual")},
      {tr("No dewarping."), tr("Detect the page curve from the text lines (experimental)."),
       tr("Detect the curve from the page edges (experimental)."), tr("Use the curves as you placed them.")},
      current, [optWidget, modes](int index) { optWidget->setDewarpingModeFromBar(modes[index]); }));
  auto* depthCaption = tabbar::caption(parts.bar, tr("Depth"));
  parts.row->addSpacing(8);
  parts.row->addWidget(depthCaption);
  auto* depth = new QSlider(Qt::Horizontal, parts.bar);
  depth->setObjectName("dewarpingDepth");
  depth->setFixedWidth(120);
  depth->setRange(qRound(DepthPerception::minValue() * 10), qRound(DepthPerception::maxValue() * 10));
  depth->setValue(qRound(optWidget->depthPerception().value() * 10));
  depth->setToolTip(tr("How deep the page curves away near the spine. Higher stretches the text near the spine more."));
  auto* depthValue = new QLabel(QLocale().toString(optWidget->depthPerception().value(), 'f', 1), parts.bar);
  depthValue->setMinimumWidth(24);
  parts.row->addWidget(depth);
  parts.row->addWidget(depthValue);
  for (QWidget* control : std::initializer_list<QWidget*>{depthCaption, depth, depthValue}) {
    setDisabledReason(control, tr("Used when dewarping is Auto or Manual."));
    control->setEnabled(mode != OFF);
  }
  QObject::connect(depth, &QSlider::valueChanged, optWidget, [optWidget, depthValue](int value) {
    optWidget->setDepthFromBar(value);
    depthValue->setText(QLocale().toString(0.1 * value, 'f', 1));
  });
  QObject::connect(depth, &QSlider::sliderReleased, optWidget, [optWidget] { optWidget->commitDepthFromBar(); });
}

void Task::UiUpdater::addDewarpingButtons(const tabbar::Parts& parts, OptionsWidget* optWidget) {
  const DewarpingMode mode = m_params.dewarpingOptions().dewarpingMode();
  auto* post = tabbar::button(parts.bar, tr("Post deskew"), tr("Deskew the page again after dewarping."));
  post->setObjectName("dewarpingPostDeskew");
  post->setCheckable(true);
  post->setChecked(m_params.dewarpingOptions().needPostDeskew());
  setDisabledReason(post, tr("Used when dewarping is Auto or Manual."));
  post->setEnabled(mode != OFF);
  QObject::connect(post, &QToolButton::clicked, optWidget,
                   [optWidget](bool on) { optWidget->setPostDeskewFromBar(on); });
  parts.row->addWidget(post);
  auto* reset = tabbar::button(parts.bar, tr("Reset"),
                               tr("Turn dewarping off for this page and forget its grid and depth. Choose Auto "
                                  "again for a freshly detected grid."));
  reset->setObjectName("dewarpingReset");
  QObject::connect(reset, &QToolButton::clicked, optWidget, [optWidget] { optWidget->resetDewarpingFromBar(); });
  parts.row->addWidget(reset);
}

void Task::UiUpdater::addDewarpingViewSwitch(const tabbar::Parts& parts,
                                             OptionsWidget* optWidget,
                                             QStackedWidget* stack,
                                             const QString& gridHint,
                                             const QString& resultHint,
                                             bool resultView) {
  parts.row->addSpacing(8);
  parts.row->addWidget(tabbar::caption(parts.bar, tr("View")));
  parts.row->addWidget(tabbar::group(
      parts.bar, {tr("Grid"), tr("Result")},
      {tr("The scan with the dewarping grid; drag the curves here."), tr("The dewarped page as it will be saved.")},
      resultView ? 1 : 0, [optWidget, stack, hint = parts.hint, gridHint, resultHint](int index) {
        optWidget->setDewarpResultView(index == 1);
        stack->setCurrentIndex(index);
        hint->setText(index == 1 ? resultHint : gridHint);
      }));
  parts.row->addStretch(1);
  auto* apply = tabbar::button(parts.bar, tr("Apply to…"),
                               tr("Copy this page's dewarping mode and Post deskew to other pages."));
  apply->setObjectName("dewarpingApply");
  QObject::connect(apply, &QToolButton::clicked, optWidget, [optWidget] { optWidget->showApplyDewarping(); });
  parts.row->addWidget(apply);
}

std::unique_ptr<QWidget> Task::UiUpdater::buildDewarpingTab(OptionsWidget* optWidget, TabRects& rects) {
  std::unique_ptr<QWidget> dewarpingView = std::make_unique<QWidget>();
  if (m_activeTab != TAB_DEWARPING) {
    return dewarpingView;
  }
  auto view = std::make_unique<DewarpingView>(
      m_origImage, m_downscaledOrigImage, m_xform.transform(),
      PolygonUtils::convexHull(
          std::vector<QPointF>(m_xform.resultingPreCropArea().begin(), m_xform.resultingPreCropArea().end())),
      m_virtContentRect, m_pageId, m_params.dewarpingOptions(), m_params.distortionModel(),
      optWidget->depthPerception());

  QObject::connect(optWidget, SIGNAL(depthPerceptionChanged(double)), view.get(), SLOT(depthPerceptionChanged(double)));
  QObject::connect(view.get(), SIGNAL(distortionModelChanged(const dewarping::DistortionModel&)), optWidget,
                   SLOT(distortionModelChanged(const dewarping::DistortionModel&)));
  {
    // The Dewarping tab: the shared Output tab bar above a Grid / Result switch.
    auto holder = std::make_unique<QWidget>();
    auto* box = new QVBoxLayout(holder.get());
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(0);
    const QString gridHint = tr(
        "Click a blue curve to add a point  •  Drag a point (Ctrl or Shift: along an axis)  •  D deletes the point "
        "under the cursor  •  Editing switches to Manual");
    const QString resultHint = tr("Showing the dewarped page. Switch to Grid to edit the curves.");
    const bool result = optWidget->dewarpResultView();
    auto parts = tabbar::create(holder.get(), "dewarpingBar", "dewarpingButtons", "dewarpingScroll", "dewarpingHint",
                                result ? resultHint : gridHint);
    addDewarpingModeAndDepth(parts, optWidget);
    addDewarpingButtons(parts, optWidget);
    auto* stack = new QStackedWidget(holder.get());
    addDewarpingViewSwitch(parts, optWidget, stack, gridHint, resultHint, result);
    tabbar::finish(parts.bar);
    box->addWidget(parts.bar);
    stack->addWidget(view.release());
    stack->addWidget(new ImageView(m_outputImage, m_downscaledOutputImage));
    stack->setCurrentIndex(result ? 1 : 0);
    box->addWidget(stack, 1);
    dewarpingView = std::move(holder);
  }
  rects.insert(std::pair<ImageViewTab, QRectF>(TAB_DEWARPING, m_xform.resultingPreCropArea().boundingRect()));
  return dewarpingView;
}

std::unique_ptr<QWidget> Task::UiUpdater::buildPictureZonesTab(OptionsWidget* optWidget, TabRects& rects) {
  const QPixmap downscaledOrigPixmap(m_activeTab == TAB_PICTURE_ZONES ? QPixmap::fromImage(m_downscaledOrigImage)
                                                                      : QPixmap());
  std::unique_ptr<QWidget> pictureZoneEditor;
  if (m_activeTab != TAB_PICTURE_ZONES)
    pictureZoneEditor = std::make_unique<QWidget>();
  else if (m_pictureMask.isNull()) {
    pictureZoneEditor = std::make_unique<ErrorWidget>(tr("Picture zones are only available in Mixed mode."));
  } else {
    pictureZoneEditor = std::make_unique<output::PictureZoneEditor>(m_origImage, downscaledOrigPixmap, m_pictureMask,
                                                                    m_xform.transform(), m_xform.resultingPreCropArea(),
                                                                    m_pageId, m_settings);
    QObject::connect(pictureZoneEditor.get(), SIGNAL(invalidateThumbnail(const PageId&)), optWidget,
                     SIGNAL(invalidateThumbnail(const PageId&)));
    rects.insert(std::pair<ImageViewTab, QRectF>(TAB_PICTURE_ZONES, m_xform.resultingPreCropArea().boundingRect()));
  }
  return pictureZoneEditor;
}

Task::UiUpdater::PointMappers Task::UiUpdater::pointMappers() const {
  // We make sure we never need to update the original <-> output
  // mapping at run time, that is without reloading.
  // In OptionsWidget::dewarpingChanged() we make sure to reload
  // if we are on the "Fill zones" tab, and if not, it will be reloaded
  // anyway when another tab is selected.
  PointMappers mappers;
  if ((m_params.dewarpingOptions().dewarpingMode() != OFF) && m_params.distortionModel().isValid()) {
    const QTransform rotateXform
        = Utils::rotate(m_params.dewarpingOptions().getPostDeskewAngle(), m_xform.resultingRect().toRect());
    auto mapper = std::make_shared<DewarpingPointMapper>(m_params.distortionModel(), m_params.depthPerception().value(),
                                                         m_xform.transform(), m_virtContentRect, rotateXform);
    mappers.origToOutput = boost::bind(&DewarpingPointMapper::mapToDewarpedSpace, mapper, boost::placeholders::_1);
    mappers.outputToOrig = boost::bind(&DewarpingPointMapper::mapToWarpedSpace, mapper, boost::placeholders::_1);
  } else {
    using MapPointFunc = QPointF (QTransform::*)(const QPointF&) const;
    mappers.origToOutput = boost::bind((MapPointFunc) &QTransform::map, m_xform.transform(), boost::placeholders::_1);
    mappers.outputToOrig
        = boost::bind((MapPointFunc) &QTransform::map, m_xform.transformBack(), boost::placeholders::_1);
  }
  return mappers;
}

std::unique_ptr<QWidget> Task::UiUpdater::buildFillZonesTab(OptionsWidget* optWidget,
                                                            const PointMappers& mappers,
                                                            TabRects& rects,
                                                            FillZoneEditor** fillEditor) {
  std::unique_ptr<QWidget> fillZoneEditor = std::make_unique<QWidget>();
  *fillEditor = nullptr;
  if (m_activeTab != TAB_FILL_ZONES) {
    return fillZoneEditor;
  }
  auto editor
      = std::make_unique<FillZoneEditor>(m_fillZoneBaseImage, m_downscaledFillZoneBaseImage, mappers.origToOutput,
                                         mappers.outputToOrig, m_pageId, m_settings, m_outputImage);
  editor->setPageSelectionAccessor(m_filter->pageSelectionAccessor());
  editor->setOriginalDpm(m_origImage.dotsPerMeterX(), m_origImage.dotsPerMeterY());
  if (m_params.colorParams().colorMode() == COLOR_GRAYSCALE
      && m_params.colorParams().colorCommonOptions().fillOffcutFromPaper()
      && m_params.dewarpingOptions().dewarpingMode() == OFF)
    editor->setTextureEvidence(m_origImage, m_xform.resultingPreCropArea());
  if (m_params.dewarpingOptions().dewarpingMode() == OFF)
    editor->setOffcutArea(m_xform.resultingPreCropArea());
  if (!m_fillBackground.isNull())
    editor->setPaperBackground(m_fillBackground, m_fillBackgroundOpacity);
  QObject::connect(editor.get(), &FillZoneEditor::solidThumbnailPreview, optWidget,
                   [cache = m_sourceThumbnailCache, settings = m_settings, page = m_pageId,
                    path = m_outputFilePath](const QImage& image) {
                     if (path.isEmpty())
                       return;
                     cache->publishEditingThumbnail(ImageId(path), image);
                     settings->markFillThumbnailPreview(page);
                   });
  QObject::connect(editor.get(), SIGNAL(invalidateThumbnail(const PageId&)), optWidget,
                   SIGNAL(invalidateThumbnail(const PageId&)));
  rects.insert(std::pair<ImageViewTab, QRectF>(TAB_FILL_ZONES, m_xform.resultingRect()));

  *fillEditor = editor.get();
  QObject::connect(editor.get(), &FillZoneEditor::reloadRequested, optWidget, &OptionsWidget::reloadRequested);
  QObject::connect(editor.get(), &FillZoneEditor::projectSaveRequested, optWidget,
                   &OptionsWidget::projectSaveRequested);
  QObject::connect(editor.get(), &FillZoneEditor::zonesSaved, optWidget, &OptionsWidget::fillZonesEdited);
  QObject::connect(editor.get(), &FillZoneEditor::sourceMerged, optWidget,
                   [cache = m_sourceThumbnailCache, optWidget](const ImageId& id, const QImage& image) {
                     cache->recreateThumbnail(id, image);
                     emit optWidget->invalidateAllThumbnails();
                   });
  auto* fillLayout = new QVBoxLayout(fillZoneEditor.get());
  fillLayout->setContentsMargins(0, 0, 0, 0);
  fillLayout->setSpacing(0);
  fillLayout->addWidget(editor->createNamedFillBar(fillZoneEditor.get()));
  fillLayout->addWidget(editor.release(), 1);
  return fillZoneEditor;
}

std::unique_ptr<QWidget> Task::UiUpdater::buildDespeckleTab(OptionsWidget* optWidget, TabRects& rects) {
  std::unique_ptr<QWidget> despeckleView;
  if (m_activeTab != TAB_DESPECKLING)
    despeckleView = std::make_unique<QWidget>();
  else if ((m_params.colorParams().colorMode() == COLOR_GRAYSCALE
            || m_params.colorParams().colorMode() == PAPER_GRAYSCALE)) {
    despeckleView = std::make_unique<ErrorWidget>(tr("Despeckling is available in black and white or mixed mode."));
  } else {
    despeckleView = std::make_unique<output::DespeckleView>(m_despeckleState, m_despeckleVisualization, m_debug);
    QObject::connect(optWidget, SIGNAL(despeckleLevelChanged(double, bool*)), despeckleView.get(),
                     SLOT(despeckleLevelChanged(double, bool*)));
    rects.insert(std::pair<ImageViewTab, QRectF>(TAB_DESPECKLING, m_xform.resultingRect()));
  }
  return despeckleView;
}

// Ctrl+M merges the fill zone changes into the source file. Without a Fill Zones editor on screen, a temporary
// editor over the output image does the merge.
void Task::UiUpdater::mergeFillZonesToSource(FillZoneEditor* fillEditor,
                                             const QImage& base,
                                             const PointMappers& mappers,
                                             const PageId& page,
                                             const std::shared_ptr<Settings>& settings,
                                             const std::shared_ptr<ThumbnailPixmapCache>& cache,
                                             OptionsWidget* optWidget,
                                             QWidget* parent,
                                             int dpmX,
                                             int dpmY) {
  if (fillEditor) {
    fillEditor->mergeChangesToSource();
    return;
  }
  FillZoneEditor editor(base, ImageViewBase::createDownscaledImage(base), mappers.origToOutput, mappers.outputToOrig,
                        page, settings);
  editor.setParent(parent);
  editor.setOriginalDpm(dpmX, dpmY);
  QObject::connect(&editor, &FillZoneEditor::reloadRequested, optWidget, &OptionsWidget::reloadRequested);
  QObject::connect(&editor, &FillZoneEditor::projectSaveRequested, optWidget, &OptionsWidget::projectSaveRequested);
  QObject::connect(&editor, &FillZoneEditor::sourceMerged, optWidget,
                   [cache, optWidget](const ImageId& id, const QImage& image) {
                     cache->recreateThumbnail(id, image);
                     emit optWidget->invalidateAllThumbnails();
                   });
  editor.mergeChangesToSource();
}

void Task::UiUpdater::installMergeShortcut(TabbedImageView* tabWidget,
                                           FillZoneEditor* fillEditor,
                                           const PointMappers& mappers,
                                           OptionsWidget* optWidget) {
  auto* mergeShortcut = new QShortcut(QKeySequence("Ctrl+M"), tabWidget);
  mergeShortcut->setAutoRepeat(false);
  mergeShortcut->setEnabled(QFileInfo(m_pageId.imageId().filePath()).suffix().compare("psd", Qt::CaseInsensitive) != 0);
  QObject::connect(mergeShortcut, &QShortcut::activated, tabWidget,
                   [fillEditor, base = m_outputImage, mappers, page = m_pageId, settings = m_settings,
                    cache = m_sourceThumbnailCache, optWidget, parent = tabWidget, dpmX = m_origImage.dotsPerMeterX(),
                    dpmY = m_origImage.dotsPerMeterY()] {
                     mergeFillZonesToSource(fillEditor, base, mappers, page, settings, cache, optWidget, parent, dpmX,
                                            dpmY);
                   });
}

void Task::UiUpdater::applyFillPresetKey(int slot,
                                         const std::shared_ptr<Settings>& settings,
                                         const PageId& page,
                                         OptionsWidget* optWidget,
                                         QWidget* outputView) {
  const auto preset = settings->namedFill(slot);
  if (preset.zones.empty()) {
    showOutputStatus(outputView, tr("Fill preset key %1 is empty.").arg(slot + 1));
    return;
  }
  const auto result = settings->changeNamedFillForPage(page, preset, false);
  auto& undo = outputPresetUndo();
  if (result.skipped) {
    showOutputStatus(outputView, tr("%1 is a texture preset and needs Color mode.").arg(preset.name));
    return;
  }
  if (!result.changed) {
    showOutputStatus(outputView, tr("%1 is already applied.").arg(preset.name));
    return;
  }
  undo.page = page;
  undo.preset = preset;
  undo.armed = true;
  emit optWidget->invalidateThumbnail(page);
  showOutputStatus(outputView, tr("%1 applied. Esc, Del or Backspace removes it.").arg(preset.name));
  emit optWidget->reloadRequested();
}

void Task::UiUpdater::undoFillPresetKey(const std::shared_ptr<Settings>& settings,
                                        const PageId& page,
                                        OptionsWidget* optWidget,
                                        QWidget* outputView) {
  auto& undo = outputPresetUndo();
  if (!undo.armed || undo.page != page)
    return;
  undo.armed = false;
  settings->changeNamedFillForPage(page, undo.preset, true);
  emit optWidget->invalidateThumbnail(page);
  showOutputStatus(outputView, tr("%1 was removed.").arg(undo.preset.name));
  emit optWidget->reloadRequested();
}

void Task::UiUpdater::installFillPresetKeys(QWidget* outputView, OptionsWidget* optWidget) {
  // Fill preset keys in the Output tab: 1-5 apply that preset to this page, as Apply To
  // does (texture samples are found on this page when it is rendered). Esc, Del or
  // Backspace right after removes it again. The shortcuts belong to the Output view, so
  // they are live only while it is shown and never clash with the Fill Zones editor's.
  for (int slot = 0; slot < 5; ++slot) {
    auto* key = new QShortcut(QKeySequence(QString::number(slot + 1)), outputView);
    key->setContext(Qt::WindowShortcut);
    key->setAutoRepeat(false);
    QObject::connect(key, &QShortcut::activated, outputView,
                     [slot, settings = m_settings, page = m_pageId, optWidget, outputView] {
                       applyFillPresetKey(slot, settings, page, optWidget, outputView);
                     });
  }
  const bool canUndo = outputPresetUndo().armed && outputPresetUndo().page == m_pageId;
  for (const auto& sequence :
       {QKeySequence(Qt::Key_Escape), QKeySequence(Qt::Key_Delete), QKeySequence(Qt::Key_Backspace)}) {
    auto* key = new QShortcut(sequence, outputView);
    key->setContext(Qt::WindowShortcut);
    key->setAutoRepeat(false);
    key->setEnabled(canUndo);
    QObject::connect(key, &QShortcut::activated, outputView,
                     [settings = m_settings, page = m_pageId, optWidget, outputView] {
                       undoFillPresetKey(settings, page, optWidget, outputView);
                     });
  }
}

void Task::UiUpdater::addTabs(TabbedImageView* tabWidget,
                              OptionsWidget* optWidget,
                              std::unique_ptr<QWidget> outputView,
                              std::unique_ptr<QWidget> pictureZoneEditor,
                              std::unique_ptr<QWidget> fillZoneEditor,
                              std::unique_ptr<QWidget> dewarpingView,
                              std::unique_ptr<QWidget> despeckleView) {
  tabWidget->addTab(outputView.release(), tr("Output"), TAB_OUTPUT);
  tabWidget->addTab(pictureZoneEditor.release(), tr("Picture zones"), TAB_PICTURE_ZONES);
  tabWidget->addTab(fillZoneEditor.release(), tr("Fill zones"), TAB_FILL_ZONES);
  tabWidget->addTab(dewarpingView.release(), tr("Dewarping"), TAB_DEWARPING);
  tabWidget->addTab(despeckleView.release(), tr("Despeckling"), TAB_DESPECKLING);
  // Tabs the current mode can't use are greyed out, with the reason as their tooltip.
  const ColorMode mode = m_params.colorParams().colorMode();
  tabWidget->setTabAvailable(TAB_PICTURE_ZONES, mode == MIXED, tr("Picture zones are only available in Mixed mode."));
  tabWidget->setTabAvailable(TAB_DESPECKLING, (mode == BLACK_AND_WHITE) || (mode == MIXED),
                             tr("Despeckling is available in black and white or mixed mode."));
  tabWidget->setCurrentTab(optWidget->lastTab());
}

void Task::UiUpdater::updateUI(FilterUiInterface* ui) {
  QElapsedTimer uiTimer;
  uiTimer.start();
  // This function is executed from the GUI thread.
  ui->invalidateThumbnail(m_pageId);

  if (m_batchProcessing) {
    return;
  }

  OptionsWidget* const optWidget = m_filter->optionsWidget();
  optWidget->postUpdateUI();
  ui->setOptionsWidget(optWidget, ui->KEEP_OWNERSHIP);

  auto tabImageRectMap = std::make_unique<TabRects>();

  auto imageView = std::make_unique<ImageView>(m_outputImage, m_downscaledOutputImage);
  attachTonePreview(imageView.get(), optWidget);
  tabImageRectMap->insert(std::pair<ImageViewTab, QRectF>(TAB_OUTPUT, m_xform.resultingRect()));
  std::unique_ptr<QWidget> dewarpingView = buildDewarpingTab(optWidget, *tabImageRectMap);
  std::unique_ptr<QWidget> pictureZoneEditor = buildPictureZonesTab(optWidget, *tabImageRectMap);
  const PointMappers mappers = pointMappers();
  FillZoneEditor* fillEditor = nullptr;
  std::unique_ptr<QWidget> fillZoneEditor = buildFillZonesTab(optWidget, mappers, *tabImageRectMap, &fillEditor);
  std::unique_ptr<QWidget> despeckleView = buildDespeckleTab(optWidget, *tabImageRectMap);

  auto tabWidget = std::make_unique<TabbedImageView>();
  installMergeShortcut(tabWidget.get(), fillEditor, mappers, optWidget);
  tabWidget->setDocumentMode(true);
  // On the right edge, out of the way: the tabs other than Output are rarely used (the user
  // chose this over a tab bar above the image, 1.0.68).
  tabWidget->setTabPosition(QTabWidget::East);
  installFillPresetKeys(imageView.get(), optWidget);
  addTabs(tabWidget.get(), optWidget, std::move(imageView), std::move(pictureZoneEditor), std::move(fillZoneEditor),
          std::move(dewarpingView), std::move(despeckleView));
  tabWidget->setImageRectMap(std::move(tabImageRectMap));

  QObject::connect(tabWidget.get(), &TabbedImageView::tabChanged, optWidget,
                   [optWidget, prepared = m_activeTab](ImageViewTab tab) {
                     outputPresetUndo().armed = false;
                     optWidget->tabChanged(tab);
                     if (tab != TAB_OUTPUT && tab != prepared)
                       emit optWidget->reloadRequested();
                   });

  ui->setImageWidget(tabWidget.release(), ui->TRANSFER_OWNERSHIP, m_dbg.get());
  PerformanceDiagnostics::event("ui.present", uiTimer.nsecsElapsed() / 1e6, "measured",
                                QString("output UI tab=%1").arg(int(m_activeTab)));
}  // Task::UiUpdater::updateUI
}  // namespace output
