// SPDX-License-Identifier: GPL-3.0-or-later
#include "OutputFreshness.h"

#include "FillZoneComparator.h"
#include "PictureZoneComparator.h"

namespace output {
namespace {
bool fileMatches(const OutputFileParams& stored, const QFileInfo& file) {
  return stored.matches(OutputFileParams(file));
}

bool imageParamsStale(const OutputParams& stored, const OutputFreshnessRequest& request) {
  const OutputImageParams& storedParams = stored.outputImageParams();
  if (storedParams.matches(request.imageParams)) {
    return false;
  }
  return !(request.toleratePreviewTone && storedParams.matchesExceptGrayscaleTone(request.imageParams));
}

bool fillZonesStale(const OutputParams& stored, const OutputFreshnessRequest& request) {
  return !FillZoneComparator::equal(stored.fillZones(), request.fillZones) && !request.toleratePreviewFills;
}

bool outputFilesStale(const OutputParams& stored, const OutputFreshnessRequest& request) {
  const OutputFileSet& files = request.files;
  // The main file is written in split mode too, and thumbnails, Preview and the comic export read it.
  if (!files.output.exists() || !fileMatches(stored.outputFileParams(), files.output)) {
    return true;
  }
  if (!request.renderParams.splitOutput()) {
    return false;
  }
  if (!files.foreground.exists() || !files.background.exists()) {
    return true;
  }
  if (!fileMatches(stored.foregroundFileParams(), files.foreground)
      || !fileMatches(stored.backgroundFileParams(), files.background)) {
    return true;
  }
  if (request.renderParams.originalBackground()) {
    return !files.originalBackground.exists()
           || !fileMatches(stored.originalBackgroundFileParams(), files.originalBackground);
  }
  return false;
}

bool automaskStale(const OutputParams& stored, const QFileInfo& automask) {
  return !automask.exists() || !fileMatches(stored.automaskFileParams(), automask);
}

bool specklesStale(const OutputParams& stored, const QFileInfo& speckles) {
  return !speckles.exists() || !fileMatches(stored.specklesFileParams(), speckles);
}
}  // namespace

OutputFreshness checkOutputFreshness(const OutputParams* stored, const OutputFreshnessRequest& request) {
  OutputFreshness result;
  if (!stored) {
    return result;
  }
  result.sourceUnchanged = fileMatches(stored->sourceFileParams(), request.files.source);

  // The order decides which reason is reported, so keep it stable.
  if (imageParamsStale(*stored, request)) {
    result.reason = OutputStaleReason::ImageParams;
  } else if (!PictureZoneComparator::equal(stored->pictureZones(), request.pictureZones)) {
    result.reason = OutputStaleReason::PictureZones;
  } else if (fillZonesStale(*stored, request)) {
    result.reason = OutputStaleReason::FillZones;
  } else if (!result.sourceUnchanged) {
    result.reason = OutputStaleReason::SourceFile;
  } else if (outputFilesStale(*stored, request)) {
    result.reason = OutputStaleReason::OutputFile;
  } else if (request.automask && automaskStale(*stored, *request.automask)) {
    result.reason = OutputStaleReason::AutomaskFile;
  } else if (request.speckles && specklesStale(*stored, *request.speckles)) {
    result.reason = OutputStaleReason::SpecklesFile;
  } else {
    result.reason = OutputStaleReason::None;
  }
  return result;
}
}  // namespace output
