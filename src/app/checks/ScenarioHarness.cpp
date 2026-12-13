// SPDX-License-Identifier: GPL-3.0-or-later
#include <BinaryImage.h>
#include <BinaryThreshold.h>
#include <GrayImage.h>
#include <SkewFinder.h>
#include <Transform.h>
#include <QAbstractScrollArea>
#include <QAbstractSlider>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDataStream>
#include <QDialogButtonBox>
#include <QDir>
#include <QDomDocument>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QGroupBox>
#include <QHeaderView>
#include <QHelpEvent>
#include <QImageReader>
#include <QImageWriter>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QLocale>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSpinBox>
#include <QStackedLayout>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyleOptionButton>
#include <QStyleOptionSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextStream>
#include <QThread>
#include <QToolButton>
#include <QToolTip>
#include <QTranslator>
#include <QWheelEvent>
#include <QtPdf/QPdfDocument>
#include <QtPdf/QPdfDocumentRenderOptions>
#include <cstring>
#include <iostream>
#include <map>
#include <set>
#include "Accent.h"
#include "Application.h"
#include "ApplicationSettings.h"
#include "AutoRemovingFile.h"
#include "BasicImageView.h"
#include "CollapsibleGroupBox.h"
#include "ColorSchemeManager.h"
#include "ComicBook.h"
#include "ComicBookDialog.h"
#include "ComicBookExporter.h"
#include "CompositeCacheDrivenTask.h"
#include "DarkColorScheme.h"
#include "DebugImages.h"
#include "DefaultParamsDialog.h"
#include "FilterData.h"
#include "FilterOptionsWidget.h"
#include "FixDpiDialog.h"
#include "IconProvider.h"
#include "ImageLoader.h"
#include "ImageViewBase.h"
#include "IncompleteThumbnail.h"
#include "LightColorScheme.h"
#include "MainWindow.h"
#include "NewOpenProjectPanel.h"
#include "NullTaskStatus.h"
#include "OutputSectionHeader.h"
#include "PageJobScheduler.h"
#include "PagePreviewWindow.h"
#include "PdfImport.h"
#include "PdfImportDialog.h"
#include "ProcessingIndicationWidget.h"
#include "ProjectCreationContext.h"
#include "ProjectFilesDialog.h"
#include "ProjectPages.h"
#include "ProjectReader.h"
#include "ProjectSession.h"
#include "ProjectWriter.h"
#include "RecentProjects.h"
#include "RelinkingDialog.h"
#include "SerializableSpline.h"
#include "SettingsDialog.h"
#include "ShowInExplorer.h"
#include "StageListView.h"
#include "StageSequence.h"
#include "StyledIconPack.h"
#include "ThumbnailDragDrop.h"
#include "ThumbnailPixmapCache.h"
#include "ThumbnailSequence.h"
#include "TiffWriter.h"
#include "UnitsProvider.h"
#include "XmlUnmarshaller.h"
#include "filters/deskew/Filter.h"
#include "filters/deskew/FrameMath.h"
#include "filters/deskew/ImageView.h"
#include "filters/deskew/ObliqueFinder.h"
#include "filters/deskew/Params.h"
#include "filters/output/CacheDrivenTask.h"
#include "filters/output/ColorParams.h"
#include "filters/output/FillColorProperty.h"
#include "filters/output/FillZoneComparator.h"
#include "filters/output/LevelPresetOptions.h"
#include "filters/output/LevelPresetsWidget.h"
#include "filters/output/OutputApplyScope.h"
#include "filters/output/OutputParams.h"
#include "filters/output/Settings.h"
#include "filters/output/editing/FillZoneEditor.h"
#include "filters/output/editing/IsolatedSpot.h"
#include "filters/output/editing/TabbedImageView.h"
#include "filters/select_content/ContentBoxFinder.h"
#include "filters/select_content/ImageView.h"
#include "version.h"
// windows.h must come before dbghelp.h, so this block keeps its order.
// clang-format off
#ifdef Q_OS_WIN
#include <windows.h>
#include <csignal>
#include <crtdbg.h>
#include <dbghelp.h>
#endif
// clang-format on
#include "MainWindowTestAccess.h"
#include "ScenarioHarness.h"
#include "ScenarioModes.h"

namespace {
QString scratchPath;

constexpr int kPollMilliseconds = 10;
constexpr int kIdlePollMilliseconds = 2;
constexpr int kIdlePollsInARow = 3;

// STA_CHECK_TIMEOUT_SCALE, read once; a missing or invalid value means 1.
double timeoutScale() {
  static const double scale = [] {
    bool ok = false;
    const double value = qEnvironmentVariable("STA_CHECK_TIMEOUT_SCALE").toDouble(&ok);
    return ok && value > 0 ? value : 1.0;
  }();
  return scale;
}

qint64 scaledMilliseconds(std::chrono::milliseconds timeout) {
  return qint64(double(timeout.count()) * timeoutScale());
}

std::string timeoutMessage(qint64 milliseconds, const std::string& what) {
  std::string message = "timed out after " + std::to_string(milliseconds) + " ms waiting for " + what;
  if (QWidget* modal = QApplication::activeModalWidget())
    message += " (blocked by modal dialog '" + modal->windowTitle().toStdString() + "')";
  return message;
}

std::string schedulerState(PageJobScheduler& scheduler) {
  const auto yesNo = [](bool value) { return value ? "yes" : "no"; };
  using Job = PageJobScheduler::SingleJob;
  return std::string("scheduler: interactive idle=") + yesNo(scheduler.interactiveIdle())
         + ", batch running=" + yesNo(scheduler.batchRunning())
         + ", single jobs running: render-ahead=" + yesNo(scheduler.singleRunning(Job::RenderAhead))
         + ", fill-export=" + yesNo(scheduler.singleRunning(Job::FillExport))
         + ", comic-page=" + yesNo(scheduler.singleRunning(Job::ComicPage))
         + ", preview-render=" + yesNo(scheduler.singleRunning(Job::PreviewRender));
}

// Polls `done` after handling events, `pollMilliseconds` apart. `detail` adds state to the timeout message.
void pollUntil(const std::function<bool()>& done,
               qint64 limitMilliseconds,
               int pollMilliseconds,
               const std::string& what,
               const std::function<std::string()>& detail) {
  QElapsedTimer clock;
  clock.start();
  QCoreApplication::processEvents();
  while (!done()) {
    if (clock.elapsed() >= limitMilliseconds) {
      std::string message = timeoutMessage(limitMilliseconds, what);
      if (detail)
        message += "; " + detail();
      throw std::runtime_error(message);
    }
    QTest::qWait(pollMilliseconds);
  }
}

// Queued signals, zero-delay timers and deferred deletes of the last statement have run afterwards.
void flushPostedEvents() {
  for (int pass = 0; pass < 3; ++pass) {
    QCoreApplication::sendPostedEvents();
    QCoreApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  }
}
}  // namespace

namespace scenario {

void installCrashReporter() {
#ifdef Q_OS_WIN
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
  SetUnhandledExceptionFilter([](EXCEPTION_POINTERS* e) -> LONG {
    HANDLE process = GetCurrentProcess();
    SymInitialize(process, nullptr, TRUE);
    CONTEXT context = *e->ContextRecord;
    STACKFRAME64 frame{};
    frame.AddrPC.Offset = context.Rip;
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrStack.Offset = context.Rsp;
    frame.AddrStack.Mode = AddrModeFlat;
    frame.AddrFrame.Offset = context.Rbp;
    frame.AddrFrame.Mode = AddrModeFlat;
    std::cerr << "Native exception " << std::hex << e->ExceptionRecord->ExceptionCode << std::endl;
    for (int i = 0; i < 35 && frame.AddrPC.Offset; ++i) {
      char buffer[sizeof(SYMBOL_INFO) + 512]{};
      auto* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
      symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
      symbol->MaxNameLen = 511;
      DWORD64 displacement = 0;
      if (SymFromAddr(process, frame.AddrPC.Offset, &displacement, symbol))
        std::cerr << symbol->Name << " + " << displacement << std::endl;
      else
        std::cerr << frame.AddrPC.Offset << std::endl;
      if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame, &context, nullptr,
                       SymFunctionTableAccess64, SymGetModuleBase64, nullptr))
        break;
    }
    return EXCEPTION_EXECUTE_HANDLER;
  });
  // abort() (uncaught exception, qFatal) otherwise ends the harness silently with code 3.
  signal(SIGABRT, [](int) {
    HANDLE process = GetCurrentProcess();
    SymInitialize(process, nullptr, TRUE);
    CONTEXT context{};
    RtlCaptureContext(&context);
    STACKFRAME64 frame{};
    frame.AddrPC.Offset = context.Rip;
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrStack.Offset = context.Rsp;
    frame.AddrStack.Mode = AddrModeFlat;
    frame.AddrFrame.Offset = context.Rbp;
    frame.AddrFrame.Mode = AddrModeFlat;
    std::cerr << "abort() called; stack:" << std::endl;
    for (int i = 0; i < 40 && frame.AddrPC.Offset; ++i) {
      char buffer[sizeof(SYMBOL_INFO) + 512]{};
      auto* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
      symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
      symbol->MaxNameLen = 511;
      DWORD64 displacement = 0;
      if (SymFromAddr(process, frame.AddrPC.Offset, &displacement, symbol))
        std::cerr << "  " << symbol->Name << " + " << displacement << std::endl;
      if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame, &context, nullptr,
                       SymFunctionTableAccess64, SymGetModuleBase64, nullptr))
        break;
    }
    std::cerr.flush();
  });
#endif
}

void setUpApplication(Application& app, QTemporaryDir& temp) {
  int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
  if (font >= 0)
    app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(), 9));
  QCoreApplication::setOrganizationName("STA-Test");
  QCoreApplication::setApplicationName("home-screen-checks");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temp.path());
  ColorSchemeManager::instance().setColorScheme(DarkColorScheme());
  IconProvider::getInstance().setIconPack(StyledIconPack::createDefault());
  scratchPath = temp.path();
}

const QString& scratchFolder() {
  return scratchPath;
}

void require(bool ok, const std::string& what) {
  if (!ok)
    throw std::runtime_error(what);
}

void waitUntil(const std::function<bool()>& done, std::chrono::milliseconds timeout, const std::string& what) {
  pollUntil(done, scaledMilliseconds(timeout), kPollMilliseconds, what, nullptr);
}

void waitForIdle(MainWindow& window, std::chrono::milliseconds timeout, const std::string& what) {
  PageJobScheduler& scheduler = MainWindow::TestAccess::scheduler(window);
  int idlePolls = 0;
  const auto idleInARow = [&] {
    idlePolls = scheduler.interactiveIdle() ? idlePolls + 1 : 0;
    return idlePolls >= kIdlePollsInARow;
  };
  pollUntil(idleInARow, scaledMilliseconds(timeout), kIdlePollMilliseconds, what,
            [&] { return schedulerState(scheduler); });
  flushPostedEvents();
}

void waitForBatchEnd(MainWindow& window, std::chrono::milliseconds timeout, const std::string& what) {
  PageJobScheduler& scheduler = MainWindow::TestAccess::scheduler(window);
  const auto ended = [&] { return !scheduler.batchRunning() && !MainWindow::TestAccess::batchInProgress(window); };
  pollUntil(ended, scaledMilliseconds(timeout), kPollMilliseconds, what, [&] { return schedulerState(scheduler); });
  waitForIdle(window, timeout, what);
}

void settle() {
  flushPostedEvents();
}

void activate(QWidget& window) {
  constexpr int kActivationMilliseconds = 5000;
  window.activateWindow();
  if (!QTest::qWaitForWindowActive(&window, int(kActivationMilliseconds * timeoutScale())))
    throw std::runtime_error("timed out after " + std::to_string(kActivationMilliseconds)
                             + " ms waiting for the window '" + window.windowTitle().toStdString()
                             + "' to become active");
}

void holdFor(std::chrono::milliseconds duration, const char* behavior) {
  if (qEnvironmentVariableIsSet("STA_CHECK_VERBOSE"))
    std::cerr << "hold " << duration.count() << " ms: " << behavior << std::endl;
  QTest::qWait(int(duration.count()));
}

PageInfo pageNamed(MainWindow& window, const QString& baseName) {
  for (const PageInfo& page : window.allPages()) {
    if (QFileInfo(page.imageId().filePath()).completeBaseName() == baseName)
      return page;
  }
  throw std::runtime_error("no page named " + baseName.toStdString());
}

PageInfo pageNumbered(MainWindow& window, int number) {
  return pageNamed(window, QString("page-%1").arg(number, 3, 10, QChar('0')));
}

bool thumbnailsComplete(MainWindow& window) {
  auto* thumbView = child<QGraphicsView>(window, "thumbView");
  for (QGraphicsItem* item : thumbView->items(thumbView->viewport()->rect())) {
    if (dynamic_cast<IncompleteThumbnail*>(item))
      return false;
  }
  return true;
}

int runGuarded(const std::function<void()>& body) {
  try {
    body();
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << std::endl;
    return 1;
  }
}

int runWithWindow(const std::function<void(MainWindow&)>& body) {
  return runGuarded([&] {
    MainWindow window;
    body(window);
  });
}

ScenarioMode windowMode(const char* flag, void (*check)(MainWindow&, const QString&)) {
  return {flag, 1, 1, "<project>", [check](const QStringList& args) {
            return runWithWindow([&](MainWindow& window) { check(window, args[2]); });
          }};
}

ScenarioMode pathMode(const char* flag, void (*check)(const QString&), const char* arguments) {
  return {flag, 1, 1, arguments, [check](const QStringList& args) { return runGuarded([&] { check(args[2]); }); }};
}

}  // namespace scenario
