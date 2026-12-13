#include "ImageFileTypes.h"

namespace imagefiles {

const QStringList& scanExtensions() {
  static const QStringList extensions{"png", "tiff", "tif", "jpeg", "jpg", "psd"};
  return extensions;
}

bool isScanExtension(const QString& suffix) {
  return scanExtensions().contains(suffix.toLower());
}

QString scanNameFilter() {
  QStringList patterns;
  for (const QString& extension : scanExtensions()) {
    patterns << QStringLiteral("*.") + extension;
  }
  return patterns.join(QLatin1Char(' '));
}

}  // namespace imagefiles
