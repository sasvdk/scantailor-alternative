// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>
#include <QString>
#include <functional>
namespace output {
// The two texture caches are bounded, so the batch memory estimate can count them once.
constexpr qint64 kPaperTextureSourceCacheBytes = qint64(256) << 20;
constexpr qint64 kPaperTextureFittedCacheBytes = qint64(64) << 20;

// A bounded, shared source cache avoids loading a full PSD for every batch worker.
QImage loadPaperTexture(const QString& path);
QString paperTextureSignature(const QString& path);
QImage blendPaperTexture(const QImage& page,
                         const QImage& background,
                         int opacity,
                         const std::function<void()>& cancel = {});
}  // namespace output
