// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QDomDocument>
#include <QString>
namespace output {
struct PaperTextureOptions {
  bool enabled = false, twoBackgrounds = false, skip = false;
  QString first, second;
  int opacity = 89;
  PaperTextureOptions() = default;
  explicit PaperTextureOptions(const QDomElement& el) {
    if (el.attribute("version") != "1")
      return;
    enabled = el.attribute("enabled") == "1";
    twoBackgrounds = el.attribute("two") == "1";
    skip = el.attribute("skip") == "1";
    first = el.attribute("first");
    second = el.attribute("second");
    bool ok;
    int n = el.attribute("opacity", "89").toInt(&ok);
    opacity = ok && n >= 0 && n <= 100 ? n : 89;
  }
  QDomElement toXml(QDomDocument& doc) const {
    auto el = doc.createElement("paper-texture");
    el.setAttribute("version", 1);
    el.setAttribute("enabled", enabled ? 1 : 0);
    el.setAttribute("two", twoBackgrounds ? 1 : 0);
    el.setAttribute("skip", skip ? 1 : 0);
    el.setAttribute("first", first);
    el.setAttribute("second", second);
    el.setAttribute("opacity", opacity);
    return el;
  }
  bool operator==(const PaperTextureOptions& o) const {
    return enabled == o.enabled && twoBackgrounds == o.twoBackgrounds && skip == o.skip && first == o.first
           && second == o.second && opacity == o.opacity;
  }
};
}  // namespace output
