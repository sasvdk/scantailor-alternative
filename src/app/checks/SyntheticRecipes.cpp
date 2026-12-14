// SPDX-License-Identifier: GPL-3.0-or-later
// The recipe of each scenario mode on a generated project: what to write and which arguments the mode gets
// (the same ones tools/Release-Check.ps1 gives it on a real project). Recipes that store settings in the
// project are in SyntheticSettings.cpp.
#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <functional>
#include <iostream>
#include <map>
#include <stdexcept>
#include "SyntheticProject.h"
#include "SyntheticSettings.h"

namespace {

// A skipped check ends with this exit code; CTest reports the entry as skipped (SKIP_RETURN_CODE).
constexpr int kSkippedExitCode = 77;

// Margins: Output needs the size of every page, which this stage settles.
constexpr int kMarginsStage = 5;
constexpr int kOutputStage = 6;
constexpr int kSelectContentStage = 4;
constexpr int kDeskewStage = 3;

QStringList orDefault(const QStringList& given, const QStringList& fallback) {
  return given.isEmpty() ? fallback : given;
}

// The project path, then the extra arguments of the command line (or `defaultExtra` when there are none).
// Like the real book, the pages are in the paper restoration color mode and processed through `stage`.
SyntheticRecipe projectRecipe(const SyntheticProjectOptions& options,
                              const QStringList& defaultExtra = QStringList(),
                              const int stage = kMarginsStage) {
  return [options, defaultExtra, stage](const QString& folder, const QStringList& extra) {
    SyntheticRun run;
    const QString projectFile = writeSyntheticProject(folder, options);
    run.arguments << projectFile << orDefault(extra, defaultExtra);
    run.preparation = standardPreparation(projectFile, DefaultOutput(), stage);
    return run;
  };
}

// A mode that takes a folder and makes its own files in it.
SyntheticRecipe folderRecipe(const QString& subfolder) {
  return [subfolder](const QString& folder, const QStringList&) {
    SyntheticRun run;
    run.arguments << folder + "/" + subfolder;
    return run;
  };
}

SyntheticRun deskewFrameImageRun(const QString& folder, const QStringList&) {
  QDir().mkpath(folder + "/shots");
  writeSyntheticProject(folder, plainProject(1));
  SyntheticRun run;
  run.arguments << folder + "/sheet-01.png" << folder + "/shots";
  return run;
}

SyntheticRun deskewFrameProjectRun(const QString& folder, const QStringList&) {
  SyntheticRun run;
  const QString projectFile = writeSyntheticProject(folder, numberedProject(40));
  run.arguments << projectFile << folder + "/trs-saved.ScanTailor";
  run.preparation = standardPreparation(projectFile, DefaultOutput(), kMarginsStage);
  return run;
}

SyntheticRun fileMenuShotRun(const QString& folder, const QStringList&) {
  SyntheticRun run;
  run.arguments << folder + "/file-menu.png";
  return run;
}

// All pages are JPEG scans: a page dropped on a cover slot must be a JPG, PSD or TIFF file, and the check
// takes whichever page is third in the list after its moves.
SyntheticProjectOptions jpegPages(const int pageCount) {
  SyntheticProjectOptions options = plainProject(pageCount);
  for (int number = 1; number <= pageCount; ++number)
    options.pages[number].jpeg = true;
  return options;
}

SyntheticProjectOptions yellowedPages(const int pageCount) {
  SyntheticProjectOptions options = plainProject(pageCount);
  for (int number = 1; number <= pageCount; ++number)
    options.pages[number].paper = QColor(236, 224, 188);
  return options;
}

SyntheticProjectOptions variedPages(const int pageCount) {
  SyntheticProjectOptions options = plainProject(pageCount);
  options.varySizes = true;
  return options;
}

const std::map<QString, SyntheticRecipe>& recipes() {
  static const std::map<QString, SyntheticRecipe> table = [] {
    std::map<QString, SyntheticRecipe> built;
    built["--sorted-endpoints"] = projectRecipe(variedPages(14));
    built["--auto-content-project"] = projectRecipe(plainProject(12), QStringList{"sheet-03", "sheet-07"});
    built["--shutdown-project"] = projectRecipe(plainProject(12));
    built["--wheel-project"] = projectRecipe(plainProject(16));
    built["--window-project"] = projectRecipe(plainProject(12));
    built["--theme-project"] = projectRecipe(plainProject(8));
    built["--thumb-dnd-project"] = projectRecipe(jpegPages(12));
    built["--facing-pages-project"] = projectRecipe(plainProject(12));
    built["--dialogs-ux"] = folderRecipe("dialogs");
    built["--relink-output-folder"] = folderRecipe("relink-output");
    built["--tab-order-project"] = projectRecipe(plainProject(24));
    built["--insert-order-project"] = projectRecipe(plainProject(12));
    built["--relink-extras-project"] = projectRecipe(plainProject(4));
    built["--file-chooser-icons-project"] = projectRecipe(plainProject(2));
    built["--laptop-panels-project"] = projectRecipe(plainProject(6));
    built["--level-presets-project"] = projectRecipe(yellowedPages(4));
    built["--pdf-import"] = folderRecipe("pdf");
    built["--hotkeys-project"] = projectRecipe(numberedProject(40));
    built["--select-all-project"] = projectRecipe(plainProject(14));
    built["--end-key-project"] = projectRecipe(variedPages(14));
    built["--preview-fill-project"] = projectRecipe(numberedProject(40));
    built["--panel-style-project"] = projectRecipe(plainProject(4));
    built["--ui-consistency-project"] = projectRecipe(plainProject(12));
    built["--shift-step-project"] = projectRecipe(plainProject(4));
    built["--deskew-frame-project"] = deskewFrameProjectRun;
    built["--deskew-frame"] = deskewFrameImageRun;
    built["--content-box-holes"] = folderRecipe("holes");
    built["--file-menu-shot"] = fileMenuShotRun;
    built["--languages-project"] = projectRecipe(numberedProject(12));
    built["--panel-steady-project"] = projectRecipe(plainProject(24), QStringList(), kOutputStage);
    built["--deskew-instant-project"] = projectRecipe(plainProject(42), QStringList(), kDeskewStage);
    built["--content-trim-project"] = projectRecipe(numberedProject(52), QStringList(), kSelectContentStage);
    addStoredSettingsRecipes(built);
    return built;
  }();
  return table;
}

}  // namespace

SyntheticRun prepareSyntheticRun(const QString& modeFlag, const QString& folder, const QStringList& extra) {
  const auto found = recipes().find(modeFlag);
  if (found == recipes().end())
    throw std::runtime_error("no recipe for " + modeFlag.toStdString());
  return found->second(folder, extra);
}

QStringList syntheticModeFlags() {
  QStringList flags;
  for (const auto& entry : recipes())
    flags << entry.first;
  return flags;
}

int runSynthetic(const QStringList& args, const std::function<int(const QStringList&)>& runMode) {
  const QString modeFlag = args[2];
  if (!recipes().count(modeFlag)) {
    std::cerr << "home_screen_checks --synthetic: no recipe for " << modeFlag.toStdString() << ", modes with one:";
    for (const QString& flag : syntheticModeFlags())
      std::cerr << ' ' << flag.toStdString();
    std::cerr << std::endl;
    return 2;
  }
  QTemporaryDir folder;
  if (!folder.isValid()) {
    std::cerr << "no temporary folder" << std::endl;
    return 1;
  }
  const bool keep = qEnvironmentVariableIsSet("STA_KEEP_SYNTHETIC");
  folder.setAutoRemove(!keep);
  if (keep)
    std::cout << "synthetic folder kept: " << folder.path().toStdString() << std::endl;
  SyntheticRun run;
  try {
    run = prepareSyntheticRun(modeFlag, folder.path(), args.mid(3));
    if (!run.skipReason.isEmpty()) {
      std::cout << "skipped: " << run.skipReason.toStdString() << std::endl;
      return kSkippedExitCode;
    }
    for (const SyntheticStep& step : run.preparation)
      step();
  } catch (const std::exception& error) {
    std::cerr << "preparing " << modeFlag.toStdString() << " failed: " << error.what() << std::endl;
    return 1;
  }
  QStringList modeArgs{args[0], modeFlag};
  modeArgs << run.arguments;
  return runMode(modeArgs);
}
