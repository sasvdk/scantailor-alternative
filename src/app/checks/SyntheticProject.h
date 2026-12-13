// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_CHECKS_SYNTHETICPROJECT_H_
#define SCANTAILOR_APP_CHECKS_SYNTHETICPROJECT_H_

#include <QColor>
#include <QPoint>
#include <QString>
#include <QStringList>
#include <functional>
#include <map>
#include <vector>

// How one generated page differs from the plain ones.
struct SyntheticPage {
  bool jpeg = false;           // written as .jpg instead of .png
  double shearDegrees = 0;     // leans the block of bars, so the oblique finder has an angle to find
  std::vector<QPoint> specks;  // centers of isolated dark dots (5 px), in page pixels; keep them off the bars
  QColor paper = Qt::white;    // a yellowed page for the color modes
};

struct SyntheticProjectOptions {
  int pageCount = 12;
  QString baseName = "Synthetic";    // the project file name without extension
  QString namePattern = "sheet-%1";  // "page-%1" for the modes that look for page-NNN
  int firstNumber = 1;
  int digits = 2;                      // 3 for page-NNN
  bool varySizes = false;              // the bar count differs per page, so the size sorts have an order
  std::map<int, SyntheticPage> pages;  // keyed by page number (firstNumber ...)
};

// Pages named sheet-01 ... in Synthetic.ScanTailor.
SyntheticProjectOptions plainProject(int pageCount);

// Pages named page-001 ... in trs.ScanTailor, for the modes that look a page up by its number.
SyntheticProjectOptions numberedProject(int pageCount, int firstNumber = 1);

// Writes a project of `pageCount` generated pages (and its output folder) into `folder`. Returns the project file.
QString writeSyntheticProject(const QString& folder, int pageCount);
QString writeSyntheticProject(const QString& folder, const SyntheticProjectOptions& options);

// What a mode needs before it runs on a generated project.
struct SyntheticRun {
  QStringList arguments;  // the arguments after the flag, as a release check run would give them
  QString skipReason;     // not empty: the check cannot run on this machine (exit code 77, CTest "skipped")
  // Run in order before the mode starts: the Output defaults, then edits of the stored project (each opens it in
  // a window, changes settings through STA's own classes and saves it).
  std::vector<std::function<void()>> preparation;
};

// Writes what the mode `modeFlag` needs into `folder` and returns its arguments. `extra` are the arguments
// that follow the mode flag on the command line (a page name, for example). Throws for an unknown mode.
SyntheticRun prepareSyntheticRun(const QString& modeFlag, const QString& folder, const QStringList& extra);

// The modes that have a recipe, for the usage text.
QStringList syntheticModeFlags();

// `home_screen_checks --synthetic <mode flag> [extra]`: makes a temporary folder (kept when STA_KEEP_SYNTHETIC
// is set), prepares the mode and runs it through `runMode` with args = {program, flag, arguments...}.
// Returns the exit code of the mode, 77 when the recipe says the check cannot run here, 2 for an unknown mode.
int runSynthetic(const QStringList& args, const std::function<int(const QStringList&)>& runMode);

#endif  // SCANTAILOR_APP_CHECKS_SYNTHETICPROJECT_H_
