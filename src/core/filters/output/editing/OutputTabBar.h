// Copyright (C) 2026  ScanTailor Alternative contributors
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_OUTPUT_OUTPUTTABBAR_H_
#define SCANTAILOR_OUTPUT_OUTPUTTABBAR_H_

#include <QString>
#include <QStringList>
#include <functional>
#include <vector>

class QHBoxLayout;
class QLabel;
class QToolButton;
class QWidget;

namespace output {
/**
 * The tool bar shown above an Output tab's view (Fill Zones, Dewarping).
 * Every such bar is built here, so they share one look: background, button
 * style, button groups and the hint line under the buttons.
 */
namespace tabbar {
struct Parts {
  QWidget* bar = nullptr;      // The whole bar; add it above the view.
  QHBoxLayout* row = nullptr;  // The button row (scrolls sideways when too narrow).
  QLabel* hint = nullptr;      // The hint line under the buttons.
};

/** Creates a bar. \p names are the object names of the bar, its button row, its scroll area and its hint. */
Parts create(QWidget* parent,
             const QString& barName,
             const QString& rowName,
             const QString& scrollName,
             const QString& hintName,
             const QString& hint);

/**
 * Call after adding (or re-adding) the buttons. Gives the bar its one fixed, compact height:
 * every control in the row gets the same height, computed from the font, never from the live
 * layout (which is transient while a bar is rebuilt). Every bar therefore has the same height.
 */
void finish(QWidget* bar);

/** A plain bar button. */
QToolButton* button(QWidget* parent, const QString& text, const QString& toolTip);

/** A caption in front of a control or group ("Mode", "View"). */
QLabel* caption(QWidget* parent, const QString& text);

/**
 * Exclusive buttons drawn as one segmented control. \p current is checked;
 * \p chosen gets the index of a button the user picks.
 */
QWidget* group(QWidget* parent,
               const QStringList& labels,
               const QStringList& toolTips,
               int current,
               const std::function<void(int)>& chosen,
               std::vector<QToolButton*>* buttons = nullptr);
}  // namespace tabbar
}  // namespace output

#endif  // SCANTAILOR_OUTPUT_OUTPUTTABBAR_H_
