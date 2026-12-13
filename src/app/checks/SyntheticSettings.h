// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_CHECKS_SYNTHETICSETTINGS_H_
#define SCANTAILOR_APP_CHECKS_SYNTHETICSETTINGS_H_

#include <QString>
#include <QStringList>
#include <functional>
#include <map>
#include <vector>
#include "SyntheticProject.h"
#include "filters/output/ColorParams.h"

class MainWindow;

using SyntheticRecipe = std::function<SyntheticRun(const QString& folder, const QStringList& extra)>;
using SyntheticStep = std::function<void()>;

// The Output settings that pages without stored settings get. The real book is in the color or grayscale mode
// with paper restoration at 300 dpi; generated pages would otherwise be black and white at 600 dpi, whose
// Output panel has other controls.
struct DefaultOutput {
  output::ColorMode colorMode = output::PAPER_GRAYSCALE;
  bool paperRestoration = true;  // only in the paper restoration mode
  QString backgroundTexture;     // a PNG that replaces the paper background; empty: no replacement
};

// A step that makes `output` the Output defaults of this process: a page takes them through the same default
// parameters a new project uses.
SyntheticStep defaultOutputStep(const DefaultOutput& output);

// A step that opens the project in a window, runs `edit` on it and saves it, so the stored settings come from
// STA's own classes and always match the current project revision.
SyntheticStep projectEditStep(const QString& projectFile, const std::function<void(MainWindow&)>& edit);

// Batch-processes every page of the open project through stage 1-6 and waits until the batch has ended.
// Output needs the page size that Margins (stage 5) settles.
void processThrough(MainWindow& window, int stage);

// What a project recipe does before its mode: the Output defaults, then a batch through `stage` (0: only store the
// default settings of every stage, which a batch does as its first act).
std::vector<SyntheticStep> standardPreparation(const QString& projectFile, const DefaultOutput& output, int stage);

// Adds the recipes whose project needs stored settings (fill zones, oblique angles, a project that was worked on).
void addStoredSettingsRecipes(std::map<QString, SyntheticRecipe>& recipes);

#endif  // SCANTAILOR_APP_CHECKS_SYNTHETICSETTINGS_H_
