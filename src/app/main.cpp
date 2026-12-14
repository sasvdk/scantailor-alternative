// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include <config.h>
#include <core/AppLog.h>
#include <core/Application.h>
#include <core/ApplicationSettings.h>
#include <core/ColorSchemeFactory.h>
#include <core/ColorSchemeManager.h>
#include <core/FontIconPack.h>
#include <core/IconProvider.h>
#include <core/ImageAllocationLimit.h>
#include <core/StyledIconPack.h>
#include <filters/output/restoration/MatBufferCache.h>
#include <version.h>

#include <QFileInfo>
#include <QGuiApplication>
#include <QSettings>
#include <QStringList>
#include <QSysInfo>

#include "MainWindow.h"
#include "PerformanceDiagnostics.h"

int main(int argc, char* argv[]) {
  Application app(argc, argv);
  // Before any page processing starts, so every worker thread allocates through the cache.
  output::matcache::install();
  PerformanceDiagnostics::startSampling();
  // Before the first image is read: large JPEG and PNG scans pass Qt's own decoding limit.
  core::raiseImageAllocationLimit();

#ifdef _WIN32
  // Get rid of all references to Qt's installation directory.
  Application::setLibraryPaths(QStringList(Application::applicationDirPath()));
#endif

  QStringList args = Application::arguments();

  // This information is used by QSettings.
  Application::setApplicationName(APPLICATION_NAME);
  Application::setOrganizationName(ORGANIZATION_NAME);
  Application::setApplicationDisplayName(QStringLiteral("ScanTailor Alternative"));
  Application::setApplicationVersion(QStringLiteral(VERSION));

  QSettings::setDefaultFormat(QSettings::IniFormat);
  if (app.isPortableVersion()) {
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, app.getPortableConfigPath());
  }
  // This is the first use of ApplicationSettings: the format and path above must be set before it exists.
  ApplicationSettings& settings = ApplicationSettings::getInstance();

  // The log file lives next to the settings file.
  AppLog::start(QFileInfo(settings.settingsFilePath()).absolutePath());
  AppLog::write(QStringLiteral("info"),
                QStringLiteral("ScanTailor Alternative %1 started (Qt %2, %3)")
                    .arg(QStringLiteral(VERSION), QString::fromLatin1(qVersion()), QSysInfo::prettyProductName()));

  app.installLanguage(settings.getLanguage());

  {
    std::unique_ptr<ColorScheme> scheme
        = ColorSchemeFactory().create(ApplicationSettings::getInstance().getColorScheme());
    ColorSchemeManager::instance().setColorScheme(*scheme);
  }
  IconProvider::getInstance().setIconPack(StyledIconPack::createDefault());


  auto* mainWnd = new MainWindow();
  mainWnd->setAttribute(Qt::WA_DeleteOnClose);
  if (settings.wasMainWindowNormal()) {
    mainWnd->show();
  } else {
    // mainWnd->showMaximized();  // Doesn't work for Windows.
    QTimer::singleShot(0, mainWnd, &QMainWindow::showMaximized);
  }

  if (args.size() > 1) {
    mainWnd->openProject(args.at(1));
  }
  // A project double-clicked in the Mac Finder arrives as an event; the connection ends with the window.
  QObject::connect(&app, &Application::fileOpenRequested, mainWnd,
                   [mainWnd](const QString& path) { mainWnd->openProject(path); });
  return Application::exec();
}  // main
