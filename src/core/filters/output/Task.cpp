#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QPair>
#include <QThread>
#include <QWaitCondition>
#include <QVBoxLayout>
#include "FillEditingCache.h"
#include "PerformanceDiagnostics.h"
#include <QCryptographicHash>
#include <QDataStream>
#include <QSaveFile>
#include <QDateTime>
// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "Task.h"
#include "OutputTabBar.h"
#include <QLocale>
#include <QSlider>
#include <QStackedWidget>
#include <QToolButton>
#include "GrayscaleTonePreview.h"
#include <QDomDocument>
#include "TextureFill.h"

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

#include "DebugImagesImpl.h"
#include "DespeckleState.h"
#include "DespeckleView.h"
#include "DespeckleVisualization.h"
#include "DewarpingView.h"
#include "Dpm.h"
#include "ErrorWidget.h"
#include "FillZoneComparator.h"
#include "FillZoneEditor.h"
#include <QShortcut>
#include <QApplication>
#include <QStatusTipEvent>
#include <QElapsedTimer>
#include <QMessageBox>
#include "Filter.h"
#include "FilterData.h"
#include "FilterUiInterface.h"
#include "ImageLoader.h"
#include "ImageView.h"
#include "OptionsWidget.h"
#include "OutputGenerator.h"
#include "OutputImageBuilder.h"
#include "OutputImageWithForeground.h"
#include "OutputImageWithOriginalBackground.h"
#include "PictureZoneComparator.h"
#include "PictureZoneEditor.h"
#include "RenderParams.h"
#include "Settings.h"
#include "DisabledReason.h"
#include "PaperTexture.h"
#include "TabbedImageView.h"
#include "TaskStatus.h"
#include "ThumbnailPixmapCache.h"
#include "Utils.h"

using namespace imageproc;
using namespace dewarping;

namespace output {
namespace {
// TIFFClose closes its supplied QIODevice. Delay that close until QSaveFile's
// explicit commit, which must retain ownership of the open temporary file.
class TiffCacheSaveFile final : public QSaveFile {
 public:
  explicit TiffCacheSaveFile(const QString& path):QSaveFile(path){}
  void close() override {}
};
QImage timedPreview(const QImage& image,const QString& label){QElapsedTimer timer;timer.start();auto result=ImageView::createDownscaledImage(image);PerformanceDiagnostics::event("preview.downscale",timer.nsecsElapsed()/1e6,"complete",label);ImageLoader::traceTiming(label,timer.nsecsElapsed()/1e6);return result;}
}
class TextureErrorResult : public FilterResult {
 public:
  TextureErrorResult(std::shared_ptr<Filter> filter,QString message,std::function<void()> recover={},std::function<void()> repair={},std::function<void()> edit={}):m_filter(std::move(filter)),m_message(std::move(message)),m_recover(std::move(recover)),m_repair(std::move(repair)),m_edit(std::move(edit)){}
  std::shared_ptr<AbstractFilter> filter() override{return m_filter;}
  void updateUI(FilterUiInterface* ui) override {
    m_filter->optionsWidget()->postUpdateUI();
    ui->setOptionsWidget(m_filter->optionsWidget(),FilterUiInterface::KEEP_OWNERSHIP);
    if(!m_recover){ui->setImageWidget(new ErrorWidget(m_message.toHtmlEscaped()),FilterUiInterface::TRANSFER_OWNERSHIP);return;}
    auto* panel=new QWidget;auto* layout=new QVBoxLayout(panel);layout->addWidget(new ErrorWidget(m_message.toHtmlEscaped()));
    if(m_edit){auto* edit=new QPushButton(QObject::tr("Open Fill Zones to fix sources manually"),panel);layout->addWidget(edit);QObject::connect(edit,&QPushButton::clicked,panel,[callback=m_edit]{callback();});}
    if(m_repair){auto* repair=new QPushButton(QObject::tr("Find replacement sources and keep texture fills"),panel);layout->addWidget(repair);QObject::connect(repair,&QPushButton::clicked,panel,[callback=m_repair]{callback();});}
    auto* recover=new QPushButton(QObject::tr("Switch texture zones on this page back to solid fill"),panel);layout->addWidget(recover);layout->addStretch();
    QObject::connect(recover,&QPushButton::clicked,panel,[callback=m_recover]{callback();});
    ui->setImageWidget(panel,FilterUiInterface::TRANSFER_OWNERSHIP);
  }
 private:
  std::shared_ptr<Filter> m_filter;QString m_message;std::function<void()> m_recover,m_repair,m_edit;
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
            bool debug,std::shared_ptr<ThumbnailPixmapCache> sourceThumbnailCache,ImageViewTab activeTab,QString outputFilePath=QString(),QImage toneBase=QImage(),QImage toneBackground=QImage(),QImage fillBackground=QImage(),int fillBackgroundOpacity=100);

  void updateUI(FilterUiInterface* ui) override;

  std::shared_ptr<AbstractFilter> filter() override { return m_filter; }

 private:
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
  QImage m_toneBase,m_toneBackground,m_fillBackground;
  int m_fillBackgroundOpacity=100;
  QImage m_fillZoneBaseImage,m_downscaledFillZoneBaseImage;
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
  if (!view || !view->window()) return;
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
      if (it == owners.end()) { owners.insert(m_key, {QThread::currentThread(), 1}); return; }
      if (it->first == QThread::currentThread()) { ++it->second; return; }
      released().wait(&mutex(), 50);
      status.throwIfCancelled();
    }
  }
  ~PageWorkLock() {
    QMutexLocker locker(&mutex());
    auto it = table().find(m_key);
    if (it != table().end() && --it->second == 0) { table().erase(it); released().wakeAll(); }
  }
  PageWorkLock(const PageWorkLock&) = delete;
  PageWorkLock& operator=(const PageWorkLock&) = delete;
 private:
  static QMutex& mutex() { static QMutex m; return m; }
  static QWaitCondition& released() { static QWaitCondition c; return c; }
  static QHash<QString, QPair<QThread*, int>>& table() { static QHash<QString, QPair<QThread*, int>> t; return t; }
  QString m_key;
};
}  // namespace

FilterResultPtr Task::process(const TaskStatus& status, const FilterData& data, const QPolygonF& contentRectPhys) {
  const PageWorkLock pageLock(m_outFileNameGen.filePathFor(m_pageId), status);
  QElapsedTimer pageTimer;pageTimer.start();
  status.throwIfCancelled();

  Params params = m_settings->getParams(m_pageId);
  const auto& texture=params.colorParams().colorCommonOptions().paperTexture();
  if(params.colorParams().colorMode()==PAPER_GRAYSCALE&&params.colorParams().colorCommonOptions().paperRestoration().enabled&&texture.enabled&&!texture.skip) {
    try {
      QString path=m_settings->texturePath(m_pageId);
      if(path.isEmpty())throw std::runtime_error("Choose the required paper background in Color to grayscale.");
      loadPaperTexture(path);
    } catch(const std::runtime_error& e) {
      return std::make_shared<TextureErrorResult>(m_filter,QString::fromUtf8(e.what())+"\n"+m_settings->texturePath(m_pageId));
    }
  }

  RenderParams renderParams(params.colorParams(), params.splittingOptions());

  ImageTransformation newXform(data.xform());
  newXform.postScaleToDpi(params.outputDpi());

  const QFileInfo sourceFileInfo(m_pageId.imageId().filePath());

  const QString outFilePath(m_outFileNameGen.filePathFor(m_pageId));
  const QFileInfo outFileInfo(outFilePath);
  const QString foregroundDir(Utils::foregroundDir(m_outFileNameGen.outDir()));
  const QString backgroundDir(Utils::backgroundDir(m_outFileNameGen.outDir()));
  const QString originalBackgroundDir(Utils::originalBackgroundDir(m_outFileNameGen.outDir()));
  const QString foregroundFilePath(QDir(foregroundDir).absoluteFilePath(outFileInfo.fileName()));
  const QFileInfo foregroundFileInfo(foregroundFilePath);
  const QString backgroundFilePath(QDir(backgroundDir).absoluteFilePath(outFileInfo.fileName()));
  const QFileInfo backgroundFileInfo(backgroundFilePath);
  const QString originalBackgroundFilePath(QDir(originalBackgroundDir).absoluteFilePath(outFileInfo.fileName()));
  const QFileInfo originalBackgroundFileInfo(originalBackgroundFilePath);

  const QString automaskDir(Utils::automaskDir(m_outFileNameGen.outDir()));
  const QString automaskFilePath(QDir(automaskDir).absoluteFilePath(outFileInfo.fileName()));
  QFileInfo automaskFileInfo(automaskFilePath);

  const QString specklesDir(Utils::specklesDir(m_outFileNameGen.outDir()));
  const QString specklesFilePath(QDir(specklesDir).absoluteFilePath(outFileInfo.fileName()));
  QFileInfo specklesFileInfo(specklesFilePath);

  const bool needPictureEditor = renderParams.mixedOutput() && !m_batchProcessing && m_lastTab==TAB_PICTURE_ZONES;
  const bool needSpecklesImage
      = ((params.despeckleLevel() != .0) && renderParams.needBinarization() && !m_batchProcessing && m_lastTab==TAB_DESPECKLING);

  {
    std::unique_ptr<OutputParams> storedOutputParams(m_settings->getOutputParams(m_pageId));
    if (storedOutputParams != nullptr) {
      if (storedOutputParams->outputImageParams().getPictureShapeOptions() != params.pictureShapeOptions()) {
        // if picture shape options changed, reset auto picture zones
        OutputProcessingParams outputProcessingParams = m_settings->getOutputProcessingParams(m_pageId);
        outputProcessingParams.setAutoZonesFound(false);
        m_settings->setOutputProcessingParams(m_pageId, outputProcessingParams);
      }
    }
  }

  const QString edgeSignature=m_settings->edgeCleanupSignature(m_pageId,params);
  const OutputGenerator generator(newXform, contentRectPhys,edgeSignature);

  OutputImageParams newOutputImageParams(generator.outputImageSize(), generator.outputContentRect(), newXform,
                                         params.outputDpi(), params.colorParams(), params.splittingOptions(),
                                         params.dewarpingOptions(), params.distortionModel(), params.depthPerception(),
                                         params.despeckleLevel(), params.pictureShapeOptions(),
                                         m_settings->getOutputProcessingParams(m_pageId), params.isBlackOnWhite());

  ZoneSet newPictureZones(m_settings->pictureZonesForPage(m_pageId));
  if(!m_settings->legacyNamedFillRemovals(m_pageId).empty()) {
    boost::function<QPointF(const QPointF&)> map;
    if(params.dewarpingOptions().dewarpingMode()!=OFF&&params.distortionModel().isValid()) {
      auto rotation=Utils::rotate(params.dewarpingOptions().getPostDeskewAngle(),newXform.resultingRect().toRect());
      auto mapper=std::make_shared<DewarpingPointMapper>(params.distortionModel(),params.depthPerception().value(),newXform.transform(),generator.outputContentRect(),rotation);
      map=boost::bind(&DewarpingPointMapper::mapToDewarpedSpace,mapper,boost::placeholders::_1);
    } else if(params.dewarpingOptions().dewarpingMode()==OFF) {
      map=[transform=newXform.transform()](const QPointF& point){return transform.map(point);};
    }
    if(map)m_settings->resolveLegacyNamedFillRemovals(m_pageId,map,generator.outputImageSize());
  }
  const ZoneSet newFillZones(m_settings->fillZonesForPage(m_pageId));
  newOutputImageParams.setTextureSignature(paperTextureSignature(m_settings->texturePath(m_pageId))+textureFillCacheSignature(newFillZones)+edgeSignature);

  const auto common=params.colorParams().colorCommonOptions();
  const bool reusableSolidBase=!m_debug&&reusableSolidFillBase(params,newFillZones,generator.outputContentRect().size());
  const bool reusablePaperBase=!m_debug&&reusableSolidFillBase(params,newFillZones,generator.outputContentRect().size(),true);
  const QString fillCachePrefix=QString::fromLatin1(QCryptographicHash::hash(outFilePath.toUtf8(),QCryptographicHash::Sha256).toHex());
  const QDir fillCacheDir(QDir(m_outFileNameGen.outDir()).filePath("cache/fill-edit"));
  auto editingCachePath=[&]{return fillEditingCachePath(outFilePath,newOutputImageParams,newPictureZones,newFillZones,m_settings->getParams(m_pageId),sourceFileInfo,m_pageId,newXform,contentRectPhys,data.origImage().dotsPerMeterX(),data.origImage().dotsPerMeterY(),reusableSolidBase,edgeSignature);};
  auto paperBasePath=[&]{return fillEditingCachePath(outFilePath,newOutputImageParams,newPictureZones,newFillZones,m_settings->getParams(m_pageId),sourceFileInfo,m_pageId,newXform,contentRectPhys,data.origImage().dotsPerMeterX(),data.origImage().dotsPerMeterY(),true,edgeSignature);};
  const bool toneEligible=!m_debug&&grayscaleTonePreviewEligible(params,newFillZones)&&!generator.outputContentRect().isEmpty();
  auto toneCachePath=[&]{
    auto neutral=m_settings->getParams(m_pageId);auto c=neutral.colorParams();auto cc=c.colorCommonOptions();auto p=cc.paperRestoration();p.tone=0;p.whitePoint=255;cc.setPaperRestoration(p);cc.setPaperTexture({});c.setColorCommonOptions(cc);neutral.setColorParams(c);
    QDomDocument doc;auto xml=newOutputImageParams.toXml(doc,"output");xml.removeAttribute("grayscaleToneRevision");xml.setAttribute("textureSignature",edgeSignature);auto textures=xml.elementsByTagName("paper-texture");while(!textures.isEmpty()){auto node=textures.at(0);node.parentNode().removeChild(node);}auto nodes=xml.elementsByTagName("paper-restoration");for(int i=0;i<nodes.size();++i){auto node=nodes.at(i).toElement();node.setAttribute("tone",0);node.removeAttribute("whitePoint");}
    ZoneSet noFills;auto path=fillEditingCachePath(outFilePath,OutputImageParams(xml),newPictureZones,noFills,neutral,sourceFileInfo,m_pageId,newXform,contentRectPhys,data.origImage().dotsPerMeterX(),data.origImage().dotsPerMeterY(),false,edgeSignature);
    return path.replace("/cache/fill-edit/","/cache/tone-base-v2/");
  };
  QImage neutralToneBase;
  QImage capturedBase;
  QImage reusableBase;
  bool needReprocess = false;
  do {  // Just to be able to break from it.
    std::unique_ptr<OutputParams> storedOutputParams(m_settings->getOutputParams(m_pageId));

    if (!storedOutputParams) {
      needReprocess = true;
      break;
    }

    if (!storedOutputParams->outputImageParams().matches(newOutputImageParams)) {
      needReprocess = true;
      break;
    }

    if (!PictureZoneComparator::equal(storedOutputParams->pictureZones(), newPictureZones)) {
      needReprocess = true;
      break;
    }

    if (!FillZoneComparator::equal(storedOutputParams->fillZones(), newFillZones)) {
      needReprocess = true;
      break;
    }

    if (!storedOutputParams->sourceFileParams().matches(OutputFileParams(sourceFileInfo))) {
      needReprocess = true;
      break;
    }
    if (!renderParams.splitOutput()) {
      if (!outFileInfo.exists()) {
        needReprocess = true;
        break;
      }
      if (!storedOutputParams->outputFileParams().matches(OutputFileParams(outFileInfo))) {
        needReprocess = true;
        break;
      }
    } else {
      if (!foregroundFileInfo.exists() || !backgroundFileInfo.exists()) {
        needReprocess = true;
        break;
      }
      if (!(storedOutputParams->foregroundFileParams().matches(OutputFileParams(foregroundFileInfo)))
          || !(storedOutputParams->backgroundFileParams().matches(OutputFileParams(backgroundFileInfo)))) {
        needReprocess = true;
        break;
      }
      if (renderParams.originalBackground()) {
        if (!originalBackgroundFileInfo.exists()) {
          needReprocess = true;
          break;
        }
        if (!(storedOutputParams->originalBackgroundFileParams().matches(
                OutputFileParams(originalBackgroundFileInfo)))) {
          needReprocess = true;
          break;
        }
      }
    }

    if (needPictureEditor) {
      if (!automaskFileInfo.exists()) {
        needReprocess = true;
        break;
      }

      if (!storedOutputParams->automaskFileParams().matches(OutputFileParams(automaskFileInfo))) {
        needReprocess = true;
        break;
      }
    }

    if (needSpecklesImage) {
      if (!specklesFileInfo.exists()) {
        needReprocess = true;
        break;
      }
      if (!storedOutputParams->specklesFileParams().matches(OutputFileParams(specklesFileInfo))) {
        needReprocess = true;
        break;
      }
    }
  } while (false);

  QImage outImg;
  BinaryImage automaskImg;
  BinaryImage specklesImg;

  if(m_batchProcessing&&!needReprocess){
    // A caller may bypass the batch preflight. Current exports still require
    // no TIFF decoding, editing-cache preparation or thumbnail recreation.
    class UnchangedOutput final : public FilterResult {
     public:
      explicit UnchangedOutput(std::shared_ptr<AbstractFilter> filter):m_filter(std::move(filter)){}
      void updateUI(FilterUiInterface*) override {}
      std::shared_ptr<AbstractFilter> filter() override{return m_filter;}
     private:std::shared_ptr<AbstractFilter> m_filter;
    };
    PerformanceDiagnostics::event("output.task",pageTimer.nsecsElapsed()/1e6,"unchanged_export");
    return std::make_shared<UnchangedOutput>(m_filter);
  }
  if (!needReprocess) {
    {PerformanceDiagnostics::Scope readOutput("output.load",outFilePath);outImg=ImageLoader::load(outFilePath);readOutput.finish(outImg.isNull()?"failed":"complete");}
    if (outImg.isNull() && renderParams.splitOutput()) {
      OutputImageBuilder imageBuilder;
      QFile foregroundFile(foregroundFilePath);
      if (foregroundFile.open(QIODevice::ReadOnly)) {
        imageBuilder.setForegroundImage(ImageLoader::load(foregroundFilePath));
      }
      QFile backgroundFile(backgroundFilePath);
      if (backgroundFile.open(QIODevice::ReadOnly)) {
        imageBuilder.setBackgroundImage(ImageLoader::load(backgroundFilePath));
      }
      if (renderParams.originalBackground()) {
        QFile originalBackgroundFile(originalBackgroundFilePath);
        if (originalBackgroundFile.open(QIODevice::ReadOnly)) {
          imageBuilder.setOriginalBackgroundImage(ImageLoader::load(originalBackgroundFilePath));
        }
      }
      outImg = *imageBuilder.build();
    }
    needReprocess = outImg.isNull();

    if (needPictureEditor && !needReprocess) {
      QFile automaskFile(automaskFilePath);
      if (automaskFile.open(QIODevice::ReadOnly)) {
        automaskImg = BinaryImage(ImageLoader::load(automaskFilePath));
      }
      needReprocess = automaskImg.isNull() || automaskImg.size() != outImg.size();
    }

    if (needSpecklesImage && !needReprocess) {
      QFile specklesFile(specklesFilePath);
      if (specklesFile.open(QIODevice::ReadOnly)) {
        specklesImg = BinaryImage(ImageLoader::load(specklesFilePath));
      }
      needReprocess = specklesImg.isNull();
    }
  }

  if(toneEligible&&(needReprocess||(!m_batchProcessing&&m_lastTab==TAB_OUTPUT))){
    const auto path=toneCachePath();
    if(validateFillEditingCache(path,generator.outputImageSize())){
      try{neutralToneBase=ImageLoader::load(path);}catch(const std::bad_alloc&){throw;}catch(const std::exception&){}
      if(neutralToneBase.size()!=generator.outputImageSize()||neutralToneBase.depth()!=8||!neutralToneBase.isGrayscale())neutralToneBase=QImage();
    }
  }

  if(needReprocess&&reusablePaperBase) {
    try{reusableBase=ImageLoader::load(paperBasePath());}catch(const std::bad_alloc&){throw;}catch(const std::exception&){}
    if(reusableBase.size()!=generator.outputImageSize())reusableBase=QImage();
  }

  // A Fill Zones revisit needs a current preview, not a recompressed export.
  // Keep the exported metadata stale so Output / batch output still saves repairs.
  if(needReprocess && reusableSolidBase && !reusableBase.isNull() && !m_batchProcessing && m_lastTab==TAB_FILL_ZONES) {
    const auto stored=m_settings->getOutputParams(m_pageId);
    if(stored && stored->outputImageParams().matches(newOutputImageParams)
       && PictureZoneComparator::equal(stored->pictureZones(),newPictureZones)
       && stored->sourceFileParams().matches(OutputFileParams(sourceFileInfo))
       && outFileInfo.exists() && stored->outputFileParams().matches(OutputFileParams(outFileInfo))) {
      outImg=OutputGenerator::applySolidFillZones(reusableBase,newFillZones,newXform.transform(),status);
      needReprocess=false;
      m_thumbnailCache->recreateThumbnail(ImageId(outFilePath),outImg);
      m_settings->markFillThumbnailPreview(m_pageId);
      ImageLoader::traceTiming("solid fill preview reused; export deferred",0);
    }
  }

  if (needReprocess) {
    // Even in batch processing mode we should still write automask, because it
    // will be needed when we view the results back in interactive mode.
    // The same applies even more to speckles file, as we need it not only
    // for visualization purposes, but also for re-doing despeckling at
    // different levels without going through the whole output generation process.
    const bool writeAutomask = renderParams.mixedOutput();
    const bool writeSpecklesFile = ((params.despeckleLevel() != .0) && renderParams.needBinarization());

    automaskImg = BinaryImage();
    specklesImg = BinaryImage();

    // OutputGenerator will write a new distortion model
    // there, if dewarping mode is AUTO.
    DistortionModel distortionModel;
    if (params.dewarpingOptions().dewarpingMode() == MANUAL) {
      distortionModel = params.distortionModel();
    }

    bool invalidateParams = false;
    {
      std::unique_ptr<OutputImage> outputImage;
      try {
        if(toneEligible&&!neutralToneBase.isNull()){
          const auto paper=common.paperRestoration();const auto texture=common.paperTexture();QImage background;
          if(texture.enabled&&!texture.skip)background=loadPaperTexture(m_settings->texturePath(m_pageId));
          auto composed=composeGrayscaleTone(neutralToneBase,paper.tone,paper.whitePoint,!params.isBlackOnWhite(),newFillZones,newXform.transform(),background,texture.opacity,status);
          outputImage=OutputImageBuilder().setImage(composed).build();PerformanceDiagnostics::event("tone.base",0,"reused");
        }else if(reusablePaperBase) {
          if(reusableBase.isNull()||(toneEligible&&neutralToneBase.isNull())) {
            ZoneSet emptyFills;
            reusableBase=generator.process(status,data,newPictureZones,emptyFills,distortionModel,params.depthPerception(),nullptr,nullptr,nullptr,m_pageId,m_settings,nullptr,true,toneEligible?&neutralToneBase:nullptr)->toImage();
            if(!reusableSolidBase&&!validateFillEditingCache(paperBasePath(),generator.outputImageSize())){
              PerformanceDiagnostics::Scope cacheTiming("paper_base.write");const auto cachePath=paperBasePath();QDir().mkpath(QFileInfo(cachePath).absolutePath());TiffCacheSaveFile cacheFile(cachePath);
              if(cacheFile.open(QIODevice::WriteOnly)&&TiffWriter::writeImage(cacheFile,reusableBase,true)&&cacheFile.commit()){stampFillEditingCache(cachePath,reusableBase.size());ImageLoader::invalidate(cachePath);ImageLoader::cacheWrittenImage(cachePath,reusableBase);}
              cacheTiming.finish("complete");
            }
            PerformanceDiagnostics::event("paper_base",0,"rendered");
          } else {ImageLoader::traceTiming("solid grayscale base reused; conversion skipped",0);PerformanceDiagnostics::event("paper_base",0,"reused");}
          auto composed=OutputGenerator::applySolidFillZones(reusableBase,newFillZones,newXform.transform(),status);
          const auto texture=common.paperTexture();if(texture.enabled&&!texture.skip){QImage background;{PerformanceDiagnostics::Scope load("paper_background.load");background=loadPaperTexture(m_settings->texturePath(m_pageId));load.finish("complete");}PerformanceDiagnostics::Scope blend("paper_background.blend");composed=blendPaperTexture(composed,background,texture.opacity);blend.finish("complete");}
          outputImage=OutputImageBuilder().setImage(composed).build();
        } else {
        outputImage=generator.process(status,data,newPictureZones,newFillZones,distortionModel,params.depthPerception(),
                                      writeAutomask?&automaskImg:nullptr,writeSpecklesFile?&specklesImg:nullptr,
                                      m_dbg.get(),m_pageId,m_settings,(!m_debug&&!newFillZones.empty())?&capturedBase:nullptr,false,toneEligible?&neutralToneBase:nullptr);
        }
      } catch(const std::runtime_error& e) {
        const QString message=QString::fromUtf8(e.what());
        if(message.startsWith("Texture fill",Qt::CaseInsensitive)) {
          // Do not overwrite output with a silent fallback. Offer a recovery
          // that leaves zone shapes editable if crop/DPI changes invalidate a sample.
          auto settings=m_settings;auto page=m_pageId;auto filter=m_filter;
          const auto common=params.colorParams().colorCommonOptions();
          const bool canEdit=params.colorParams().colorMode()==COLOR_GRAYSCALE;
          if(!m_batchProcessing && m_lastTab==TAB_FILL_ZONES && canEdit){
            ZoneSet empty,pictures=newPictureZones;auto model=distortionModel;
            auto clean=generator.process(status,data,pictures,empty,model,params.depthPerception(),nullptr,nullptr,nullptr,m_pageId,m_settings)->toImage();
            auto recoveryParams=m_settings->getParams(m_pageId);recoveryParams.setDistortionModel(model);
            return std::make_shared<UiUpdater>(m_filter,m_settings,std::move(m_dbg),recoveryParams,newXform,generator.outputContentRect(),m_pageId,data.origImage(),clean,clean,BinaryImage(),DespeckleState(clean,BinaryImage(),0,params.outputDpi()),DespeckleVisualization(),false,m_debug,m_thumbnailCache,TAB_FILL_ZONES);
          }
          std::function<void()> edit;if(!m_batchProcessing && canEdit)edit=[filter]{filter->optionsWidget()->tabChanged(TAB_FILL_ZONES);emit filter->optionsWidget()->reloadRequested();};
          std::function<void()> repair;
          if(message.contains("overlap",Qt::CaseInsensitive))repair=[settings,page,filter,source=data.origImage()]{
            try{auto saved=settings->fillZonesForPage(page);std::vector<QPolygonF> exclusions;for(const auto& zone:saved)exclusions.push_back(zone.spline().toPolygon());ZoneSet fixed;
              for(const auto& zone:saved){PropertySet props=zone.properties();auto prop=props.locateOrCreate<FillColorProperty>();bool invalid=false;if(prop->textureEnabled())for(const auto& target:saved){try{validateTextureSource(source.size(),target.spline().toPolygon(),prop->textureSource());}catch(const std::runtime_error&){invalid=true;}}
                if(invalid)prop->setTextureSource(findMarginTextureSource(source,zone.spline().toPolygon(),exclusions));fixed.add(Zone(zone.spline(),props));}
              settings->setFillZones(page,fixed);settings->removeOutputParams(page);emit filter->optionsWidget()->reloadRequested();
            }catch(const std::exception& error){QMessageBox::warning(filter->optionsWidget(),QObject::tr("Texture sources unchanged"),QString::fromUtf8(error.what()));}
          };
          return std::make_shared<TextureErrorResult>(filter,message,[settings,page,filter]{
            ZoneSet solid;for(const auto& zone:settings->fillZonesForPage(page)){PropertySet props=zone.properties();props.locateOrCreate<FillColorProperty>()->setTextureEnabled(false);solid.add(Zone(zone.spline(),props));}
            settings->setFillZones(page,solid);settings->removeOutputParams(page);
            emit filter->optionsWidget()->reloadRequested();
          },repair,edit);
        }
        return std::make_shared<TextureErrorResult>(m_filter,message);
      }

      params = m_settings->getParams(m_pageId);

      if (((params.dewarpingOptions().dewarpingMode() == AUTO)
           || (params.dewarpingOptions().dewarpingMode() == MARGINAL))
          && distortionModel.isValid()) {
        // A new distortion model was generated.
        // We need to save it to be able to modify it manually.
        params.setDistortionModel(distortionModel);
        m_settings->setParams(m_pageId, params);
        newOutputImageParams.setDistortionModel(distortionModel);
      }

      if(!m_settings->legacyNamedFillRemovals(m_pageId).empty()) {
        // An automatic dewarp model was not available before this pass. Use
        // the generated model on a second pass, before exporting anything.
        if(distortionModel.isValid())return process(status,data,contentRectPhys);
        m_settings->resolveLegacyNamedFillRemovals(m_pageId,[transform=newXform.transform()](const QPointF& point){return transform.map(point);},generator.outputImageSize());
        if(!FillZoneComparator::equal(newFillZones,m_settings->fillZonesForPage(m_pageId)))return process(status,data,contentRectPhys);
      }

      // Saving refreshed params and output processing params.
      newOutputImageParams.setBlackOnWhite(m_settings->getParams(m_pageId).isBlackOnWhite());
      newOutputImageParams.setOutputProcessingParams(m_settings->getOutputProcessingParams(m_pageId));

      if (renderParams.splitOutput()) {
        auto* outputImageWithForeground = dynamic_cast<OutputImageWithForeground*>(outputImage.get());

        QDir().mkdir(foregroundDir);
        QDir().mkdir(backgroundDir);
        if (!TiffWriter::writeImage(foregroundFilePath, outputImageWithForeground->getForegroundImage())
            || !TiffWriter::writeImage(backgroundFilePath, outputImageWithForeground->getBackgroundImage())) {
          invalidateParams = true;
        }

        if (renderParams.originalBackground()) {
          auto* outputImageWithOrigBg = dynamic_cast<OutputImageWithOriginalBackground*>(outputImage.get());

          QDir().mkdir(originalBackgroundDir);
          if (!TiffWriter::writeImage(originalBackgroundFilePath,
                                      outputImageWithOrigBg->getOriginalBackgroundImage())) {
            invalidateParams = true;
          }
        }
      }

      outImg = *outputImage;
    }

    if (!renderParams.originalBackground()) {
      QFile::remove(originalBackgroundFilePath);
    }
    if (!renderParams.splitOutput()) {
      QFile::remove(foregroundFilePath);
      QFile::remove(backgroundFilePath);
    }

    if (!TiffWriter::writeImage(outFilePath, outImg)) {
      invalidateParams = true;
    } else {
      deleteMutuallyExclusiveOutputFiles();
    }

    if (writeSpecklesFile && specklesImg.isNull()) {
      // Even if despeckling didn't actually take place, we still need
      // to write an empty speckles file.  Making it a special case
      // is simply not worth it.
      BinaryImage(outImg.size(), WHITE).swap(specklesImg);
    }

    if (writeAutomask) {
      // Note that QDir::mkdir() will fail if the parent directory,
      // that is $OUT/cache doesn't exist. We want that behaviour,
      // as otherwise when loading a project from a different machine,
      // a whole bunch of bogus directories would be created.
      QDir().mkdir(automaskDir);
      // Also note that QDir::mkdir() will fail if the directory already exists,
      // so we ignore its return value here.
      if (!TiffWriter::writeImage(automaskFilePath, automaskImg.toQImage())) {
        invalidateParams = true;
      }
    }
    if (writeSpecklesFile) {
      if (!QDir().mkpath(specklesDir)) {
        invalidateParams = true;
      } else if (!TiffWriter::writeImage(specklesFilePath, specklesImg.toQImage())) {
        invalidateParams = true;
      }
    }

    if (invalidateParams) {
      m_settings->removeOutputParams(m_pageId);
    } else {
      // Note that we can't reuse *_file_info objects
      // as we've just overwritten those files.
      const OutputParams outParams(
          newOutputImageParams, OutputFileParams(sourceFileInfo), OutputFileParams(QFileInfo(outFilePath)),
          renderParams.splitOutput() ? OutputFileParams(QFileInfo(foregroundFilePath)) : OutputFileParams(),
          renderParams.splitOutput() ? OutputFileParams(QFileInfo(backgroundFilePath)) : OutputFileParams(),
          renderParams.originalBackground() ? OutputFileParams(QFileInfo(originalBackgroundFilePath))
                                            : OutputFileParams(),
          writeAutomask ? OutputFileParams(QFileInfo(automaskFilePath)) : OutputFileParams(),
          writeSpecklesFile ? OutputFileParams(QFileInfo(specklesFilePath)) : OutputFileParams(), newPictureZones,
          newFillZones);

      m_settings->setOutputParams(m_pageId, outParams);
    }

    m_thumbnailCache->recreateThumbnail(ImageId(outFilePath), outImg);
  }

  const DespeckleState despeckleState(m_lastTab==TAB_DESPECKLING && (params.colorParams().colorMode()==BLACK_AND_WHITE || params.colorParams().colorMode()==MIXED)?outImg:QImage(), m_lastTab==TAB_DESPECKLING?specklesImg:BinaryImage(), params.despeckleLevel(), params.outputDpi());

  DespeckleVisualization despeckleVisualization;
  if (m_lastTab == TAB_DESPECKLING && (params.colorParams().colorMode()==BLACK_AND_WHITE || params.colorParams().colorMode()==MIXED)) {
    // Because constructing DespeckleVisualization takes a noticeable
    // amount of time, we only do it if we are sure we'll need it.
    // Otherwise it will get constructed on demand.
    despeckleVisualization = despeckleState.visualize();
  }
  QImage fillZoneBase=outImg;
  if(!capturedBase.isNull() || reusableSolidBase || (!m_batchProcessing && m_lastTab==TAB_FILL_ZONES && !newFillZones.empty())){
    // Solid grayscale repairs do not alter this base; retain it across edits.
    const QString prefix=fillCachePrefix;
    const QString cachePath=editingCachePath();const QDir cacheDir(QFileInfo(cachePath).absolutePath());
    QImage cachedBase;
    if(!needReprocess||reusableSolidBase) {
      try{cachedBase=ImageLoader::load(cachePath);}catch(const std::bad_alloc&){throw;}catch(const std::exception&){}
    }
    status.throwIfCancelled();
    if(!cachedBase.isNull()&&cachedBase.size()==generator.outputImageSize()) {
      fillZoneBase=cachedBase;stampFillEditingCache(cachePath,fillZoneBase.size());ImageLoader::traceTiming("fill editing base cache hit",0);
    } else {
      if(!capturedBase.isNull()){fillZoneBase=capturedBase;PerformanceDiagnostics::event("editing_base.capture",0,"reused");}
      else if(reusableSolidBase) {
        if(!reusableBase.isNull())fillZoneBase=reusableBase;
        else if(newFillZones.empty())fillZoneBase=outImg;
        else {ZoneSet pictures=newPictureZones,emptyFills;DistortionModel model=params.distortionModel();fillZoneBase=generator.process(status,data,pictures,emptyFills,model,params.depthPerception(),nullptr,nullptr,nullptr,m_pageId,m_settings)->toImage();}
      } else if(reusablePaperBase){
        QImage cleanGray=reusableBase;
        if(cleanGray.isNull()){try{cleanGray=ImageLoader::load(paperBasePath());}catch(const std::bad_alloc&){throw;}catch(const std::exception&){}}
        if(!cleanGray.isNull()&&cleanGray.size()==generator.outputImageSize()){
          const auto texture=common.paperTexture();fillZoneBase=texture.enabled&&!texture.skip?blendPaperTexture(cleanGray,loadPaperTexture(m_settings->texturePath(m_pageId)),texture.opacity):cleanGray;
          PerformanceDiagnostics::event("paper_base",0,"editing_reused");
        }else{ZoneSet pictures=newPictureZones,emptyFills;DistortionModel model=params.distortionModel();fillZoneBase=generator.process(status,data,pictures,emptyFills,model,params.depthPerception(),nullptr,nullptr,nullptr,m_pageId,m_settings)->toImage();}
      } else {
      ZoneSet pictures=newPictureZones,emptyFills;DistortionModel model=params.distortionModel();
      auto clean=generator.process(status,data,pictures,emptyFills,model,params.depthPerception(),nullptr,nullptr,nullptr,m_pageId,m_settings);
      fillZoneBase=clean->toImage();status.throwIfCancelled();
      }
      status.throwIfCancelled();
      if(QDir().mkpath(cacheDir.absolutePath())) {
        PerformanceDiagnostics::Scope cacheTiming("editing_base.write");
        TiffCacheSaveFile file(cachePath);
        if(file.open(QIODevice::WriteOnly)&&TiffWriter::writeImage(file,fillZoneBase,true)&&file.commit()) {
          stampFillEditingCache(cachePath,fillZoneBase.size());ImageLoader::invalidate(cachePath);ImageLoader::cacheWrittenImage(cachePath,fillZoneBase);
          // One owned cache version per output page. Never remove output or source files.
          for(const auto& old:cacheDir.entryList({prefix+"-*.tif"},QDir::Files))
            if(old!=QFileInfo(cachePath).fileName()){const auto obsolete=cacheDir.filePath(old);if(QFile::remove(obsolete))QFile::remove(obsolete+".json");}
        }
        cacheTiming.finish("complete");
      }
      ImageLoader::traceTiming("fill editing base prepared",0);
    }
  }
  if(toneEligible&&!neutralToneBase.isNull()&&OutputFileParams(sourceFileInfo).matches(OutputFileParams(QFileInfo(sourceFileInfo.absoluteFilePath())))){
    status.throwIfCancelled();const auto path=toneCachePath();
    if(!validateFillEditingCache(path,neutralToneBase.size())){
      PerformanceDiagnostics::Scope timing("tone.base.write");QDir dir(QFileInfo(path).absolutePath());
      if(QDir().mkpath(dir.absolutePath())){TiffCacheSaveFile file(path);if(file.open(QIODevice::WriteOnly)&&TiffWriter::writeImage(file,neutralToneBase,true)&&file.commit()){
        stampFillEditingCache(path,neutralToneBase.size());ImageLoader::invalidate(path);ImageLoader::cacheWrittenImage(path,neutralToneBase);
        for(const auto& old:dir.entryList({fillCachePrefix+"-*.tif"},QDir::Files))if(old!=QFileInfo(path).fileName()){const auto previous=dir.filePath(old);if(QFile::remove(previous))QFile::remove(previous+".json");}
      }}timing.finish("complete");
    }
  }
  PerformanceDiagnostics::event("output.task",pageTimer.nsecsElapsed()/1e6,needReprocess?"processed":"reused",m_pageId.imageId().filePath());
  ImageLoader::traceTiming(QString("output task tab=%1 reprocessed=%2").arg(int(m_lastTab)).arg(needReprocess),pageTimer.nsecsElapsed()/1e6);
  QImage toneBackground,fillBackground;
  if(!m_batchProcessing&&m_lastTab==TAB_OUTPUT&&!neutralToneBase.isNull()&&common.paperTexture().enabled&&!common.paperTexture().skip)toneBackground=loadPaperTexture(m_settings->texturePath(m_pageId));
  // The output blends the background over the page after solid fills are applied, so a white fill
  // shows background paper. The Fill Zones editor needs the same background to draw fills that way.
  // Same rule as the output (OutputGenerator::addPaperTexture): Color to grayscale with the paper
  // converted to grayscale.
  if(!m_batchProcessing&&m_lastTab==TAB_FILL_ZONES&&params.colorParams().colorMode()==PAPER_GRAYSCALE&&common.paperRestoration().enabled
     &&common.paperTexture().enabled&&!common.paperTexture().skip)fillBackground=loadPaperTexture(m_settings->texturePath(m_pageId));
  return std::make_shared<UiUpdater>(m_filter, m_settings, std::move(m_dbg), params, newXform,
                                     generator.outputContentRect(), m_pageId, data.origImage(), outImg, fillZoneBase, automaskImg,
                                     despeckleState, despeckleVisualization, m_batchProcessing, m_debug,m_thumbnailCache,m_lastTab,outFilePath,neutralToneBase,toneBackground,fillBackground,common.paperTexture().opacity);
}  // Task::process

/**
 * Delete output files mutually exclusive to m_pageId.
 */
void Task::deleteMutuallyExclusiveOutputFiles() {
  switch (m_pageId.subPage()) {
    case PageId::SINGLE_PAGE:
      QFile::remove(m_outFileNameGen.filePathFor(PageId(m_pageId.imageId(), PageId::LEFT_PAGE)));
      QFile::remove(m_outFileNameGen.filePathFor(PageId(m_pageId.imageId(), PageId::RIGHT_PAGE)));
      break;
    case PageId::LEFT_PAGE:
    case PageId::RIGHT_PAGE:
      QFile::remove(m_outFileNameGen.filePathFor(PageId(m_pageId.imageId(), PageId::SINGLE_PAGE)));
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
                           const bool debug,std::shared_ptr<ThumbnailPixmapCache> sourceThumbnailCache,ImageViewTab activeTab,QString outputFilePath,QImage toneBase,QImage toneBackground,QImage fillBackground,int fillBackgroundOpacity)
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
      m_downscaledOrigImage((activeTab==TAB_DEWARPING||activeTab==TAB_PICTURE_ZONES)?timedPreview(origImage,"source preview"):QImage()),
      m_outputImage(outputImage),
      m_toneBase(std::move(toneBase)),m_toneBackground(std::move(toneBackground)),m_fillBackground(std::move(fillBackground)),m_fillBackgroundOpacity(fillBackgroundOpacity),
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

void Task::UiUpdater::updateUI(FilterUiInterface* ui) {
  QElapsedTimer uiTimer;uiTimer.start();
  // This function is executed from the GUI thread.
  ui->invalidateThumbnail(m_pageId);

  if (m_batchProcessing) {
    return;
  }

  OptionsWidget* const optWidget = m_filter->optionsWidget();
  optWidget->postUpdateUI();
  ui->setOptionsWidget(optWidget, ui->KEEP_OWNERSHIP);

  auto tabImageRectMap = std::make_unique<std::unordered_map<ImageViewTab, QRectF, std::hash<int>>>();

  auto imageView = std::make_unique<ImageView>(m_outputImage, m_downscaledOutputImage);
  if(!m_toneBase.isNull()&&!m_debug&&grayscaleTonePreviewEligible(m_params,m_settings->fillZonesForPage(m_pageId))){
    const auto fills=m_settings->fillZonesForPage(m_pageId),pictures=m_settings->pictureZonesForPage(m_pageId);const auto config=m_params;
    const auto backgroundPath=m_settings->texturePath(m_pageId);const auto sourceStamp=OutputFileParams(QFileInfo(m_pageId.imageId().filePath()));
    auto* preview=new GrayscaleTonePreview(m_toneBase,fills,m_xform.transform(),m_toneBackground,m_params.colorParams().colorCommonOptions().paperTexture().opacity,!m_params.isBlackOnWhite(),imageView.get());
    auto compatible=[settings=m_settings,page=m_pageId,config,fills,pictures,backgroundPath,sourceStamp]{return sameGrayscaleToneContext(settings->getParams(page),config)&&FillZoneComparator::equal(settings->fillZonesForPage(page),fills)&&PictureZoneComparator::equal(settings->pictureZonesForPage(page),pictures)&&settings->texturePath(page)==backgroundPath&&sourceStamp.matches(OutputFileParams(QFileInfo(page.imageId().filePath())));};
    QObject::connect(optWidget,&OptionsWidget::grayscaleToneRequested,preview,[preview,page=m_pageId,compatible](const PageId& changed,int tone,int white,bool* handled){if(changed==page&&compatible()){preview->request(tone,white);*handled=true;}});
    QObject::connect(preview,&GrayscaleTonePreview::ready,imageView.get(),[view=imageView.get(),settings=m_settings,page=m_pageId,cache=m_sourceThumbnailCache,path=m_outputFilePath,optWidget,compatible](const QImage& image,const QImage& small,const QImage& thumbnail,int tone,int white){
      const auto paper=settings->getParams(page).colorParams().colorCommonOptions().paperRestoration();if(!compatible()||paper.tone!=tone||paper.whitePoint!=white)return;
      if(view->replaceImage(image,small)){if(!path.isEmpty()){cache->publishEditingThumbnail(ImageId(path),thumbnail);settings->markToneThumbnailPreview(page);}emit optWidget->invalidateThumbnail(page);}
    });
    QObject::connect(preview,&GrayscaleTonePreview::failed,optWidget,&OptionsWidget::reloadRequested);
  }
  tabImageRectMap->insert(std::pair<ImageViewTab, QRectF>(TAB_OUTPUT, m_xform.resultingRect()));
  std::unique_ptr<QWidget> dewarpingView=std::make_unique<QWidget>();
  if(m_activeTab==TAB_DEWARPING){
    auto view = std::make_unique<DewarpingView>(
      m_origImage, m_downscaledOrigImage, m_xform.transform(),
      PolygonUtils::convexHull(
          std::vector<QPointF>(m_xform.resultingPreCropArea().begin(), m_xform.resultingPreCropArea().end())),
      m_virtContentRect, m_pageId, m_params.dewarpingOptions(), m_params.distortionModel(),
      optWidget->depthPerception());

  QObject::connect(optWidget, SIGNAL(depthPerceptionChanged(double)), view.get(),
                   SLOT(depthPerceptionChanged(double)));
  QObject::connect(view.get(), SIGNAL(distortionModelChanged(const dewarping::DistortionModel&)), optWidget,
                   SLOT(distortionModelChanged(const dewarping::DistortionModel&)));
  {
    // The Dewarping tab: the shared Output tab bar above a Grid / Result switch.
    auto holder=std::make_unique<QWidget>();auto* box=new QVBoxLayout(holder.get());box->setContentsMargins(0,0,0,0);box->setSpacing(0);
    const QString gridHint=tr("Click a blue curve to add a point  •  Drag a point (Ctrl or Shift: along an axis)  •  D deletes the point under the cursor  •  Editing switches to Manual");
    const QString resultHint=tr("Showing the dewarped page. Switch to Grid to edit the curves.");
    const bool result=optWidget->dewarpResultView();
    auto parts=tabbar::create(holder.get(),"dewarpingBar","dewarpingButtons","dewarpingScroll","dewarpingHint",result?resultHint:gridHint);
    const DewarpingMode modes[]={OFF,AUTO,MARGINAL,MANUAL};const DewarpingMode mode=m_params.dewarpingOptions().dewarpingMode();int current=0;for(int i=0;i<4;++i)if(modes[i]==mode)current=i;
    parts.row->addWidget(tabbar::caption(parts.bar,tr("Mode")));
    parts.row->addWidget(tabbar::group(parts.bar,{tr("Off"),tr("Auto"),tr("Marginal"),tr("Manual")},
        {tr("No dewarping."),tr("Detect the page curve from the text lines (experimental)."),tr("Detect the curve from the page edges (experimental)."),tr("Use the curves as you placed them.")},current,
        [optWidget,modes](int i){optWidget->setDewarpingModeFromBar(modes[i]);}));
    auto* depthCaption=tabbar::caption(parts.bar,tr("Depth"));parts.row->addSpacing(8);parts.row->addWidget(depthCaption);
    auto* depth=new QSlider(Qt::Horizontal,parts.bar);depth->setObjectName("dewarpingDepth");depth->setFixedWidth(120);
    depth->setRange(qRound(DepthPerception::minValue()*10),qRound(DepthPerception::maxValue()*10));depth->setValue(qRound(optWidget->depthPerception().value()*10));
    depth->setToolTip(tr("How deep the page curves away near the spine. Higher stretches the text near the spine more."));
    auto* depthValue=new QLabel(QLocale().toString(optWidget->depthPerception().value(),'f',1),parts.bar);depthValue->setMinimumWidth(24);
    parts.row->addWidget(depth);parts.row->addWidget(depthValue);
    for(QWidget* w:std::initializer_list<QWidget*>{depthCaption,depth,depthValue}){setDisabledReason(w,tr("Used when dewarping is Auto or Manual."));w->setEnabled(mode!=OFF);}
    QObject::connect(depth,&QSlider::valueChanged,optWidget,[optWidget,depthValue](int v){optWidget->setDepthFromBar(v);depthValue->setText(QLocale().toString(0.1*v,'f',1));});
    QObject::connect(depth,&QSlider::sliderReleased,optWidget,[optWidget]{optWidget->commitDepthFromBar();});
    auto* post=tabbar::button(parts.bar,tr("Post deskew"),tr("Deskew the page again after dewarping."));post->setObjectName("dewarpingPostDeskew");post->setCheckable(true);post->setChecked(m_params.dewarpingOptions().needPostDeskew());setDisabledReason(post,tr("Used when dewarping is Auto or Manual."));post->setEnabled(mode!=OFF);
    QObject::connect(post,&QToolButton::clicked,optWidget,[optWidget](bool on){optWidget->setPostDeskewFromBar(on);});parts.row->addWidget(post);
    auto* reset=tabbar::button(parts.bar,tr("Reset"),tr("Turn dewarping off for this page and forget its grid and depth. Choose Auto again for a freshly detected grid."));reset->setObjectName("dewarpingReset");
    QObject::connect(reset,&QToolButton::clicked,optWidget,[optWidget]{optWidget->resetDewarpingFromBar();});parts.row->addWidget(reset);
    auto* stack=new QStackedWidget(holder.get());
    parts.row->addSpacing(8);parts.row->addWidget(tabbar::caption(parts.bar,tr("View")));
    parts.row->addWidget(tabbar::group(parts.bar,{tr("Grid"),tr("Result")},{tr("The scan with the dewarping grid; drag the curves here."),tr("The dewarped page as it will be saved.")},result?1:0,
        [optWidget,stack,hint=parts.hint,gridHint,resultHint](int i){optWidget->setDewarpResultView(i==1);stack->setCurrentIndex(i);hint->setText(i==1?resultHint:gridHint);}));
    parts.row->addStretch(1);
    auto* apply=tabbar::button(parts.bar,tr("Apply to…"),tr("Copy this page's dewarping mode and Post deskew to other pages."));apply->setObjectName("dewarpingApply");
    QObject::connect(apply,&QToolButton::clicked,optWidget,[optWidget]{optWidget->showApplyDewarping();});parts.row->addWidget(apply);
    tabbar::finish(parts.bar);
    box->addWidget(parts.bar);
    stack->addWidget(view.release());stack->addWidget(new ImageView(m_outputImage,m_downscaledOutputImage));stack->setCurrentIndex(result?1:0);
    box->addWidget(stack,1);
    dewarpingView=std::move(holder);
  }
  tabImageRectMap->insert(
      std::pair<ImageViewTab, QRectF>(TAB_DEWARPING, m_xform.resultingPreCropArea().boundingRect()));

  }
  const QPixmap downscaledOrigPixmap(m_activeTab==TAB_PICTURE_ZONES?QPixmap::fromImage(m_downscaledOrigImage):QPixmap());
  std::unique_ptr<QWidget> pictureZoneEditor;
  if(m_activeTab!=TAB_PICTURE_ZONES)pictureZoneEditor=std::make_unique<QWidget>();
  else if (m_pictureMask.isNull()) {
    pictureZoneEditor = std::make_unique<ErrorWidget>(tr("Picture zones are only available in Mixed mode."));
  } else {
    pictureZoneEditor = std::make_unique<output::PictureZoneEditor>(m_origImage, downscaledOrigPixmap, m_pictureMask,
                                                                    m_xform.transform(), m_xform.resultingPreCropArea(),
                                                                    m_pageId, m_settings);
    QObject::connect(pictureZoneEditor.get(), SIGNAL(invalidateThumbnail(const PageId&)), optWidget,
                     SIGNAL(invalidateThumbnail(const PageId&)));
    tabImageRectMap->insert(
        std::pair<ImageViewTab, QRectF>(TAB_PICTURE_ZONES, m_xform.resultingPreCropArea().boundingRect()));
  }

  // We make sure we never need to update the original <-> output
  // mapping at run time, that is without reloading.
  // In OptionsWidget::dewarpingChanged() we make sure to reload
  // if we are on the "Fill zones" tab, and if not, it will be reloaded
  // anyway when another tab is selected.
  boost::function<QPointF(const QPointF&)> origToOutput;
  boost::function<QPointF(const QPointF&)> outputToOrig;
  if ((m_params.dewarpingOptions().dewarpingMode() != OFF) && m_params.distortionModel().isValid()) {
    const QTransform rotateXform
        = Utils::rotate(m_params.dewarpingOptions().getPostDeskewAngle(), m_xform.resultingRect().toRect());
    auto mapper = std::make_shared<DewarpingPointMapper>(m_params.distortionModel(), m_params.depthPerception().value(),
                                                         m_xform.transform(), m_virtContentRect, rotateXform);
    origToOutput = boost::bind(&DewarpingPointMapper::mapToDewarpedSpace, mapper, boost::placeholders::_1);
    outputToOrig = boost::bind(&DewarpingPointMapper::mapToWarpedSpace, mapper, boost::placeholders::_1);
  } else {
    using MapPointFunc = QPointF (QTransform::*)(const QPointF&) const;
    origToOutput = boost::bind((MapPointFunc) &QTransform::map, m_xform.transform(), boost::placeholders::_1);
    outputToOrig = boost::bind((MapPointFunc) &QTransform::map, m_xform.transformBack(), boost::placeholders::_1);
  }

  std::unique_ptr<QWidget> fillZoneEditor=std::make_unique<QWidget>();
  FillZoneEditor* fillEditor=nullptr;
  if(m_activeTab==TAB_FILL_ZONES){
  auto editor = std::make_unique<FillZoneEditor>(m_fillZoneBaseImage, m_downscaledFillZoneBaseImage, origToOutput,
                                                         outputToOrig, m_pageId, m_settings, m_outputImage);
  editor->setPageSelectionAccessor(m_filter->pageSelectionAccessor());
  editor->setOriginalDpm(m_origImage.dotsPerMeterX(),m_origImage.dotsPerMeterY());
  if(m_params.colorParams().colorMode()==COLOR_GRAYSCALE && m_params.colorParams().colorCommonOptions().fillOffcutFromPaper() && m_params.dewarpingOptions().dewarpingMode()==OFF)
    editor->setTextureEvidence(m_origImage,m_xform.resultingPreCropArea());
  if(m_params.dewarpingOptions().dewarpingMode()==OFF)editor->setOffcutArea(m_xform.resultingPreCropArea());
  if(!m_fillBackground.isNull())editor->setPaperBackground(m_fillBackground,m_fillBackgroundOpacity);
  QObject::connect(editor.get(),&FillZoneEditor::solidThumbnailPreview,optWidget,[cache=m_sourceThumbnailCache,settings=m_settings,page=m_pageId,path=m_outputFilePath](const QImage& image){
    if(path.isEmpty())return;cache->publishEditingThumbnail(ImageId(path),image);settings->markFillThumbnailPreview(page);
  });
  QObject::connect(editor.get(), SIGNAL(invalidateThumbnail(const PageId&)), optWidget,
                   SIGNAL(invalidateThumbnail(const PageId&)));
  tabImageRectMap->insert(std::pair<ImageViewTab, QRectF>(TAB_FILL_ZONES, m_xform.resultingRect()));

  fillEditor=editor.get();
  QObject::connect(editor.get(),&FillZoneEditor::reloadRequested,optWidget,&OptionsWidget::reloadRequested);
  QObject::connect(editor.get(),&FillZoneEditor::zonesSaved,optWidget,&OptionsWidget::fillZonesEdited);
  QObject::connect(editor.get(),&FillZoneEditor::sourceMerged,optWidget,[cache=m_sourceThumbnailCache,optWidget](const ImageId& id,const QImage& image){cache->recreateThumbnail(id,image);emit optWidget->invalidateAllThumbnails();});
  auto* fillLayout=new QVBoxLayout(fillZoneEditor.get());fillLayout->setContentsMargins(0,0,0,0);fillLayout->setSpacing(0);
  fillLayout->addWidget(editor->createNamedFillBar(fillZoneEditor.get()));fillLayout->addWidget(editor.release(),1);
  }
  std::unique_ptr<QWidget> despeckleView;
  if(m_activeTab!=TAB_DESPECKLING)despeckleView=std::make_unique<QWidget>();
  else if ((m_params.colorParams().colorMode() == COLOR_GRAYSCALE || m_params.colorParams().colorMode() == PAPER_GRAYSCALE)) {
    despeckleView = std::make_unique<ErrorWidget>(tr("Despeckling is available in black and white or mixed mode."));
  } else {
    despeckleView = std::make_unique<output::DespeckleView>(m_despeckleState, m_despeckleVisualization, m_debug);
    QObject::connect(optWidget, SIGNAL(despeckleLevelChanged(double, bool*)), despeckleView.get(),
                     SLOT(despeckleLevelChanged(double, bool*)));
    tabImageRectMap->insert(std::pair<ImageViewTab, QRectF>(TAB_DESPECKLING, m_xform.resultingRect()));
  }

  auto tabWidget = std::make_unique<TabbedImageView>();
  auto* mergeShortcut=new QShortcut(QKeySequence("Ctrl+M"),tabWidget.get());mergeShortcut->setAutoRepeat(false);
  mergeShortcut->setEnabled(QFileInfo(m_pageId.imageId().filePath()).suffix().compare("psd",Qt::CaseInsensitive)!=0);
  QObject::connect(mergeShortcut,&QShortcut::activated,tabWidget.get(),[fillEditor,base=m_outputImage,origToOutput,outputToOrig,page=m_pageId,settings=m_settings,cache=m_sourceThumbnailCache,optWidget,parent=tabWidget.get(),dpmX=m_origImage.dotsPerMeterX(),dpmY=m_origImage.dotsPerMeterY()]{
    if(fillEditor){fillEditor->mergeChangesToSource();return;}
    FillZoneEditor editor(base,ImageViewBase::createDownscaledImage(base),origToOutput,outputToOrig,page,settings);editor.setParent(parent);editor.setOriginalDpm(dpmX,dpmY);
    QObject::connect(&editor,&FillZoneEditor::reloadRequested,optWidget,&OptionsWidget::reloadRequested);
    QObject::connect(&editor,&FillZoneEditor::sourceMerged,optWidget,[cache,optWidget](const ImageId& id,const QImage& image){cache->recreateThumbnail(id,image);emit optWidget->invalidateAllThumbnails();});editor.mergeChangesToSource();
  });
  tabWidget->setDocumentMode(true);
  // On the right edge, out of the way: the tabs other than Output are rarely used (the user
  // chose this over a tab bar above the image, 1.0.68).
  tabWidget->setTabPosition(QTabWidget::East);
  {
    // Fill preset keys in the Output tab: 1-5 apply that preset to this page, as Apply To
    // does (texture samples are found on this page when it is rendered). Esc, Del or
    // Backspace right after removes it again. The shortcuts belong to the Output view, so
    // they are live only while it is shown and never clash with the Fill Zones editor's.
    QWidget* outputView = imageView.get();
    for (int slot = 0; slot < 5; ++slot) {
      auto* key = new QShortcut(QKeySequence(QString::number(slot + 1)), outputView);
      key->setContext(Qt::WindowShortcut);
      key->setAutoRepeat(false);
      QObject::connect(key, &QShortcut::activated, outputView,
                       [slot, settings = m_settings, page = m_pageId, optWidget, outputView] {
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
                         showOutputStatus(outputView,
                                          tr("%1 applied. Esc, Del or Backspace removes it.").arg(preset.name));
                         emit optWidget->reloadRequested();
                       });
    }
    const bool canUndo = outputPresetUndo().armed && outputPresetUndo().page == m_pageId;
    for (const auto& sequence : {QKeySequence(Qt::Key_Escape), QKeySequence(Qt::Key_Delete),
                                 QKeySequence(Qt::Key_Backspace)}) {
      auto* key = new QShortcut(sequence, outputView);
      key->setContext(Qt::WindowShortcut);
      key->setAutoRepeat(false);
      key->setEnabled(canUndo);
      QObject::connect(key, &QShortcut::activated, outputView,
                       [settings = m_settings, page = m_pageId, optWidget, outputView] {
                         auto& undo = outputPresetUndo();
                         if (!undo.armed || undo.page != page) return;
                         undo.armed = false;
                         settings->changeNamedFillForPage(page, undo.preset, true);
                         emit optWidget->invalidateThumbnail(page);
                         showOutputStatus(outputView, tr("%1 was removed.").arg(undo.preset.name));
                         emit optWidget->reloadRequested();
                       });
    }
  }
  tabWidget->addTab(imageView.release(), tr("Output"), TAB_OUTPUT);
  tabWidget->addTab(pictureZoneEditor.release(), tr("Picture zones"), TAB_PICTURE_ZONES);
  tabWidget->addTab(fillZoneEditor.release(), tr("Fill zones"), TAB_FILL_ZONES);
  tabWidget->addTab(dewarpingView.release(), tr("Dewarping"), TAB_DEWARPING);
  tabWidget->addTab(despeckleView.release(), tr("Despeckling"), TAB_DESPECKLING);
  {
    // Tabs the current mode can't use are greyed out, with the reason as their tooltip.
    const ColorMode mode = m_params.colorParams().colorMode();
    tabWidget->setTabAvailable(TAB_PICTURE_ZONES, mode == MIXED, tr("Picture zones are only available in Mixed mode."));
    tabWidget->setTabAvailable(TAB_DESPECKLING, (mode == BLACK_AND_WHITE) || (mode == MIXED),
                               tr("Despeckling is available in black and white or mixed mode."));
  }
  tabWidget->setCurrentTab(optWidget->lastTab());
  tabWidget->setImageRectMap(std::move(tabImageRectMap));

  QObject::connect(tabWidget.get(),&TabbedImageView::tabChanged,optWidget,[optWidget,prepared=m_activeTab](ImageViewTab tab){outputPresetUndo().armed=false;optWidget->tabChanged(tab);if(tab!=TAB_OUTPUT && tab!=prepared)emit optWidget->reloadRequested();});

  ui->setImageWidget(tabWidget.release(), ui->TRANSFER_OWNERSHIP, m_dbg.get());
  ImageLoader::traceTiming(QString("output UI tab=%1").arg(int(m_activeTab)),uiTimer.nsecsElapsed()/1e6);
}  // Task::UiUpdater::updateUI
}  // namespace output
