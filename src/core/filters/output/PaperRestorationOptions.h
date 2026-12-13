// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QDomDocument>
#include <QDomElement>
#include <algorithm>
#include <cmath>

namespace output {
// Schema version participates in output-cache comparisons. Missing elements in
// existing projects disable restoration; future unknown versions fail closed.
struct PaperRestorationOptions {
  bool enabled = false;
  bool interior = true;
  int margins = 1;  // 0 off, 1 preserve uncertain marks, 2 clear detected margins.
  double tolerance = 20.;
  int tone = 0;          // Signed, repeatable Levels steps; zero restores the original conversion.
  int whitePoint = 255;  // Levels input white point; gamma 1, black point 0.
  static constexpr int version = 1;
  PaperRestorationOptions() = default;
  explicit PaperRestorationOptions(const QDomElement& el) {
    if (el.isNull() || el.attribute("version").toInt() != version)
      return;
    enabled = el.attribute("enabled") == "1";
    interior = el.attribute("interior", "1") == "1";
    bool ok = false;
    int mode = el.attribute("margins", "1").toInt(&ok);
    margins = ok && mode >= 0 && mode <= 2 ? mode : 1;
    double value = el.attribute("tolerance", "20").toDouble(&ok);
    tolerance = ok && std::isfinite(value) && value >= 0 && value <= 40 ? value : 20.;
    int white = el.attribute("whitePoint", "255").toInt(&ok);
    whitePoint = ok && white >= 1 && white <= 255 ? white : 255;
    tone = std::clamp(el.attribute("tone", "0").toInt(), -10, 10);
  }
  QDomElement toXml(QDomDocument& doc) const {
    auto el = doc.createElement("paper-restoration");
    el.setAttribute("version", version);
    el.setAttribute("enabled", enabled ? "1" : "0");
    el.setAttribute("interior", interior ? "1" : "0");
    el.setAttribute("margins", margins);
    el.setAttribute("tolerance", tolerance);
    el.setAttribute("tone", tone);
    if (whitePoint != 255)
      el.setAttribute("whitePoint", whitePoint);
    return el;
  }
  bool operator==(const PaperRestorationOptions& o) const {
    return enabled == o.enabled && interior == o.interior && margins == o.margins && tolerance == o.tolerance
           && tone == o.tone && whitePoint == o.whitePoint;
  }
};
}  // namespace output
