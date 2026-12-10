// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "Params.h"

#include "XmlMarshaller.h"
#include "XmlUnmarshaller.h"

#include <algorithm>

namespace select_content {
Params::Params(const Dependencies& deps)
    : m_deps(deps), m_contentDetectionMode(MODE_AUTO), m_pageDetectionMode(MODE_DISABLED), m_fineTuneCorners(false) {}

Params::Params(const QRectF& contentRect,
               const QSizeF& contentSizeMm,
               const QRectF& pageRect,
               const Dependencies& deps,
               const AutoManualMode contentDetectionMode,
               const AutoManualMode pageDetectionMode,
               const bool fineTuneCorners)
    : m_contentRect(contentRect),
      m_pageRect(pageRect),
      m_contentSizeMM(contentSizeMm),
      m_deps(deps),
      m_contentDetectionMode(contentDetectionMode),
      m_pageDetectionMode(pageDetectionMode),
      m_fineTuneCorners(fineTuneCorners) {}

Params::Params(const QDomElement& filterEl)
    : m_contentRect(XmlUnmarshaller::rectF(filterEl.namedItem("content-rect").toElement())),
      m_pageRect(XmlUnmarshaller::rectF(filterEl.namedItem("page-rect").toElement())),
      m_contentSizeMM(XmlUnmarshaller::sizeF(filterEl.namedItem("content-size-mm").toElement())),
      m_deps(filterEl.namedItem("dependencies").toElement()),
      m_contentDetectionMode(stringToAutoManualMode(filterEl.attribute("contentDetectionMode"))),
      m_pageDetectionMode(stringToAutoManualMode(filterEl.attribute("pageDetectionMode"))),
      m_fineTuneCorners(filterEl.attribute("fineTuneCorners") == "1") {
  const QDomElement trimEl(filterEl.namedItem("trim-mm").toElement());
  if (!trimEl.isNull()) {
    m_trimMm = Margins(trimEl);
    m_untrimmedContentRect = XmlUnmarshaller::rectF(filterEl.namedItem("untrimmed-content-rect").toElement());
    if (!hasTrim()) {
      clearTrim();
    }
  }
}

Params::~Params() = default;

bool Params::hasTrim() const {
  return m_trimMm.left() != 0 || m_trimMm.top() != 0 || m_trimMm.right() != 0 || m_trimMm.bottom() != 0;
}

void Params::setTrim(const Margins& trimMm, const QRectF& untrimmedContentRect) {
  m_trimMm = trimMm;
  m_untrimmedContentRect = untrimmedContentRect;
  if (!hasTrim()) {
    clearTrim();
  }
}

void Params::clearTrim() {
  m_trimMm = Margins();
  m_untrimmedContentRect = QRectF();
}

QSizeF Params::pxPerMm(const QRectF& rectPx, const QSizeF& sizeMm) {
  if (rectPx.isEmpty() || sizeMm.width() <= 0 || sizeMm.height() <= 0) {
    return QSizeF();
  }
  return QSizeF(rectPx.width() / sizeMm.width(), rectPx.height() / sizeMm.height());
}

QRectF Params::trimmedRect(const QRectF& base, const Margins& trimMm, const QSizeF& pxPerMm, const QRectF& limits) {
  if (base.isEmpty() || pxPerMm.isEmpty()) {
    return base;
  }
  QRectF r(base.left() + trimMm.left() * pxPerMm.width(), base.top() + trimMm.top() * pxPerMm.height(),
           0, 0);
  r.setRight(base.right() - trimMm.right() * pxPerMm.width());
  r.setBottom(base.bottom() - trimMm.bottom() * pxPerMm.height());
  if (limits.isValid()) {
    r = QRectF(QPointF(std::max(r.left(), limits.left()), std::max(r.top(), limits.top())),
               QPointF(std::min(r.right(), limits.right()), std::min(r.bottom(), limits.bottom())));
  }
  // Too much trim: keep a 10 px box at the middle of what is left.
  const double minSize = 10.0;
  if (r.width() < minSize) {
    const double cx = r.width() > 0 ? r.center().x() : (r.left() + r.right()) / 2;
    r.setLeft(cx - minSize / 2);
    r.setWidth(minSize);
  }
  if (r.height() < minSize) {
    const double cy = r.height() > 0 ? r.center().y() : (r.top() + r.bottom()) / 2;
    r.setTop(cy - minSize / 2);
    r.setHeight(minSize);
  }
  return r;
}

QDomElement Params::toXml(QDomDocument& doc, const QString& name) const {
  XmlMarshaller marshaller(doc);

  QDomElement el(doc.createElement(name));
  el.setAttribute("contentDetectionMode", autoManualModeToString(m_contentDetectionMode));
  el.setAttribute("pageDetectionMode", autoManualModeToString(m_pageDetectionMode));
  el.setAttribute("fineTuneCorners", m_fineTuneCorners ? "1" : "0");
  el.appendChild(marshaller.rectF(m_contentRect, "content-rect"));
  el.appendChild(marshaller.rectF(m_pageRect, "page-rect"));
  el.appendChild(marshaller.sizeF(m_contentSizeMM, "content-size-mm"));
  el.appendChild(m_deps.toXml(doc, "dependencies"));
  if (hasTrim()) {
    el.appendChild(m_trimMm.toXml(doc, "trim-mm"));
    el.appendChild(marshaller.rectF(m_untrimmedContentRect, "untrimmed-content-rect"));
  }
  return el;
}
}  // namespace select_content
