// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_OUTPUT_FILLCOLORPROPERTY_H_
#define SCANTAILOR_OUTPUT_FILLCOLORPROPERTY_H_

#include <QColor>
#include <QString>
#include <QPolygonF>
#include <algorithm>
#include <Qt>
#include <memory>
#include <vector>

#include "Property.h"

class PropertyFactory;
class QDomDocument;
class QDomElement;
class QString;

namespace output {
class FillColorProperty : public Property {
 public:
  explicit FillColorProperty(const QColor& color = Qt::white);

  explicit FillColorProperty(const QDomElement& el);

  static void registerIn(PropertyFactory& factory);

  std::shared_ptr<Property> clone() const override;

  QDomElement toXml(QDomDocument& doc, const QString& name) const override;

  QColor color() const;

  void setColor(const QColor& color);
  const QString& namedFillId() const { return m_namedFillId; }
  void setNamedFillId(const QString& id) { m_namedFillId = id; }
  bool outputRelative() const { return m_outputRelative; }
  void setOutputRelative(bool value) { m_outputRelative = value; }
  bool automaticTextureSource() const { return m_automaticTextureSource; }
  void setAutomaticTextureSource(bool value) { m_automaticTextureSource = value; }
  bool textureEnabled() const { return m_textureEnabled; }
  const QPolygonF& textureSource() const { return m_textureSource; }
  quint32 textureSeed() const { return m_textureSeed; }
  void setTextureSource(const QPolygonF& source) {
    m_textureSource = source;
    m_extraTextureSources.clear();
    m_textureGrainOnly = false;
    m_textureEnabled = true;
  }
  const std::vector<QPolygonF>& extraTextureSources() const { return m_extraTextureSources; }
  std::vector<QPolygonF> textureSources() const {
    auto all = m_extraTextureSources;
    all.insert(all.begin(), m_textureSource);
    return all;
  }
  void setTextureSources(const std::vector<QPolygonF>& sources) {
    if (sources.empty())
      return;
    setTextureSource(sources.front());
    m_extraTextureSources.assign(sources.begin() + 1, sources.begin() + std::min(size_t(6), sources.size()));
  }
  bool textureGrainOnly() const { return m_textureGrainOnly; }
  void setTextureGrainOnly(bool value) { m_textureGrainOnly = value; }
  void setTextureEnabled(bool enabled) { m_textureEnabled = enabled; }
  void regenerateTexture() { ++m_textureSeed; }
  double textureFeatherMM() const { return m_textureFeatherMM; }
  void setTextureFeatherMM(double mm) { m_textureFeatherMM = std::clamp(mm, 0.0, 20.0); }


 private:
  static std::shared_ptr<Property> construct(const QDomElement& el);

  static QRgb rgbFromString(const QString& str);

  static QString rgbToString(QRgb rgb);


  static const char m_propertyName[];
  QRgb m_rgb;
  QString m_namedFillId;
  bool m_outputRelative = false, m_automaticTextureSource = false;
  bool m_textureEnabled = false, m_textureGrainOnly = false;
  QPolygonF m_textureSource;
  std::vector<QPolygonF> m_extraTextureSources;
  quint32 m_textureSeed = 1;
  double m_textureFeatherMM = 2.0;
};
}  // namespace output
#endif  // ifndef SCANTAILOR_OUTPUT_FILLCOLORPROPERTY_H_
