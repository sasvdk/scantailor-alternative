// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_CHECKS_SCENARIOHARNESS_H_
#define SCANTAILOR_APP_CHECKS_SCENARIOHARNESS_H_

#include <QApplication>
#include <QFontMetrics>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QWidget>
#include <chrono>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "PageInfo.h"

class Application;
class MainWindow;
class QTemporaryDir;

// The scenario checks of home_screen_checks. The functions are defined in the area files next to this
// header. Private state of the production classes is reached only through their TestAccess classes.
class HomeScreenChecks {
 public:
  static void sortedEndpoints(MainWindow& window, const QString& path);
  static void autoContent(MainWindow& window, const QString& path, const QStringList& names);
  static void projectDrops(MainWindow& window, const QString& path);
  static void closeKeepsUnsavedProject(MainWindow& window, const QString& path);
  static void shutdown(const QString& path);
  static void wheel(MainWindow& window, const QString& path);
  static void fillBackground(MainWindow& window, const QString& path);
  static void windowProject(const QString& path);
  static void scenes(const QString& path, const QString& scenesFile, const QString& outDir);
  static void theme(const QString& path);
  static void comicBook(const QString& path);
  static void thumbnailDragDrop(MainWindow& window, const QString& path);
  static void facingPages(MainWindow& window, const QString& path);
  static void dialogsUx(const QString& dir);
  static std::map<QString, QString> panelState(MainWindow& window);
  static void panelSteady(MainWindow& window, const QString& path, int pageIndex);
  static void tabOrder(MainWindow& window, const QString& path, int pageIndex);
  static void deskewPanelInstant(MainWindow& window, const QString& path);
  static void perfTimings(MainWindow& window, const QString& path);
  static void insertOrder(const QString& path);
  static void levelPresetsProject(MainWindow& window, const QString& path, const QString& examples);
  static void pdfImport(const QString& workDirArg);
  static void projectInfo(const QString& path);
  static void navigation(MainWindow& window, const QString& path);
  static void fillExport(MainWindow& window, const QString& path, const QString& pageName);
  static void hotkeys(MainWindow& window, const QString& path);
  static void contentTrim(MainWindow& window, const QString& path);
  static void selectAllShown(MainWindow& window, const QString& path);
  static void endKeySorted(MainWindow& window, const QString& path);
  static void previewAfterFill(MainWindow& window, const QString& path);
  static void droppedTaskThumbnails(MainWindow& window, const QString& path);
  static void failedPageStopsBatch(MainWindow& window, const QString& path);
  static void projectInfoListsFailedPage(MainWindow& window);
  static void projectInfoAfterFix(MainWindow& window);
  static void relinkBackgroundsAndCovers(MainWindow& window, const QString& path);
  static void fileChooserIcons(MainWindow& window, const QString& path);
  static void laptopPanels(MainWindow& window, const QString& path);
  static void relinkOutputFolder(const QString& dir);
  static void previewQueueOnProjectSwitch(MainWindow& window, const QString& path);
  static void previewMode(MainWindow& window, const QString& path);
  static void panelStyle(MainWindow& window, const QString& path);
  struct UiIssues;
  static int widest(const QFontMetrics& fm, const QString& t);
  static std::set<QString> stageTexts(const QString& path,
                                      std::vector<QString>* clipped,
                                      std::vector<int>* panelWidths = nullptr,
                                      std::vector<QString>* widestRows = nullptr);
  static void languages(const QString& path);
  static void uiConsistency(MainWindow& window, const QString& path);
  static void shiftStep(MainWindow& window, const QString& path);
  static void spotAt(MainWindow& window, const QString& path, const QString& pageName, double rx, double ry);
  static void spotNearZone(MainWindow& window, const QString& path, const QString& pageName);
  static void geometry(MainWindow& window, const QString& path);
  static void obliqueKept(MainWindow& window, const QString& path);
  static void deskewFrame(MainWindow& window, const QString& path, const QString& savedPath);
  static void run(MainWindow& window, const QString& path);
};

namespace scenario {

// Reports a native exception or abort() with a stack on stderr instead of ending silently.
void installCrashReporter();

// Application font, a fresh settings folder inside `temp`, the dark scheme and the icon pack.
void setUpApplication(Application& app, QTemporaryDir& temp);

// The temporary folder that setUpApplication was given: modes that generate their own project use it.
const QString& scratchFolder();

// Waiting and finding helpers of the scenario checks. Rules for choosing one are in
// work/design/test-harness-conversion.md. Every timeout is multiplied by STA_CHECK_TIMEOUT_SCALE (a
// number, default 1) so that a slow machine can stretch all of them without editing a check.

// Throws std::runtime_error with `what` when `ok` is false.
void require(bool ok, const std::string& what);

// Handles events and polls `done` every 10 ms until it returns true. On timeout throws
// "timed out after <ms> ms waiting for <what>", plus the title of an active modal dialog if one blocks.
void waitUntil(const std::function<bool()>& done, std::chrono::milliseconds timeout, const std::string& what);

// The interactive page job is finished and its result is handled. Handles events first (a key press may
// only now submit the job), then waits until the scheduler is interactively idle on three polls in a row,
// then flushes posted and deferred-delete events. The timeout message names the scheduler state.
// Do not replace it by a bare waitUntil(interactiveIdle): that returns before the job is submitted.
void waitForIdle(MainWindow& window,
                 std::chrono::milliseconds timeout = std::chrono::seconds(60),
                 const std::string& what = "page processing");

// The batch has ended (scheduler not running a batch and the window not in batch mode), then waitForIdle.
void waitForBatchEnd(MainWindow& window, std::chrono::milliseconds timeout, const std::string& what);

// Handles events that are already queued (layout, paint, deferred deletes). No time passes on purpose.
void settle();

// Activates the window and waits until it is the active window (5 s), or throws.
void activate(QWidget& window);

// Real time must pass because the behavior under test is timed (a message timeout, a debounce,
// press-and-hold). `behavior` says which; it is printed to stderr when STA_CHECK_VERBOSE is set.
// The duration is not scaled by STA_CHECK_TIMEOUT_SCALE: it is part of what is tested.
void holdFor(std::chrono::milliseconds duration, const char* behavior);

// The child with this object name, or throws "no <Type> named <name>".
template <class T>
T* child(QObject& parent, const QString& objectName) {
  T* found = parent.findChild<T*>(objectName);
  if (!found)
    throw std::runtime_error(std::string("no ") + T::staticMetaObject.className() + " named "
                             + objectName.toStdString());
  return found;
}

// The first visible top-level widget of type T, or nullptr.
template <class T>
T* findTopLevel() {
  for (QWidget* widget : QApplication::topLevelWidgets()) {
    if (T* found = qobject_cast<T*>(widget); found && found->isVisible())
      return found;
  }
  return nullptr;
}

// The page whose file base name is `baseName` ("page-037"), or throws "no page named <baseName>".
PageInfo pageNamed(MainWindow& window, const QString& baseName);
// The page named "page-%03d" with this number.
PageInfo pageNumbered(MainWindow& window, int number);

// Every thumbnail in the visible part of the thumbnail list is drawn (no question-mark placeholder left).
bool thumbnailsComplete(MainWindow& window);

}  // namespace scenario

#endif  // SCANTAILOR_APP_CHECKS_SCENARIOHARNESS_H_
