// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "FillColorProperty.h"

#include <QDomDocument>
#include <cmath>
#include <stdexcept>

#include "PropertyFactory.h"

namespace output {
const char FillColorProperty::m_propertyName[] = "FillColorProperty";

FillColorProperty::FillColorProperty(const QDomElement& el) : m_rgb(rgbFromString(el.attribute("color"))) {
  m_namedFillId = el.attribute("named-fill-id");
  m_outputRelative = el.attribute("output-relative") == "1";
  m_automaticTextureSource = el.attribute("automatic-texture-source") == "1";
  m_textureEnabled = el.attribute("fill-mode") == "texture";
  const auto grain = el.attribute("texture-grain-version", "0");
  if (grain != "0" && grain != "1")
    throw std::runtime_error("Unsupported texture grain version.");
  m_textureGrainOnly = grain == "1";
  m_textureSeed = el.attribute("texture-seed", "1").toUInt();
  bool featherOK = false;
  double feather = el.attribute("texture-feather-mm", "2.0").toDouble(&featherOK);
  if (featherOK && std::isfinite(feather))
    setTextureFeatherMM(feather);
  const auto sample = el.firstChildElement("texture-source");
  for (auto p = sample.firstChildElement("point"); !p.isNull(); p = p.nextSiblingElement("point")) {
    bool xok = false, yok = false;
    double x = p.attribute("x").toDouble(&xok), y = p.attribute("y").toDouble(&yok);
    if (!xok || !yok || !std::isfinite(x) || !std::isfinite(y)) {
      m_textureSource.clear();
      break;
    }
    m_textureSource << QPointF(x, y);
  }
  const auto pool = el.firstChildElement("texture-source-pool");
  if (!pool.isNull()) {
    if (pool.attribute("version") != "1")
      throw std::runtime_error("Unsupported texture source pool version.");
    for (auto region = pool.firstChildElement("source"); !region.isNull();
         region = region.nextSiblingElement("source")) {
      if (m_extraTextureSources.size() >= 5)
        throw std::runtime_error("Too many texture source regions.");
      QPolygonF polygon;
      for (auto p = region.firstChildElement("point"); !p.isNull(); p = p.nextSiblingElement("point")) {
        bool xo = false, yo = false;
        double x = p.attribute("x").toDouble(&xo), y = p.attribute("y").toDouble(&yo);
        if (!xo || !yo || !std::isfinite(x) || !std::isfinite(y))
          throw std::runtime_error("Invalid texture source region.");
        polygon << QPointF(x, y);
        if (polygon.size() > 4)
          throw std::runtime_error("Invalid texture source rectangle.");
      }
      if (polygon.size() != 4)
        throw std::runtime_error("Invalid texture source rectangle.");
      m_extraTextureSources.push_back(polygon);
    }
  }
}

void FillColorProperty::registerIn(PropertyFactory& factory) {
  factory.registerProperty(m_propertyName, &FillColorProperty::construct);
}

std::shared_ptr<Property> FillColorProperty::clone() const {
  return std::make_shared<FillColorProperty>(*this);
}

QDomElement FillColorProperty::toXml(QDomDocument& doc, const QString& name) const {
  QDomElement el(doc.createElement(name));
  el.setAttribute("type", m_propertyName);
  el.setAttribute("color", rgbToString(m_rgb));
  if (!m_namedFillId.isEmpty())
    el.setAttribute("named-fill-id", m_namedFillId);
  if (m_outputRelative)
    el.setAttribute("output-relative", 1);
  if (m_automaticTextureSource)
    el.setAttribute("automatic-texture-source", 1);
  if (m_textureEnabled) {
    if (m_textureGrainOnly)
      el.setAttribute("texture-grain-version", 1);
    el.setAttribute("fill-mode", "texture");
    el.setAttribute("texture-seed", m_textureSeed);
    el.setAttribute("texture-feather-mm", QString::number(m_textureFeatherMM, 'g', 17));
    auto source = doc.createElement("texture-source");
    for (const auto& point : m_textureSource) {
      auto p = doc.createElement("point");
      p.setAttribute("x", QString::number(point.x(), 'g', 17));
      p.setAttribute("y", QString::number(point.y(), 'g', 17));
      source.appendChild(p);
    }
    el.appendChild(source);
    if (!m_extraTextureSources.empty()) {
      auto pool = doc.createElement("texture-source-pool");
      pool.setAttribute("version", 1);
      for (const auto& polygon : m_extraTextureSources) {
        auto region = doc.createElement("source");
        for (auto point : polygon) {
          auto p = doc.createElement("point");
          p.setAttribute("x", QString::number(point.x(), 'g', 17));
          p.setAttribute("y", QString::number(point.y(), 'g', 17));
          region.appendChild(p);
        }
        pool.appendChild(region);
      }
      el.appendChild(pool);
    }
  }
  return el;
}

std::shared_ptr<Property> FillColorProperty::construct(const QDomElement& el) {
  return std::make_shared<FillColorProperty>(el);
}

QRgb FillColorProperty::rgbFromString(const QString& str) {
  return QColor(str).rgb();
}

QString FillColorProperty::rgbToString(QRgb rgb) {
  return QColor(rgb).name();
}

FillColorProperty::FillColorProperty(const QColor& color) : m_rgb(color.rgb()) {}

QColor FillColorProperty::color() const {
  return QColor(m_rgb);
}

void FillColorProperty::setColor(const QColor& color) {
  m_rgb = color.rgb();
  m_textureEnabled = false;
}
}  // namespace output