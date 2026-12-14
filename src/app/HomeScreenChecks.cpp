// SPDX-License-Identifier: GPL-3.0-or-later
// Checks that drive the real main window, one mode per process. Each mode is a flag with its
// arguments: tools/Release-Check.ps1 runs them on a copy of a real project, CTest runs the ones
// that need no outside files. The modes live in the area files of the checks folder; this file
// holds main() and the table of modes.
#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <iostream>
#include "Application.h"
#include "MainWindow.h"
#include "checks/ScenarioHarness.h"
#include "checks/ScenarioModes.h"
#include "checks/SyntheticProject.h"
#include "filters/output/restoration/MatBufferCache.h"

namespace {

std::vector<scenario::ScenarioMode> allModes() {
  std::vector<scenario::ScenarioMode> modes;
  scenario::registerProjectModes(modes);
  scenario::registerImportAndDialogModes(modes);
  scenario::registerNavigationModes(modes);
  scenario::registerFacingPagesModes(modes);
  scenario::registerStageModes(modes);
  scenario::registerDetectionModes(modes);
  scenario::registerOutputModes(modes);
  scenario::registerPreviewModes(modes);
  scenario::registerComicModes(modes);
  scenario::registerLookModes(modes);
  scenario::registerTextModes(modes);
  return modes;
}

// The mode that `args` asks for, or nullptr when the flag is unknown or the argument count is wrong.
const scenario::ScenarioMode* findMode(const std::vector<scenario::ScenarioMode>& modes, const QStringList& args) {
  const int argumentCount = args.size() - 2;
  for (const scenario::ScenarioMode& mode : modes) {
    if (args[1] == mode.flag && argumentCount >= mode.minArgs && argumentCount <= mode.maxArgs)
      return &mode;
  }
  return nullptr;
}

int printUsage(const std::vector<scenario::ScenarioMode>& modes, const QStringList& args) {
  std::cerr << "home_screen_checks: unknown mode or wrong number of arguments:";
  for (int i = 1; i < args.size(); ++i)
    std::cerr << ' ' << args[i].toStdString();
  std::cerr << std::endl << "usage: home_screen_checks [<mode> <arguments>]" << std::endl;
  std::cerr << "  (no arguments)  reopen cycles on a generated one-page project" << std::endl;
  for (const scenario::ScenarioMode& mode : modes)
    std::cerr << "  " << mode.flag << ' ' << mode.arguments << std::endl;
  std::cerr << "  --synthetic <mode flag> [<arguments>]  run a mode on a project generated for it" << std::endl;
  return 2;
}

// A one-page project made on the spot: the home screen and the recent-project reopen cycles.
int runDefaultMode(const QTemporaryDir& temp) {
  QDir().mkpath(temp.path() + "/out");
  QImage image(400, 600, QImage::Format_RGB32);
  image.fill(Qt::white);
  image.setDotsPerMeterX(11811);
  image.setDotsPerMeterY(11811);
  image.save(temp.path() + "/page.png");
  const QString path = temp.path() + "/Recent project & test.ScanTailor";
  QFile file(path);
  file.open(QIODevice::WriteOnly);
  file.write(
      "<project version=\"4\" outputDirectory=\"out\" layoutDirection=\"LTR\"><directories><directory id=\"1\" "
      "path=\".\"/></directories><files><file id=\"2\" dirId=\"1\" name=\"page.png\"/></files><images><image id=\"3\" "
      "fileId=\"2\" fileImage=\"0\" subPages=\"1\"><size width=\"400\" height=\"600\"/><dpi horizontal=\"300\" "
      "vertical=\"300\"/></image></images><pages><page id=\"4\" imageId=\"3\" "
      "subPage=\"single\"/></pages><filters/></project>");
  file.close();
  try {
    std::cerr << "construct window" << std::endl;
    MainWindow window;
    HomeScreenChecks::run(window, path);
    std::cout << "Home/recent-project reopen cycles passed" << std::endl;
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << std::endl;
    return 1;
  }
}

}  // namespace

int main(int argc, char** argv) {
  scenario::installCrashReporter();
  Application app(argc, argv);
  output::matcache::install();
  QTemporaryDir temp;
  scenario::setUpApplication(app, temp);
  const auto args = QCoreApplication::arguments();
  if (args.size() == 1)
    return runDefaultMode(temp);
  const std::vector<scenario::ScenarioMode> modes = allModes();
  if (args.size() >= 3 && args[1] == "--synthetic") {
    return runSynthetic(args, [&modes](const QStringList& modeArgs) {
      const scenario::ScenarioMode* mode = findMode(modes, modeArgs);
      return mode ? mode->run(modeArgs) : printUsage(modes, modeArgs);
    });
  }
  const scenario::ScenarioMode* mode = findMode(modes, args);
  if (!mode)
    return printUsage(modes, args);
  return mode->run(args);
}
