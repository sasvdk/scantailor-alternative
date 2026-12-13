// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_PAGEFAILURE_H_
#define SCANTAILOR_CORE_PAGEFAILURE_H_

#include <QString>

// Why a page could not be processed. The kinds are the ones the user can act on differently:
// Project info offers a different fix for each.
enum class PageFailureReason {
  None,
  ScanMissing,             // the scan cannot be loaded or is gone
  PaperBackgroundMissing,  // the required paper background image is not set or cannot be read
  TextureFill,             // a texture fill zone could not be filled
  WriteFailed,             // an output file could not be written
  Unexpected,              // any other exception
};

struct PageFailure {
  PageFailureReason reason = PageFailureReason::None;
  QString detail;  // the file involved, when there is one

  bool failed() const { return reason != PageFailureReason::None; }
};

#endif
