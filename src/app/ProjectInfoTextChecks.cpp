// SPDX-License-Identifier: GPL-3.0-or-later
// The Project info window counts things in English: "1 page", "2 pages", never "1 pages".
#include <QSettings>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

#include "Application.h"
#include "ColorSchemeManager.h"
#include "DarkColorScheme.h"
#include "ProjectInfoDialog.h"

static void require(bool ok, const std::string& why) {
  if (!ok)
    throw std::runtime_error(why);
}

static ProjectInfo infoWithCounts(int count) {
  ProjectInfo info;
  info.projectName = "counts";
  info.sourceFolders = {"/scans/one"};
  info.scanFiles = count;
  info.fileTypes.insert("TIFF", count);
  info.pages = count;
  info.backgroundPages = count;
  info.backgroundFiles = {"paper.psd"};
  info.fillZonePages = count;
  info.sizeIncluded = count;
  return info;
}

// The summary text of a dialog fed with \p info (the same lines "Copy all" puts on the clipboard).
static QString summaryFor(const ProjectInfo& info) {
  ProjectInfoDialog::Actions actions;
  actions.collect = [info](bool) { return info; };
  actions.relink = [] {};
  actions.clearEditingCache = [] { return false; };
  actions.openPage = [](const PageId&, int, bool) {};
  ProjectInfoDialog dialog(nullptr, actions);
  dialog.refreshAll();
  return dialog.summaryText();
}

static void requireLine(const QString& summary, const QString& line, const std::string& what) {
  require(summary.split('\n').contains(line),
          what + ": no line \"" + line.toStdString() + "\" in\n" + summary.toStdString());
}

int main(int argc, char** argv) {
  Application app(argc, argv);
  QTemporaryDir settings;
  QCoreApplication::setOrganizationName("STA-Test");
  QCoreApplication::setApplicationName("project-info-text-check");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
  ColorSchemeManager::instance().setColorScheme(DarkColorScheme());
  try {
    const QString one = summaryFor(infoWithCounts(1));
    requireLine(one, "Background: On for 1 page: paper.psd", "one page");
    requireLine(one, "Fill zones: 1 page", "one page");
    requireLine(one, "Page size from: All 1 page", "one page");
    require(one.contains("Scans: 1 file ("), "one scan file reads \"1 file\"");
    require(!one.contains("1 pages") && !one.contains("1 files"), "a count of one is plural in\n" + one.toStdString());

    const QString two = summaryFor(infoWithCounts(2));
    requireLine(two, "Background: On for 2 pages: paper.psd", "two pages");
    requireLine(two, "Fill zones: 2 pages", "two pages");
    requireLine(two, "Page size from: All 2 pages", "two pages");
    require(two.contains("Scans: 2 files ("), "two scan files read \"2 files\"");

    ProjectInfo excluded = infoWithCounts(1);
    excluded.sizeExcluded = 3;
    requireLine(summaryFor(excluded), "Page size from: 1 page · 3 excluded", "excluded pages");
    std::cout << "Project info text checks passed\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "Project info text check failed: " << e.what() << "\n";
    return 1;
  }
}
