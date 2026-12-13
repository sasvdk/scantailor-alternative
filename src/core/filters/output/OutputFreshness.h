// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_OUTPUT_OUTPUTFRESHNESS_H_
#define SCANTAILOR_OUTPUT_OUTPUTFRESHNESS_H_

#include <QFileInfo>

#include "OutputImageParams.h"
#include "OutputParams.h"
#include "RenderParams.h"
#include "ZoneSet.h"

namespace output {
/** The exported files of one page. */
struct OutputFileSet {
  QFileInfo source;
  QFileInfo output;
  QFileInfo foreground;
  QFileInfo background;
  QFileInfo originalBackground;
};

enum class OutputStaleReason {
  None,
  NoStoredParams,
  ImageParams,
  PictureZones,
  FillZones,
  SourceFile,
  OutputFile,
  AutomaskFile,
  SpecklesFile
};

/**
 * Everything that decides whether the stored output of a page is still current.
 *
 * The two tolerances exist only for thumbnails: a thumbnail may show a preview
 * (a gray tone change or a fill edit) that has not been exported yet, and it
 * must not turn into an "incomplete" placeholder while the preview is showing.
 * Export readiness and page processing leave both false and stay strict.
 */
struct OutputFreshnessRequest {
  const OutputImageParams& imageParams;
  const ZoneSet& pictureZones;
  const ZoneSet& fillZones;
  const RenderParams& renderParams;
  const OutputFileSet& files;
  bool toleratePreviewTone = false;
  bool toleratePreviewFills = false;
  const QFileInfo* automask = nullptr;  // Checked only when set (picture-zone tab).
  const QFileInfo* speckles = nullptr;  // Checked only when set (despeckle tab).
};

struct OutputFreshness {
  OutputStaleReason reason = OutputStaleReason::NoStoredParams;
  bool sourceUnchanged = false;  // False when nothing is stored.

  bool current() const { return reason == OutputStaleReason::None; }
};

/** The single "is the stored output still current" decision for Task and CacheDrivenTask. */
OutputFreshness checkOutputFreshness(const OutputParams* stored, const OutputFreshnessRequest& request);
}  // namespace output
#endif  // ifndef SCANTAILOR_OUTPUT_OUTPUTFRESHNESS_H_
