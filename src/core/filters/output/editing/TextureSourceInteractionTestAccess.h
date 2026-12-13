// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Included only by check programs. The one definition of output::TextureSourceInteraction::TestAccess.
// The mouse events go through the public InteractionHandler::mousePressEvent, mouseMoveEvent and
// mouseReleaseEvent, as production does.

#include "TextureSourceInteraction.h"

namespace output {

class TextureSourceInteraction::TestAccess {
 public:
  static void finish(TextureSourceInteraction& interaction) { interaction.finish(); }
};

}  // namespace output
