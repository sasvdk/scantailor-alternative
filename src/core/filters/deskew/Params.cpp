// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.
// Split Params: Zvezdochiot; dev branch implements as requested (see Params.h).

#include "Params.h"

#include <foundation/Utils.h>

#include <QDomDocument>

using namespace foundation;

namespace deskew {
namespace {

AutoManualMode obliqueModeFromXml(const QDomElement& deskewEl) {
  if (deskewEl.hasAttribute("oblique-mode")) {
    return deskewEl.attribute("oblique-mode") == "manual" ? MODE_MANUAL : MODE_AUTO;
  }
  if (deskewEl.hasAttribute("autoOblique")) {
    return deskewEl.attribute("autoOblique", "1") != "0" ? MODE_AUTO : MODE_MANUAL;
  }
  if (!deskewEl.hasAttribute("oblique")) {
    // Saved before oblique correction existed (ScanTailor Advanced). The page was processed
    // without a shear; automatic oblique here would shear it the next time Deskew measures
    // the page, and every later stage with it. The user can still switch it on.
    return MODE_MANUAL;
  }
  return deskewEl.attribute("mode") == "manual" ? MODE_MANUAL : MODE_AUTO;
}

QPolygonF frameFromXml(const QDomElement& deskewEl) {
  const QDomElement el(deskewEl.namedItem("frame").toElement());
  QPolygonF frame;
  if (el.isNull()) {
    return frame;
  }
  for (int i = 0; i < 3; ++i) {
    bool okX = false, okY = false;
    const double x = el.attribute(QString("x%1").arg(i)).toDouble(&okX);
    const double y = el.attribute(QString("y%1").arg(i)).toDouble(&okY);
    if (!okX || !okY) {
      return QPolygonF();
    }
    frame << QPointF(x, y);
  }
  return frame;
}

}  // namespace

Params::Params(const double deskewAngleDeg, const Dependencies& deps, const AutoManualMode deskewMode)
    : m_rotation{deskewAngleDeg, deskewMode}, m_oblique{0.0, MODE_AUTO}, m_deps(deps) {}

Params::Params(const double deskewAngleDeg,
               const double obliqueDeg,
               const Dependencies& deps,
               const AutoManualMode deskewMode,
               const AutoManualMode obliqueMode)
    : m_rotation{deskewAngleDeg, deskewMode}, m_oblique{obliqueDeg, obliqueMode}, m_deps(deps) {}

Params::Params(const double deskewAngleDeg,
               const double obliqueDeg,
               const Dependencies& deps,
               const AutoManualMode mode)
    : m_rotation{deskewAngleDeg, mode}, m_oblique{obliqueDeg, mode}, m_deps(deps) {}

Params::Params(const QDomElement& deskewEl)
    : m_rotation{deskewEl.attribute("angle").toDouble(),
                 deskewEl.attribute("mode") == "manual" ? MODE_MANUAL : MODE_AUTO},
      m_oblique{deskewEl.attribute("oblique").toDouble(), obliqueModeFromXml(deskewEl)},
      m_deps(deskewEl.namedItem("dependencies").toElement()),
      m_frame(frameFromXml(deskewEl)) {}

Params::~Params() = default;

QDomElement Params::toXml(QDomDocument& doc, const QString& name) const {
  QDomElement el(doc.createElement(name));
  el.setAttribute("mode", m_rotation.mode == MODE_AUTO ? "auto" : "manual");
  el.setAttribute("angle", Utils::doubleToString(m_rotation.angle));
  el.setAttribute("oblique", Utils::doubleToString(m_oblique.obliqueAngle));
  el.setAttribute("oblique-mode", m_oblique.mode == MODE_AUTO ? "auto" : "manual");
  el.appendChild(m_deps.toXml(doc, "dependencies"));
  if (m_frame.size() == 3) {
    QDomElement frameEl(doc.createElement("frame"));
    for (int i = 0; i < 3; ++i) {
      frameEl.setAttribute(QString("x%1").arg(i), Utils::doubleToString(m_frame[i].x()));
      frameEl.setAttribute(QString("y%1").arg(i), Utils::doubleToString(m_frame[i].y()));
    }
    el.appendChild(frameEl);
  }
  return el;
}
}  // namespace deskew