// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_OUTPUT_TASK_H_
#define SCANTAILOR_OUTPUT_TASK_H_

#include <QColor>
#include <QImage>
#include <memory>
#include <stdexcept>

#include "FilterResult.h"
#include "ImageViewTab.h"
#include "NonCopyable.h"
#include "OutputFileNameGenerator.h"
#include "PageId.h"

class DebugImages;
class TaskStatus;
class FilterData;
class ThumbnailPixmapCache;
class ImageTransformation;
class QPolygonF;
class QSize;
class QImage;
class Dpi;

namespace imageproc {
class BinaryImage;
}

namespace dewarping {
class DistortionModel;
}

namespace output {
class Filter;
class Settings;
class Params;
class OutputImage;
class DespeckleState;
class DespeckleVisualization;
struct ProcessPlan;
struct PageImages;
struct ExportTargets;
struct ExportWrites;
struct RenderAttempt;

class Task {
  DECLARE_NON_COPYABLE(Task)

 public:
  Task(std::shared_ptr<Filter> filter,
       std::shared_ptr<Settings> settings,
       std::shared_ptr<ThumbnailPixmapCache> thumbnailCache,
       const PageId& pageId,
       const OutputFileNameGenerator& outFileNameGen,
       ImageViewTab lastTab,
       bool batch,
       bool debug);

  virtual ~Task();
  FilterResultPtr process(const TaskStatus& status, const FilterData& data, const QPolygonF& contentRectPhys);

 private:
  class UiUpdater;

  void deleteMutuallyExclusiveOutputFiles();

  // Steps of process(); see Task.cpp.
  FilterResultPtr checkRequiredPaperTexture(const Params& params) const;
  QImage loadNeutralToneBase(const ProcessPlan& plan) const;
  QImage loadReusablePaperBase(const ProcessPlan& plan) const;
  bool reuseSolidFillPreview(const TaskStatus& status, const ProcessPlan& plan, PageImages& images);
  FilterResultPtr renderAndExport(const TaskStatus& status,
                                  const FilterData& data,
                                  const QPolygonF& contentRectPhys,
                                  ProcessPlan& plan,
                                  PageImages& images);
  RenderAttempt renderOutput(const TaskStatus& status,
                             const FilterData& data,
                             ProcessPlan& plan,
                             PageImages& images,
                             dewarping::DistortionModel& distortionModel,
                             const ExportTargets& targets);
  std::unique_ptr<OutputImage> renderFromToneBase(const TaskStatus& status,
                                                  const ProcessPlan& plan,
                                                  const PageImages& images) const;
  std::unique_ptr<OutputImage> renderFromPaperBase(const TaskStatus& status,
                                                   const FilterData& data,
                                                   ProcessPlan& plan,
                                                   PageImages& images,
                                                   dewarping::DistortionModel& distortionModel);
  void writePaperBaseCache(const ProcessPlan& plan, const QImage& paperBase) const;
  std::unique_ptr<OutputImage> renderFull(const TaskStatus& status,
                                          const FilterData& data,
                                          ProcessPlan& plan,
                                          PageImages& images,
                                          dewarping::DistortionModel& distortionModel,
                                          const ExportTargets& targets);
  FilterResultPtr textureFailureResult(const TaskStatus& status,
                                       const FilterData& data,
                                       const ProcessPlan& plan,
                                       const dewarping::DistortionModel& distortionModel,
                                       const std::runtime_error& error);
  FilterResultPtr fillZonesRecoveryView(const TaskStatus& status,
                                        const FilterData& data,
                                        const ProcessPlan& plan,
                                        const dewarping::DistortionModel& distortionModel);
  void reloadParamsAfterRender(ProcessPlan& plan, const dewarping::DistortionModel& distortionModel);
  bool needsSecondPassForLegacyFills(const ProcessPlan& plan, const dewarping::DistortionModel& distortionModel);
  void refreshImageParams(ProcessPlan& plan) const;
  // Returns false when the file could not be written.
  bool writeMainOutput(const ProcessPlan& plan, const QImage& image, ExportWrites& writes);
  void storeOutputParams(const ProcessPlan& plan, const ExportTargets& targets, const ExportWrites& writes);
  QImage fillZoneEditingBase(const TaskStatus& status,
                             const FilterData& data,
                             const ProcessPlan& plan,
                             const PageImages& images,
                             bool needReprocess);
  QImage buildFillZoneBase(const TaskStatus& status,
                           const FilterData& data,
                           const ProcessPlan& plan,
                           const PageImages& images);
  QImage renderCleanBase(const TaskStatus& status, const FilterData& data, const ProcessPlan& plan) const;
  void storeNeutralToneBase(const TaskStatus& status, const ProcessPlan& plan, const QImage& neutralToneBase) const;
  FilterResultPtr makeUiResult(const FilterData& data,
                               const ProcessPlan& plan,
                               const PageImages& images,
                               const QImage& fillZoneBase,
                               const DespeckleState& despeckleState,
                               const DespeckleVisualization& despeckleVisualization);

  std::shared_ptr<Filter> m_filter;
  std::shared_ptr<Settings> m_settings;
  std::shared_ptr<ThumbnailPixmapCache> m_thumbnailCache;
  std::unique_ptr<DebugImages> m_dbg;
  PageId m_pageId;
  OutputFileNameGenerator m_outFileNameGen;
  ImageViewTab m_lastTab;
  bool m_batchProcessing;
  bool m_debug;
};
}  // namespace output
#endif  // ifndef SCANTAILOR_OUTPUT_TASK_H_
