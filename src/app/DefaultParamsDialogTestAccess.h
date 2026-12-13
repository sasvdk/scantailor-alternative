// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_DEFAULTPARAMSDIALOGTESTACCESS_H_
#define SCANTAILOR_APP_DEFAULTPARAMSDIALOGTESTACCESS_H_

// Included only by check programs. The one definition of DefaultParamsDialog::TestAccess.
// The widgets of the dialog's Ui base have object names: use scenario::child<T>(dialog, "colorModeSelector").
// m_toneSpin is named grayscaleTone and m_whitePointSpin grayscaleWhitePoint. m_textureWidget has no name,
// so it has an accessor here.

#include <memory>

#include "DefaultParamsDialog.h"
#include "filters/output/PaperTextureWidget.h"

class DefaultParamsDialog::TestAccess {
 public:
  static void loadParams(DefaultParamsDialog& dialog, const DefaultParams& params) { dialog.loadParams(params); }
  static std::unique_ptr<DefaultParams> buildParams(DefaultParamsDialog& dialog) { return dialog.buildParams(); }
  static void commitChanges(DefaultParamsDialog& dialog) { dialog.commitChanges(); }
  static void widenToAvoidHorizontalScrolling(DefaultParamsDialog& dialog, int maxWidth) {
    dialog.widenToAvoidHorizontalScrolling(maxWidth);
  }
  static output::PaperTextureWidget& textureWidget(DefaultParamsDialog& dialog) { return *dialog.m_textureWidget; }
};

#endif  // SCANTAILOR_APP_DEFAULTPARAMSDIALOGTESTACCESS_H_
