#include "Dpm.h"
#include "filters/output/render/FillEditingCache.h"
#include "filters/output/restoration/TextureFill.h"
// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "CacheDrivenTask.h"

#include <QDir>
#include <QFileInfo>
#include <utility>

#include "IncompleteThumbnail.h"
#include "OutputFreshness.h"
#include "OutputParams.h"
#include "PageInfo.h"
#include "Params.h"
#include "RenderParams.h"
#include "Settings.h"
#include "Thumbnail.h"
#include "Utils.h"
#include "core/AbstractFilterDataCollector.h"
#include "core/ThumbnailCollector.h"
#include "filters/output/render/OutputGenerator.h"
#include "filters/output/restoration/PaperTexture.h"

namespace output {
CacheDrivenTask::CacheDrivenTask(std::shared_ptr<Settings> settings, const OutputFileNameGenerator& outFileNameGen)
    : m_settings(std::move(settings)), m_outFileNameGen(outFileNameGen) {}

CacheDrivenTask::~CacheDrivenTask() = default;

void CacheDrivenTask::process(const PageInfo& pageInfo,
                              AbstractFilterDataCollector* collector,
                              const ImageTransformation& xform,
                              const QPolygonF& contentRectPhys) {
  auto* thumbCol = dynamic_cast<ThumbnailCollector*>(collector);
  auto* readiness = dynamic_cast<OutputReadinessCollector*>(collector);
  if (thumbCol || readiness) {
    if (readiness)
      readiness->reachedOutput = true;
    const QFileInfo sourceFileInfo(pageInfo.id().imageId().filePath());
    const QString outFilePath(m_outFileNameGen.filePathFor(pageInfo.id()));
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

    const Params params(m_settings->getParams(pageInfo.id()));
    RenderParams renderParams(params.colorParams(), params.splittingOptions());

    ImageTransformation newXform(xform);
    newXform.postScaleToDpi(params.outputDpi());

    OutputFreshness freshness;
    const std::unique_ptr<OutputParams> storedOutputParams(m_settings->getOutputParams(pageInfo.id()));

    if (storedOutputParams) {
      const QString edgeSignature = m_settings->edgeCleanupSignature(pageInfo.id(), params);
      const OutputGenerator generator(newXform, contentRectPhys);
      OutputImageParams newOutputImageParams(
          generator.outputImageSize(), generator.outputContentRect(), newXform, params.outputDpi(),
          params.colorParams(), params.splittingOptions(), params.dewarpingOptions(), params.distortionModel(),
          params.depthPerception(), params.despeckleLevel(), params.pictureShapeOptions(),
          m_settings->getOutputProcessingParams(pageInfo.id()), params.isBlackOnWhite());

      newOutputImageParams.setTextureSignature(paperTextureSignature(m_settings->texturePath(pageInfo.id()))
                                               + textureFillCacheSignature(m_settings->fillZonesForPage(pageInfo.id()))
                                               + edgeSignature);
      const ZoneSet newPictureZones(m_settings->pictureZonesForPage(pageInfo.id()));
      const ZoneSet newFillZones(m_settings->fillZonesForPage(pageInfo.id()));
      const OutputFileSet files{sourceFileInfo, outFileInfo, foregroundFileInfo, backgroundFileInfo,
                                originalBackgroundFileInfo};
      // Export readiness stays strict; only thumbnails may show an unexported preview.
      const OutputFreshnessRequest request{
          newOutputImageParams,
          newPictureZones,
          newFillZones,
          renderParams,
          files,
          !readiness && m_settings->hasToneThumbnailPreview(pageInfo.id()),
          !readiness && m_settings->hasFillThumbnailPreview(pageInfo.id()),
      };
      freshness = checkOutputFreshness(storedOutputParams.get(), request);
      if (readiness) {
        readiness->sourceUnchanged = freshness.sourceUnchanged;
      }
    }
    const bool needReprocess = !freshness.current();

    if (readiness) {
      readiness->current = !needReprocess;
      return;
    }

    if (needReprocess) {
      thumbCol->processThumbnail(std::unique_ptr<QGraphicsItem>(new IncompleteThumbnail(
          thumbCol->thumbnailCache(), thumbCol->maxLogicalThumbSize(), pageInfo.imageId(), newXform)));
    } else {
      const ImageTransformation outXform(newXform.resultingRect(), params.outputDpi());

      thumbCol->processThumbnail(std::unique_ptr<QGraphicsItem>(
          new Thumbnail(thumbCol->thumbnailCache(), thumbCol->maxLogicalThumbSize(), ImageId(outFilePath), outXform)));
    }
  }
}  // CacheDrivenTask::process
}  // namespace output
