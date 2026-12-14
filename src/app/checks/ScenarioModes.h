// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_CHECKS_SCENARIOMODES_H_
#define SCANTAILOR_APP_CHECKS_SCENARIOMODES_H_

#include <QStringList>
#include <functional>
#include <limits>
#include <vector>

class MainWindow;

namespace scenario {

constexpr int kAnyCount = std::numeric_limits<int>::max();

// One command-line mode of home_screen_checks. The flag and the argument counts are part of the
// interface used by tools/Release-Check.ps1 and CTest: change them only together with both.
struct ScenarioMode {
  const char* flag;       // "--hotkeys-project"
  int minArgs;            // arguments after the flag
  int maxArgs;            // kAnyCount when the list has no end
  const char* arguments;  // the arguments as the usage text shows them
  // `args` is the whole command line: args[0] is the program, args[1] the flag, args[2] the first argument.
  // Returns the process exit code.
  std::function<int(const QStringList& args)> run;
};

// Runs `body` and turns an exception into its what() on stderr and exit code 1, as every mode does.
int runGuarded(const std::function<void()>& body);

// runGuarded with a new main window for `body`.
int runWithWindow(const std::function<void(MainWindow&)>& body);

// A mode that takes one project file and runs `check` on a new window.
ScenarioMode windowMode(const char* flag, void (*check)(MainWindow&, const QString& project));

// A mode that takes one path and runs `check` without a window.
ScenarioMode pathMode(const char* flag, void (*check)(const QString& path), const char* arguments = "<project>");

void registerProjectModes(std::vector<ScenarioMode>& modes);
void registerImportAndDialogModes(std::vector<ScenarioMode>& modes);
void registerNavigationModes(std::vector<ScenarioMode>& modes);
void registerFacingPagesModes(std::vector<ScenarioMode>& modes);
void registerStageModes(std::vector<ScenarioMode>& modes);
void registerDetectionModes(std::vector<ScenarioMode>& modes);
void registerOutputModes(std::vector<ScenarioMode>& modes);
void registerPreviewModes(std::vector<ScenarioMode>& modes);
void registerComicModes(std::vector<ScenarioMode>& modes);
void registerLookModes(std::vector<ScenarioMode>& modes);
void registerTextModes(std::vector<ScenarioMode>& modes);

}  // namespace scenario

#endif  // SCANTAILOR_APP_CHECKS_SCENARIOMODES_H_
