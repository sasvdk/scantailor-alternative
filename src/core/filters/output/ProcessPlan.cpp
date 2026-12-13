// SPDX-License-Identifier: GPL-3.0-or-later
#include "ProcessPlan.h"

#include <DewarpingPointMapper.h>

#include <QCryptographicHash>
#include <QDir>
#include <QDomDocument>
#include <boost/bind/bind.hpp>
#include <boost/function.hpp>
#include <memory>

#include "FilterData.h"
#include "OutputFileNameGenerator.h"
#include "OutputParams.h"
#include "Settings.h"
#include "Utils.h"
#include "filters/output/render/FillEditingCache.h"
#include "filters/output/render/GrayscaleTonePreview.h"
#include "filters/output/restoration/PaperTexture.h"
#include "filters/output/restoration/TextureFill.h"

namespace output {
OutputPagePaths OutputPagePaths::forPage(const QString& sourcePath, const QString& outputPath, const QString& outDir) {
  const QString fileName = QFileInfo(outputPath).fileName();
  OutputPagePaths paths;
  paths.source = sourcePath;
  paths.output = outputPath;
  paths.foregroundDir = Utils::foregroundDir(outDir);
  paths.backgroundDir = Utils::backgroundDir(outDir);
  paths.originalBackgroundDir = Utils::originalBackgroundDir(outDir);
  paths.automaskDir = Utils::automaskDir(outDir);
  paths.specklesDir = Utils::specklesDir(outDir);
  paths.foreground = QDir(paths.foregroundDir).absoluteFilePath(fileName);
  paths.background = QDir(paths.backgroundDir).absoluteFilePath(fileName);
  paths.originalBackground = QDir(paths.originalBackgroundDir).absoluteFilePath(fileName);
  paths.automask = QDir(paths.automaskDir).absoluteFilePath(fileName);
  paths.speckles = QDir(paths.specklesDir).absoluteFilePath(fileName);
  return paths;
}

ProcessPlan::ProcessPlan(const PageId& pageId,
                         const TaskMode& taskMode,
                         const Params& pageParams,
                         const ImageTransformation& outputXform,
                         const OutputGenerator& outputGenerator,
                         const OutputPagePaths& pagePaths,
                         const OutputImageParams& outputImageParams)
    : page(pageId),
      mode(taskMode),
      params(pageParams),
      common(pageParams.colorParams().colorCommonOptions()),
      renderParams(pageParams.colorParams(), pageParams.splittingOptions()),
      xform(outputXform),
      generator(outputGenerator),
      paths(pagePaths),
      exportedFiles{QFileInfo(pagePaths.source), QFileInfo(pagePaths.output), QFileInfo(pagePaths.foreground),
                    QFileInfo(pagePaths.background), QFileInfo(pagePaths.originalBackground)},
      automaskFile(pagePaths.automask),
      specklesFile(pagePaths.speckles),
      imageParams(outputImageParams),
      needPictureEditor(renderParams.mixedOutput() && !taskMode.batch && taskMode.lastTab == TAB_PICTURE_ZONES),
      needSpecklesImage((pageParams.despeckleLevel() != .0) && renderParams.needBinarization() && !taskMode.batch
                        && taskMode.lastTab == TAB_DESPECKLING) {}

namespace {
void resetAutoPictureZonesIfShapeChanged(Settings& settings, const PageId& page, const Params& params) {
  std::unique_ptr<OutputParams> storedOutputParams(settings.getOutputParams(page));
  if (storedOutputParams != nullptr) {
    if (storedOutputParams->outputImageParams().getPictureShapeOptions() != params.pictureShapeOptions()) {
      // if picture shape options changed, reset auto picture zones
      OutputProcessingParams outputProcessingParams = settings.getOutputProcessingParams(page);
      outputProcessingParams.setAutoZonesFound(false);
      settings.setOutputProcessingParams(page, outputProcessingParams);
    }
  }
}

OutputImageParams outputImageParamsFor(const Settings& settings,
                                       const PageId& page,
                                       const Params& params,
                                       const ImageTransformation& xform,
                                       const OutputGenerator& generator) {
  return OutputImageParams(generator.outputImageSize(), generator.outputContentRect(), xform, params.outputDpi(),
                           params.colorParams(), params.splittingOptions(), params.dewarpingOptions(),
                           params.distortionModel(), params.depthPerception(), params.despeckleLevel(),
                           params.pictureShapeOptions(), settings.getOutputProcessingParams(page),
                           params.isBlackOnWhite());
}

void resolveLegacyFillRemovalsBeforeRender(Settings& settings,
                                           const PageId& page,
                                           const Params& params,
                                           const ImageTransformation& xform,
                                           const OutputGenerator& generator) {
  if (!settings.legacyNamedFillRemovals(page).empty()) {
    boost::function<QPointF(const QPointF&)> map;
    if (params.dewarpingOptions().dewarpingMode() != OFF && params.distortionModel().isValid()) {
      auto rotation = Utils::rotate(params.dewarpingOptions().getPostDeskewAngle(), xform.resultingRect().toRect());
      auto mapper = std::make_shared<dewarping::DewarpingPointMapper>(
          params.distortionModel(), params.depthPerception().value(), xform.transform(), generator.outputContentRect(),
          rotation);
      map = boost::bind(&dewarping::DewarpingPointMapper::mapToDewarpedSpace, mapper, boost::placeholders::_1);
    } else if (params.dewarpingOptions().dewarpingMode() == OFF) {
      map = [transform = xform.transform()](const QPointF& point) { return transform.map(point); };
    }
    if (map)
      settings.resolveLegacyNamedFillRemovals(page, map, generator.outputImageSize());
  }
}

OutputFreshness checkPlanFreshness(const Settings& settings, const ProcessPlan& plan) {
  const std::unique_ptr<OutputParams> storedOutputParams(settings.getOutputParams(plan.page));
  // Processing is strict: no thumbnail preview tolerance.
  const OutputFreshnessRequest freshnessRequest{
      plan.imageParams,
      plan.pictureZones,
      plan.fillZones,
      plan.renderParams,
      plan.exportedFiles,
      false,
      false,
      plan.needPictureEditor ? &plan.automaskFile : nullptr,
      plan.needSpecklesImage ? &plan.specklesFile : nullptr,
  };
  return checkOutputFreshness(storedOutputParams.get(), freshnessRequest);
}
}  // namespace

ProcessPlan buildProcessPlan(Settings& settings,
                             const PageId& page,
                             const OutputFileNameGenerator& names,
                             const TaskMode& mode,
                             const Params& params,
                             const FilterData& data,
                             const QPolygonF& contentRectPhys) {
  ImageTransformation xform(data.xform());
  xform.postScaleToDpi(params.outputDpi());
  const QString outputPath = names.filePathFor(page);
  const OutputPagePaths paths = OutputPagePaths::forPage(page.imageId().filePath(), outputPath, names.outDir());

  resetAutoPictureZonesIfShapeChanged(settings, page, params);  // Before the processing params are read.
  const QString edgeSignature = settings.edgeCleanupSignature(page, params);
  const OutputGenerator generator(xform, contentRectPhys, edgeSignature);
  ProcessPlan plan(page, mode, params, xform, generator, paths,
                   outputImageParamsFor(settings, page, params, xform, generator));
  plan.edgeSignature = edgeSignature;
  plan.contentRectPhys = contentRectPhys;
  plan.sourceDpmX = data.origImage().dotsPerMeterX();
  plan.sourceDpmY = data.origImage().dotsPerMeterY();

  plan.pictureZones = settings.pictureZonesForPage(page);
  resolveLegacyFillRemovalsBeforeRender(settings, page, params, xform, generator);  // Before the fills are read.
  plan.fillZones = settings.fillZonesForPage(page);
  plan.imageParams.setTextureSignature(paperTextureSignature(settings.texturePath(page))
                                       + textureFillCacheSignature(plan.fillZones) + edgeSignature);

  const QSize contentSize = generator.outputContentRect().size();
  plan.reusableSolidBase = !mode.debug && reusableSolidFillBase(params, plan.fillZones, contentSize);
  plan.reusablePaperBase = !mode.debug && reusableSolidFillBase(params, plan.fillZones, contentSize, true);
  plan.fillCachePrefix
      = QString::fromLatin1(QCryptographicHash::hash(outputPath.toUtf8(), QCryptographicHash::Sha256).toHex());
  plan.toneEligible
      = !mode.debug && grayscaleTonePreviewEligible(params, plan.fillZones) && !generator.outputContentRect().isEmpty();
  plan.freshness = checkPlanFreshness(settings, plan);
  return plan;
}

QString fillEditingBasePath(const ProcessPlan& plan, const Params& current) {
  return fillEditingCachePath(plan.paths.output, plan.imageParams, plan.pictureZones, plan.fillZones, current,
                              plan.exportedFiles.source, plan.page, plan.xform, plan.contentRectPhys, plan.sourceDpmX,
                              plan.sourceDpmY, plan.reusableSolidBase, plan.edgeSignature);
}

QString paperBaseCachePath(const ProcessPlan& plan, const Params& current) {
  return fillEditingCachePath(plan.paths.output, plan.imageParams, plan.pictureZones, plan.fillZones, current,
                              plan.exportedFiles.source, plan.page, plan.xform, plan.contentRectPhys, plan.sourceDpmX,
                              plan.sourceDpmY, true, plan.edgeSignature);
}

Params neutralToneParams(Params params) {
  auto color = params.colorParams();
  auto common = color.colorCommonOptions();
  auto paper = common.paperRestoration();
  paper.tone = 0;
  paper.whitePoint = 255;
  common.setPaperRestoration(paper);
  common.setPaperTexture({});
  color.setColorCommonOptions(common);
  params.setColorParams(color);
  return params;
}

OutputImageParams neutralToneImageParams(const OutputImageParams& imageParams, const QString& edgeSignature) {
  QDomDocument doc;
  auto xml = imageParams.toXml(doc, "output");
  xml.removeAttribute("grayscaleToneRevision");
  xml.setAttribute("textureSignature", edgeSignature);
  auto textures = xml.elementsByTagName("paper-texture");
  while (!textures.isEmpty()) {
    auto node = textures.at(0);
    node.parentNode().removeChild(node);
  }
  auto nodes = xml.elementsByTagName("paper-restoration");
  for (int i = 0; i < nodes.size(); ++i) {
    auto node = nodes.at(i).toElement();
    node.setAttribute("tone", 0);
    node.removeAttribute("whitePoint");
  }
  return OutputImageParams(xml);
}

QString neutralToneCachePath(const ProcessPlan& plan, const Params& current) {
  ZoneSet noFills;
  auto path = fillEditingCachePath(plan.paths.output, neutralToneImageParams(plan.imageParams, plan.edgeSignature),
                                   plan.pictureZones, noFills, neutralToneParams(current), plan.exportedFiles.source,
                                   plan.page, plan.xform, plan.contentRectPhys, plan.sourceDpmX, plan.sourceDpmY, false,
                                   plan.edgeSignature);
  return path.replace("/cache/fill-edit/", "/cache/tone-base-v2/");
}

RenderRoute chooseRenderRoute(const ProcessPlan& plan, bool haveNeutralToneBase) {
  if (plan.toneEligible && haveNeutralToneBase) {
    return RenderRoute::FromToneBase;
  }
  if (plan.reusablePaperBase) {
    return RenderRoute::FromPaperBase;
  }
  return RenderRoute::Full;
}

bool shouldLoadNeutralToneBase(const ProcessPlan& plan, bool needReprocess) {
  return plan.toneEligible && (needReprocess || (!plan.mode.batch && plan.mode.lastTab == TAB_OUTPUT));
}

bool mayReuseSolidFillPreview(const ProcessPlan& plan, bool haveReusableBase) {
  return plan.reusableSolidBase && haveReusableBase && !plan.mode.batch && plan.mode.lastTab == TAB_FILL_ZONES;
}

bool needsFillZoneBase(const ProcessPlan& plan, bool haveCapturedBase) {
  return haveCapturedBase || plan.reusableSolidBase
         || (!plan.mode.batch && plan.mode.lastTab == TAB_FILL_ZONES && !plan.fillZones.empty());
}

ExportTargets exportTargets(const ProcessPlan& plan) {
  ExportTargets targets;
  targets.automask = plan.renderParams.mixedOutput();
  targets.speckles = (plan.params.despeckleLevel() != .0) && plan.renderParams.needBinarization();
  return targets;
}
}  // namespace output
