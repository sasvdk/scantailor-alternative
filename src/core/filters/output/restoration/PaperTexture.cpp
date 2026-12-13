// SPDX-License-Identifier: GPL-3.0-or-later
#include "PaperTexture.h"
#include "ImageLoader.h"
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QMutex>
#include <QCache>
#include <algorithm>
#include <stdexcept>

namespace output {
namespace {
void check(bool ok) {
  if (!ok)
    throw std::runtime_error(
        "Unsupported or damaged paper background. Use an 8-bit RGB/grayscale TIFF, PNG, JPEG, or flattened PSD "
        "(raw/RLE).");
}

}  // namespace
QString paperTextureSignature(const QString& path) {
  if (path.isEmpty())
    return {};
  QFileInfo fi(path);
  return QStringLiteral("fills-before-background-v2|") + fi.absoluteFilePath() + "|" + QString::number(fi.size()) + "|"
         + QString::number(fi.lastModified().toMSecsSinceEpoch());
}
QImage loadPaperTexture(const QString& path) {
  static QMutex mutex;
  static QCache<QString, QImage> cache(int(kPaperTextureSourceCacheBytes / 1024));  // Costs are in KiB.
  QMutexLocker lock(&mutex);
  QString key = paperTextureSignature(path);
  if (auto* image = cache.object(key))
    return *image;
  QImage img = ImageLoader::load(path);
  check(!img.isNull());
  if (img.hasAlphaChannel()) {
    auto alpha = img.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < alpha.height(); ++y) {
      auto* row = reinterpret_cast<const QRgb*>(alpha.constScanLine(y));
      for (int x = 0; x < alpha.width(); ++x)
        check(qAlpha(row[x]) == 255);
    }
  }
  img = img.convertToFormat(QImage::Format_RGB32);
  // Reject transparent backgrounds rather than silently introduce black edges.
  auto* saved = new QImage(img);
  cache.insert(key, saved, int((img.sizeInBytes() + 1023) / 1024));
  return img;
}
namespace {
QImage fittedPaperTexture(const QImage& background, const QSize& size) {
  // Share only immutable fitted backgrounds. Do the expensive resize outside
  // the lock so unrelated pages can keep rendering in parallel.
  static QMutex mutex;
  static QCache<QString, QImage> cache(int(kPaperTextureFittedCacheBytes / 1024));  // Costs are in KiB.
  const QString key = QString::number(background.cacheKey()) + ":" + QString::number(size.width()) + "x"
                      + QString::number(size.height());
  {
    QMutexLocker lock(&mutex);
    if (auto* hit = cache.object(key))
      return *hit;
  }
  QImage scaled = background.scaled(size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)
                      .convertToFormat(QImage::Format_RGB32);
  const qint64 cost = (scaled.sizeInBytes() + 1023) / 1024;
  if (cost <= 64 * 1024) {
    QMutexLocker lock(&mutex);
    cache.insert(key, new QImage(scaled), int(cost));
  }
  return scaled;
}
bool linearGray(const QImage& image) {
  if (image.format() == QImage::Format_Grayscale8)
    return true;
  if (image.format() != QImage::Format_Indexed8 || image.colorCount() != 256)
    return false;
  const auto colors = image.colorTable();
  for (int i = 0; i < 256; ++i)
    if (colors[i] != qRgb(i, i, i))
      return false;
  return true;
}
}  // namespace
QImage blendPaperTexture(const QImage& page,
                         const QImage& background,
                         int opacity,
                         const std::function<void()>& cancel) {
  check(!page.isNull() && !background.isNull());
  QImage bg = fittedPaperTexture(background, page.size());
  const bool gray = linearGray(page);
  QImage ink = gray ? page : page.convertToFormat(QImage::Format_RGB32), out(page.size(), QImage::Format_RGB32);
  if (out.isNull())
    throw std::bad_alloc();
  int ox = (bg.width() - page.width()) / 2, oy = (bg.height() - page.height()) / 2;
  int a = std::clamp(opacity, 0, 100);
  for (int y = 0; y < out.height(); ++y) {
    if (y % 128 == 0 && cancel)
      cancel();
    auto* d = reinterpret_cast<QRgb*>(out.scanLine(y));
    const auto* bytes = ink.constScanLine(y);
    const auto* p = reinterpret_cast<const QRgb*>(bytes);
    auto* b = reinterpret_cast<const QRgb*>(bg.constScanLine(y + oy)) + ox;
    for (int x = 0; x < out.width(); ++x) {
      // Darker Color compares the whole pixel, unlike channel-wise Darken.
      const QRgb pixel = gray ? qRgb(bytes[x], bytes[x], bytes[x]) : p[x];
      if (qRed(pixel) + qGreen(pixel) + qBlue(pixel) >= qRed(b[x]) + qGreen(b[x]) + qBlue(b[x])) {
        // Paper already wins Darker Color; blending it with itself is identity.
        d[x] = b[x];
        continue;
      }
      const QRgb top = pixel;
      d[x] = qRgb((a * qRed(top) + (100 - a) * qRed(b[x]) + 50) / 100,
                  (a * qGreen(top) + (100 - a) * qGreen(b[x]) + 50) / 100,
                  (a * qBlue(top) + (100 - a) * qBlue(b[x]) + 50) / 100);
    }
  }
  out.setDotsPerMeterX(page.dotsPerMeterX());
  out.setDotsPerMeterY(page.dotsPerMeterY());
  // Textured output is always RGB, including neutral backgrounds.
  return out;
}
}  // namespace output
