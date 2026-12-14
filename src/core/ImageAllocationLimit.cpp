// SPDX-License-Identifier: GPL-3.0-or-later
#include "ImageAllocationLimit.h"

#include <QImageReader>
#include <QtGlobal>

namespace core {
void raiseImageAllocationLimit() {
  if (qEnvironmentVariableIsSet("QT_IMAGEIO_MAXALLOC")) {
    return;
  }
  QImageReader::setAllocationLimit(kImageAllocationLimitMb);
}
}  // namespace core
