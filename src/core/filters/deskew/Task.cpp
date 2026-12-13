// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "Task.h"

#include <BinaryImage.h>
#include <BlackOnWhiteEstimator.h>
#include <Morphology.h>
#include <OrthogonalRotation.h>
#include <RasterOp.h>
#include <ReduceThreshold.h>
#include <SeedFill.h>
#include <SkewFinder.h>
#include <UnitsProvider.h>
#include <UpscaleIntegerTimes.h>
#include <core/ApplicationSettings.h>
#include <core/DefaultParams.h>
#include <core/DefaultParamsProvider.h>
#include <imageproc/Grayscale.h>
#include <imageproc/OrthogonalRotation.h>
#include <imageproc/PolygonRasterizer.h>
#include <imageproc/Transform.h>

#include <QPolygonF>
#include <QTransform>
#include <utility>

#include "DebugImagesImpl.h"
#include "Dpm.h"
#include "Filter.h"
#include "FilterData.h"
#include "FilterUiInterface.h"
#include "ImageView.h"
#include "ObliqueFinder.h"
#include "OptionsWidget.h"
#include "TaskStatus.h"
#include "filters/select_content/Task.h"

namespace deskew {
using namespace imageproc;

class Task::UiUpdater : public FilterResult {
 public:
  UiUpdater(std::shared_ptr<Filter> filter,
            std::unique_ptr<DebugImages> dbgImg,
            const QImage& image,
            const PageId& pageId,
            const ImageTransformation& xform,
            const OptionsWidget::UiData& uiData,
            bool batchProcessing);

  void updateUI(FilterUiInterface* ui) override;

  std::shared_ptr<AbstractFilter> filter() override { return m_filter; }

 private:
  std::shared_ptr<Filter> m_filter;
  std::unique_ptr<DebugImages> m_dbg;
  QImage m_image;
  QImage m_downscaledImage;
  PageId m_pageId;
  ImageTransformation m_xform;
  OptionsWidget::UiData m_uiData;
  bool m_batchProcessing;
};


Task::Task(std::shared_ptr<Filter> filter,
           std::shared_ptr<Settings> settings,
           std::shared_ptr<ImageSettings> imageSettings,
           std::shared_ptr<select_content::Task> nextTask,
           const PageId& pageId,
           const bool batchProcessing,
           const bool debug)
    : m_filter(std::move(filter)),
      m_settings(std::move(settings)),
      m_imageSettings(std::move(imageSettings)),
      m_nextTask(std::move(nextTask)),
      m_pageId(pageId),
      m_batchProcessing(batchProcessing) {
  if (debug) {
    m_dbg = std::make_unique<DebugImagesImpl>();
  }
}

Task::~Task() = default;

FilterResultPtr Task::process(const TaskStatus& status, FilterData data) {
  status.throwIfCancelled();

  const Dependencies deps(data.xform().preCropArea(), data.xform().preRotation());

  std::unique_ptr<Params> params(m_settings->getPageParams(m_pageId));
  std::optional<Params> priorParamsBeforeRecompute;
  updateFilterData(status, data, (!params || !deps.matches(params->dependencies())));

  OptionsWidget::UiData uiData;
  uiData.setDependencies(deps);

  // Ink mask of the page as automatic deskew sees it: orthogonally rotated and cleaned up.
  auto buildRotatedMask = [&]() -> BinaryImage {
    const QRectF imageArea(data.xform().transformBack().mapRect(data.xform().resultingRect()));
    const QRect boundedImageArea(imageArea.toRect().intersected(data.origImage().rect()));
    if (!boundedImageArea.isValid()) {
      return BinaryImage();
    }
    BinaryImage rotatedImage(
        orthogonalRotation(BinaryImage(data.grayImageBlackOnWhite(), boundedImageArea, data.bwThresholdBlackOnWhite()),
                           data.xform().preRotation().toDegrees()));
    const QSize unrotatedDpm(Dpm(data.origImage()).toSize());
    const Dpm rotatedDpm(data.xform().preRotation().rotate(unrotatedDpm));
    cleanup(status, rotatedImage, Dpi(rotatedDpm));
    return rotatedImage;
  };

  // Automatic oblique: measured from the column edges with the text lines made
  // horizontal by the deskew angle.  Returns the oblique setting.
  auto autoObliqueFor = [&](const BinaryImage& rotatedImage, const double deskewAngleDeg) -> std::optional<double> {
    BinaryImage horizontalMask;
    if (std::abs(deskewAngleDeg) < 1e-6) {
      horizontalMask = rotatedImage;
    } else {
      const int w = rotatedImage.width();
      const int h = rotatedImage.height();
      QTransform rotXform;
      const QPointF center(0.5 * w, 0.5 * h);
      rotXform.translate(-center.x(), -center.y());
      rotXform.rotate(deskewAngleDeg);
      rotXform.translate(center.x(), center.y());
      const QRectF srcRectF(0, 0, w, h);
      QPolygonF dstCorners;
      dstCorners << rotXform.map(srcRectF.topLeft()) << rotXform.map(srcRectF.topRight())
                 << rotXform.map(srcRectF.bottomRight()) << rotXform.map(srcRectF.bottomLeft());
      const QRect dstRect = dstCorners.boundingRect().toAlignedRect();
      if (dstRect.isValid()) {
        const QImage srcQ = rotatedImage.toQImage();
        const QImage dstQ = transform(srcQ, rotXform, dstRect, OutsidePixels::assumeWeakColor(Qt::white));
        horizontalMask = BinaryImage(dstQ);
      } else {
        horizontalMask = rotatedImage;
      }
    }
    const std::optional<double> found = findObliqueFromColumnEdges(horizontalMask, 5.0);
    if (!found) {
      return std::nullopt;
    }
    return -*found;
  };

  if (params) {
    // Auto is measured once (1.0.87): again only when the page changed (dependencies) or after
    // "Measure from top page edge" changed. The old test also compared the stored angle with a
    // fresh UiData (always 0), so every Auto page with a non-zero angle was measured again on
    // every visit to stages 3-6 and on every batch page, with the same result.
    if ((params->mode() == MODE_AUTO)
        && (!deps.matches(params->dependencies()) || m_settings->takeRemeasure(m_pageId))) {
      priorParamsBeforeRecompute = *params;
      params.reset();
    } else {
      uiData.setEffectiveDeskewAngle(params->deskewAngle());
      uiData.setEffectiveObliqueAngle(params->obliqueAngle());
      uiData.setMode(params->mode());
      uiData.setObliqueMode(params->obliqueMode());
      uiData.setFrame(params->frame());

      // Automatic oblique is measured once, when requested (Auto pressed); after that
      // the stored value is used like a manual one, as with STA's other Auto settings.
      if (params->obliqueMode() == MODE_AUTO && m_settings->pendingAutoOblique(m_pageId).value_or(false)) {
        // Deskew angle kept (e.g. Manual): measure oblique at that angle.
        status.throwIfCancelled();
        const BinaryImage rotatedImage(buildRotatedMask());
        if (!rotatedImage.isNull()) {
          if (const auto oblique = autoObliqueFor(rotatedImage, params->deskewAngle())) {
            uiData.setEffectiveObliqueAngle(*oblique);
          }
        }
      }

      Params newParams(uiData.effectiveDeskewAngle(), uiData.effectiveObliqueAngle(), deps, uiData.mode(),
                       uiData.obliqueMode());
      newParams.setFrame(uiData.frame());
      m_settings->setPageParams(m_pageId, newParams);
    }
  }

  if (!params) {
    const QRectF imageArea(data.xform().transformBack().mapRect(data.xform().resultingRect()));
    const QRect boundedImageArea(imageArea.toRect().intersected(data.origImage().rect()));

    status.throwIfCancelled();

    bool autoObliqueEnabled = false;
    if (priorParamsBeforeRecompute) {
      autoObliqueEnabled = priorParamsBeforeRecompute->autoOblique();
    } else if (const auto pending = m_settings->pendingAutoOblique(m_pageId)) {
      autoObliqueEnabled = *pending;
    } else {
      autoObliqueEnabled = DefaultParamsProvider::getInstance().getParams().getDeskewParams().isAutoOblique();
    }

    double preservedObliqueDeg = 0.;
    if (priorParamsBeforeRecompute && !priorParamsBeforeRecompute->autoOblique()) {
      preservedObliqueDeg = priorParamsBeforeRecompute->obliqueAngle();
    }

    if (boundedImageArea.isValid()) {
      BinaryImage rotatedImage(orthogonalRotation(
          BinaryImage(data.grayImageBlackOnWhite(), boundedImageArea, data.bwThresholdBlackOnWhite()),
          data.xform().preRotation().toDegrees()));
      if (m_dbg) {
        m_dbg->add(rotatedImage, "bw_rotated");
      }

      const QSize unrotatedDpm(Dpm(data.origImage()).toSize());
      const Dpm rotatedDpm(data.xform().preRotation().rotate(unrotatedDpm));
      cleanup(status, rotatedImage, Dpi(rotatedDpm));
      if (m_dbg) {
        m_dbg->add(rotatedImage, "after_cleanup");
      }

      status.throwIfCancelled();

      SkewFinder skewFinder;
      skewFinder.setResolutionRatio((double) rotatedDpm.horizontal() / rotatedDpm.vertical());
      const Skew skew(m_settings->algoContentBased() ? skewFinder.findSkew(rotatedImage)
                                                     : skewFinder.findSkewFromTopEdge(rotatedImage));

      if (skew.confidence() >= Skew::GOOD_CONFIDENCE) {
        uiData.setEffectiveDeskewAngle(-skew.angle());
      } else {
        uiData.setEffectiveDeskewAngle(0);
      }
      uiData.setMode(MODE_AUTO);
      uiData.setObliqueMode(autoObliqueEnabled ? MODE_AUTO : MODE_MANUAL);

      // Keep an automatic oblique measured earlier unless it was requested again or
      // the page's earlier geometry (orientation, split) changed.
      const bool keepMeasuredOblique = priorParamsBeforeRecompute && priorParamsBeforeRecompute->autoOblique()
                                       && deps.matches(priorParamsBeforeRecompute->dependencies())
                                       && !m_settings->pendingAutoOblique(m_pageId).value_or(false);
      if (autoObliqueEnabled && keepMeasuredOblique) {
        uiData.setEffectiveObliqueAngle(priorParamsBeforeRecompute->obliqueAngle());
      } else if (autoObliqueEnabled) {
        if (const auto oblique = autoObliqueFor(rotatedImage, uiData.effectiveDeskewAngle())) {
          uiData.setEffectiveObliqueAngle(*oblique);
        }
      } else {
        uiData.setEffectiveObliqueAngle(preservedObliqueDeg);
      }

      if (priorParamsBeforeRecompute) {
        uiData.setFrame(priorParamsBeforeRecompute->frame());
      }
      Params newParams(uiData.effectiveDeskewAngle(), uiData.effectiveObliqueAngle(), deps, uiData.mode(),
                       uiData.obliqueMode());
      newParams.setFrame(uiData.frame());
      m_settings->setPageParams(m_pageId, newParams);

      status.throwIfCancelled();
    }
  }

  ImageTransformation newXform(data.xform());
  newXform.setPostRotation(uiData.effectiveDeskewAngle());
  newXform.setPostOblique(uiData.effectiveObliqueAngle());

  if (m_nextTask) {
    return m_nextTask->process(status, FilterData(data, newXform));
  } else {
    return std::make_shared<UiUpdater>(m_filter, std::move(m_dbg), data.origImage(), m_pageId, newXform, uiData,
                                       m_batchProcessing);
  }
}  // Task::process

void Task::cleanup(const TaskStatus& status, BinaryImage& image, const Dpi& dpi) {
  // We don't have to clean up every piece of garbage.
  // The only concern are the horizontal shadows, which we remove here.

  Dpi reducedDpi(dpi);
  BinaryImage reducedImage;

  {
    ReduceThreshold reductor(image);
    while (reducedDpi.horizontal() >= 200 && reducedDpi.vertical() >= 200) {
      reductor.reduce(2);
      reducedDpi = Dpi(reducedDpi.horizontal() / 2, reducedDpi.vertical() / 2);
    }
    reducedImage = reductor.image();
  }

  status.throwIfCancelled();

  const QSize brick(from150dpi(QSize(200, 14), reducedDpi));
  BinaryImage opened(openBrick(reducedImage, brick, BLACK));
  reducedImage.release();

  status.throwIfCancelled();

  BinaryImage seed(upscaleIntegerTimes(opened, image.size(), WHITE));
  opened.release();

  status.throwIfCancelled();

  BinaryImage garbage(seedFill(seed, image, CONN8));
  seed.release();

  status.throwIfCancelled();

  rasterOp<RopSubtract<RopDst, RopSrc>>(image, garbage);
}  // Task::cleanup

int Task::from150dpi(int size, int targetDpi) {
  const int newSize = (size * targetDpi + 75) / 150;
  if (newSize < 1) {
    return 1;
  }
  return newSize;
}

QSize Task::from150dpi(const QSize& size, const Dpi& targetDpi) {
  const int width = from150dpi(size.width(), targetDpi.horizontal());
  const int height = from150dpi(size.height(), targetDpi.vertical());
  return QSize(width, height);
}

void Task::updateFilterData(const TaskStatus& status, FilterData& data, bool needUpdate) {
  const std::unique_ptr<ImageSettings::PageParams> params = m_imageSettings->getPageParams(m_pageId);
  if (!needUpdate && params) {
    data.updateImageParams(*params);
  } else {
    const GrayImage& img = data.grayImage();
    BinaryImage mask(img.size(), BLACK);
    PolygonRasterizer::fillExcept(mask, WHITE, data.xform().resultingPreCropArea(), Qt::WindingFill);
    bool isBlackOnWhite = true;
    if (ApplicationSettings::getInstance().isBlackOnWhiteDetectionEnabled()) {
      isBlackOnWhite = BlackOnWhiteEstimator::isBlackOnWhite(data.grayImage(), data.xform(), status, m_dbg.get());
    }
    ImageSettings::PageParams newParams(BinaryThreshold::otsuThreshold(GrayscaleHistogram(img, mask)), isBlackOnWhite);

    m_imageSettings->setPageParams(m_pageId, newParams);
    data.updateImageParams(newParams);
  }
}

/*============================ Task::UiUpdater ==========================*/

Task::UiUpdater::UiUpdater(std::shared_ptr<Filter> filter,
                           std::unique_ptr<DebugImages> dbgImg,
                           const QImage& image,
                           const PageId& pageId,
                           const ImageTransformation& xform,
                           const OptionsWidget::UiData& uiData,
                           const bool batchProcessing)
    : m_filter(std::move(filter)),
      m_dbg(std::move(dbgImg)),
      m_image(image),
      m_downscaledImage(batchProcessing ? QImage()
                                        : ImageView::createDownscaledImage(image)),  // not shown in batch (1.0.87)
      m_pageId(pageId),
      m_xform(xform),
      m_uiData(uiData),
      m_batchProcessing(batchProcessing) {}

void Task::UiUpdater::updateUI(FilterUiInterface* ui) {
  // This function is executed from the GUI thread.
  ui->invalidateThumbnail(m_pageId);

  if (m_batchProcessing) {
    return;
  }

  OptionsWidget* const optWidget = m_filter->optionsWidget();
  optWidget->postUpdateUI(m_uiData);
  ui->setOptionsWidget(optWidget, ui->KEEP_OWNERSHIP);

  auto* view = new ImageView(m_image, m_downscaledImage, m_xform, m_uiData.frame());
  ui->setImageWidget(view, ui->TRANSFER_OWNERSHIP, m_dbg.get());

  QObject::connect(view, SIGNAL(manualDeskewAngleSet(double)), optWidget, SLOT(manualDeskewAngleSetExternally(double)));
  QObject::connect(optWidget, SIGNAL(manualDeskewAngleSet(double)), view, SLOT(manualDeskewAngleSetExternally(double)));
  QObject::connect(view, SIGNAL(manualObliqueAngleSet(double)), optWidget,
                   SLOT(manualObliqueAngleSetExternally(double)));
  QObject::connect(optWidget, SIGNAL(manualObliqueAngleSet(double)), view,
                   SLOT(manualObliqueAngleSetExternally(double)));
  QObject::connect(optWidget, SIGNAL(frameViewChanged(bool)), view, SLOT(setFrameView(bool)));
  QObject::connect(view, SIGNAL(frameSet(QPolygonF)), optWidget, SLOT(frameSetExternally(QPolygonF)));
}
}  // namespace deskew
