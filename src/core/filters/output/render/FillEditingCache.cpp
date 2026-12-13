// SPDX-License-Identifier: GPL-3.0-or-later
#include "FillEditingCache.h"
#include <QCryptographicHash>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include "ImageTransformation.h"
#include "PageId.h"
#include "ZoneSet.h"
#include "filters/output/FillColorProperty.h"
#include "filters/output/OutputImageParams.h"
#include "filters/output/Params.h"
#include "filters/output/RenderParams.h"
namespace output {
QString fillEditingCachePath(const QString& path,
                             const OutputImageParams& output,
                             const ZoneSet& pictures,
                             const ZoneSet& fills,
                             const Params& params,
                             const QFileInfo& source,
                             const PageId& page,
                             const ImageTransformation& transform,
                             const QPolygonF& content,
                             int dx,
                             int dy,
                             bool solid,
                             const QString& baseSignature) {
  QDomDocument doc;
  auto root = doc.createElement(solid ? "fill-edit-solid-base-v4" : "fill-edit-base-v3");
  doc.appendChild(root);
  root.appendChild(output.toXml(doc, "output"));
  root.appendChild(pictures.toXml(doc, "pictures"));
  if (!solid)
    root.appendChild(fills.toXml(doc, "fills"));
  root.appendChild(params.toXml(doc, "params"));
  if (solid) {
    auto outputNode = root.firstChildElement("output");
    outputNode.setAttribute("textureSignature", baseSignature);
    auto textures = root.elementsByTagName("paper-texture");
    while (!textures.isEmpty()) {
      auto node = textures.at(0);
      node.parentNode().removeChild(node);
    }
  }
  QByteArray data;
  QDataStream stream(&data, QIODevice::WriteOnly);
  stream.setVersion(QDataStream::Qt_6_0);
  stream << doc.toByteArray() << source.absoluteFilePath() << source.size() << source.lastModified().toMSecsSinceEpoch()
         << source.birthTime().toMSecsSinceEpoch() << page.imageId().page() << int(page.subPage())
         << transform.transform() << content << dx << dy;
  const auto prefix = QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha256).toHex();
  const auto signature = QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
  return QDir(QFileInfo(path).absolutePath())
      .filePath((solid ? "cache/paper-base/" : "cache/fill-edit/") + QString::fromLatin1(prefix) + "-"
                + QString::fromLatin1(signature) + ".tif");
}
bool reusableSolidFillBase(const Params& params, const ZoneSet& fills, const QSize& content, bool allowBackground) {
  const auto common = params.colorParams().colorCommonOptions();
  const RenderParams render(params.colorParams(), params.splittingOptions());
  if (content.isEmpty() || params.colorParams().colorMode() != PAPER_GRAYSCALE || !common.paperRestoration().enabled
      || (!allowBackground && common.paperTexture().enabled) || common.fillOffcutFromPaper() || render.splitOutput()
      || render.posterize() || params.dewarpingOptions().dewarpingMode() != OFF)
    return false;
  for (const auto& zone : fills)
    if (zone.properties().locateOrDefault<FillColorProperty>()->textureEnabled())
      return false;
  return true;
}
namespace {
QJsonObject fileStamp(const QString& path, const QSize& size) {
  QFileInfo info(path);
  QFile file(path);
  if (!info.exists() || info.size() < 16 || !file.open(QIODevice::ReadOnly))
    return {};
  auto head = file.read(4096);
  file.seek(qMax(qint64(0), info.size() - 4096));
  auto tail = file.read(4096);
  if (!(head.startsWith(QByteArray("II*\0", 4)) || head.startsWith(QByteArray("MM\0*", 4))))
    return {};
  return {
      {"schema", 1},
      {"size", double(info.size())},
      {"modified", QString::number(info.lastModified().toMSecsSinceEpoch())},
      {"born", QString::number(info.birthTime().toMSecsSinceEpoch())},
      {"width", size.width()},
      {"height", size.height()},
      {"edges_sha256", QString::fromLatin1(QCryptographicHash::hash(head + tail, QCryptographicHash::Sha256).toHex())}};
}
}  // namespace
bool validateFillEditingCache(const QString& path, const QSize& expected) {
  QFile stamp(path + ".json");
  if (!stamp.open(QIODevice::ReadOnly) || stamp.size() > 4096)
    return false;
  const auto saved = QJsonDocument::fromJson(stamp.readAll()).object();
  if (saved.isEmpty())
    return false;
  const auto current = fileStamp(path, expected);
  return !current.isEmpty() && current == saved;
}
void stampFillEditingCache(const QString& path, const QSize& size) {
  if (validateFillEditingCache(path, size))
    return;
  const auto data = fileStamp(path, size);
  if (data.isEmpty())
    return;
  QSaveFile file(path + ".json");
  if (file.open(QIODevice::WriteOnly)) {
    file.write(QJsonDocument(data).toJson(QJsonDocument::Compact));
    file.commit();
  }
}
}  // namespace output
