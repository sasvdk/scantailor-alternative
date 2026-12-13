// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_OUTPUT_PROCESSPLAN_H_
#define SCANTAILOR_OUTPUT_PROCESSPLAN_H_

#include <QFileInfo>
#include <QImage>
#include <QPolygonF>
#include <QString>

#include "BinaryImage.h"
#include "ColorCommonOptions.h"
#include "ImageTransformation.h"
#include "ImageViewTab.h"
#include "OutputFreshness.h"
#include "OutputImageParams.h"
#include "PageId.h"
#include "Params.h"
#include "RenderParams.h"
#include "ZoneSet.h"
#include "filters/output/render/OutputGenerator.h"

class FilterData;
class OutputFileNameGenerator;

namespace output {
class Settings;

/** The files of one output page. String work only; nothing is read from disk. */
struct OutputPagePaths {
  QString source;
  QString output;
  QString foregroundDir;
  QString backgroundDir;
  QString originalBackgroundDir;
  QString automaskDir;
  QString specklesDir;
  QString foreground;
  QString background;
  QString originalBackground;
  QString automask;
  QString speckles;

  static OutputPagePaths forPage(const QString& sourcePath, const QString& outputPath, const QString& outDir);
};

/** How the task was created: a batch export or a visit to one tab, with or without debug images. */
struct TaskMode {
  bool batch = false;
  ImageViewTab lastTab = TAB_OUTPUT;
  bool debug = false;
};

/**
 * What Task::process decides before it renders: the page's settings, its files, the cache
 * decisions and whether the stored output is current.
 *
 * Move-only, and passed by reference: a render updates params, imageParams and pictureZones,
 * and every later step must see those updates.
 */
struct ProcessPlan {
  ProcessPlan(const PageId& pageId,
              const TaskMode& taskMode,
              const Params& pageParams,
              const ImageTransformation& outputXform,
              const OutputGenerator& outputGenerator,
              const OutputPagePaths& pagePaths,
              const OutputImageParams& outputImageParams);
  ProcessPlan(const ProcessPlan&) = delete;
  ProcessPlan& operator=(const ProcessPlan&) = delete;
  ProcessPlan(ProcessPlan&&) = default;
  ProcessPlan& operator=(ProcessPlan&&) = delete;

  PageId page;
  TaskMode mode;
  Params params;              // Reloaded from Settings after a render (Task::reloadParamsAfterRender).
  ColorCommonOptions common;  // Snapshot of params at plan time; never reloaded.
  RenderParams renderParams;  // From params at plan time; never reloaded.
  ImageTransformation xform;  // The page transform scaled to the output DPI.
  OutputGenerator generator;
  OutputPagePaths paths;
  OutputFileSet exportedFiles;  // Built once: QFileInfo caches file metadata, later steps rely on that.
  QFileInfo automaskFile;
  QFileInfo specklesFile;
  OutputImageParams imageParams;  // A render updates distortion model, black on white and processing params.
  ZoneSet pictureZones;           // OutputGenerator::process may change it (automatic zones).
  ZoneSet fillZones;
  QString edgeSignature;
  QPolygonF contentRectPhys;
  int sourceDpmX = 0;
  int sourceDpmY = 0;
  bool needPictureEditor = false;
  bool needSpecklesImage = false;
  bool reusableSolidBase = false;
  bool reusablePaperBase = false;
  bool toneEligible = false;
  QString fillCachePrefix;    // SHA-256 of the output path: the file name prefix of every cache version.
  OutputFreshness freshness;  // Strict: no thumbnail preview tolerance.
};

/** The images process() carries from one step to the next. */
struct PageImages {
  QImage output;                    // loadExportedOutput, reuseSolidFillPreview, renderAndExport.
  imageproc::BinaryImage automask;  // loadExportedOutput; reset and filled by renderFull.
  imageproc::BinaryImage
      speckles;            // loadExportedOutput; reset and filled by renderFull; placeholder in writePageMasks.
  QImage neutralToneBase;  // loadNeutralToneBase; filled by renderFromPaperBase or renderFull.
  QImage capturedBase;     // Filled by renderFull.
  QImage reusableBase;     // loadReusablePaperBase; replaced by renderFromPaperBase.
};

/** Mask files written next to the output even in batch mode. */
struct ExportTargets {
  bool automask = false;
  bool speckles = false;
};

enum class RenderRoute { FromToneBase, FromPaperBase, Full };

ProcessPlan buildProcessPlan(Settings& settings,
                             const PageId& page,
                             const OutputFileNameGenerator& names,
                             const TaskMode& mode,
                             const Params& params,
                             const FilterData& data,
                             const QPolygonF& contentRectPhys);

// Cache paths. `current` is Settings::getParams at the moment of the call, not plan.params:
// the calls before and after a render see different settings, as they always did.
QString fillEditingBasePath(const ProcessPlan& plan, const Params& current);
QString paperBaseCachePath(const ProcessPlan& plan, const Params& current);
QString neutralToneCachePath(const ProcessPlan& plan, const Params& current);
Params neutralToneParams(Params params);
OutputImageParams neutralToneImageParams(const OutputImageParams& imageParams, const QString& edgeSignature);

// Decisions. Pure functions of the plan and the images found so far.
RenderRoute chooseRenderRoute(const ProcessPlan& plan, bool haveNeutralToneBase);
bool shouldLoadNeutralToneBase(const ProcessPlan& plan, bool needReprocess);
bool mayReuseSolidFillPreview(const ProcessPlan& plan, bool haveReusableBase);
bool needsFillZoneBase(const ProcessPlan& plan, bool haveCapturedBase);
ExportTargets exportTargets(const ProcessPlan& plan);
}  // namespace output
#endif
