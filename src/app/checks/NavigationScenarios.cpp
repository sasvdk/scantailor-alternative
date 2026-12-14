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
#include <QDockWidget>
#include <QDomDocument>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFontDatabase>
#include <QFrame>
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
#include <chrono>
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
#include "ComicBookDialogTestAccess.h"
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
#include "MainWindowTestAccess.h"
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
#include "ScenarioHarness.h"
#include "ScenarioModes.h"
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

using namespace std::chrono_literals;
using Access = MainWindow::TestAccess;
using ComicAccess = ComicBookDialog::TestAccess;
using scenario::child;
using scenario::holdFor;
using scenario::require;
using scenario::settle;
using scenario::waitForIdle;
using scenario::waitUntil;

void HomeScreenChecks::sortedEndpoints(MainWindow& window, const QString& path) {
  window.show();
  window.activateWindow();
  window.openProject(path);
  Access::switchStage(window, 4);
  auto& thumbView = *child<QGraphicsView>(window, "thumbView");
  auto& sortOptions = *child<QComboBox>(window, "sortOptions");
  auto& focusButton = *child<QToolButton>(window, "focusButton");
  auto& thumbnails = Access::thumbnails(window);
  waitForIdle(window, 15s, "the sorted endpoint test");
  auto pageName
      = [](const PageInfo& page) { return QFileInfo(page.imageId().filePath()).completeBaseName().toStdString(); };
  for (int order : {1, 2}) {
    sortOptions.setCurrentIndex(order);
    waitForIdle(window, 15s, "the sorted endpoint test");
    for (bool thumbnailFocus : {false, true}) {
      Access::goToPage(window, thumbnails.toPageSequence().pageAt(10).id());
      waitForIdle(window, 15s, "the sorted endpoint test");
      focusButton.setChecked(false);
      auto* view = window.findChild<ImageViewBase*>();
      if (!view) {
        throw std::runtime_error("Sorted endpoint test could not find the page view");
      }
      auto* focus = thumbnailFocus ? thumbView.viewport() : view->viewport();
      focus->setFocus();
      const auto expected = thumbnails.lastPage();
      QTest::keyClick(focus, Qt::Key_End);
      const auto immediate = thumbnails.selectionLeader();
      waitForIdle(window, 15s, "the sorted endpoint test");
      const auto actual = thumbnails.selectionLeader();
      const auto finalEnd = thumbnails.lastPage();
      const auto rect = thumbView.viewportTransform().mapRect(thumbnails.selectionLeaderSceneRect());
      const bool visible = thumbView.viewport()->rect().contains(rect.center().toPoint());
      std::cout << order << ' ' << thumbnailFocus << " expected " << pageName(expected) << " immediate "
                << pageName(immediate) << " actual " << pageName(actual) << " final end " << pageName(finalEnd)
                << " visible " << visible << std::endl;
      if (immediate.id() != expected.id() || actual.id() != expected.id() || !visible || focusButton.isChecked()) {
        throw std::runtime_error("End lost the selected thumbnail after sorting");
      }
    }
  }
  Access::closeWithoutSaving(window);
}

// Mouse wheel and page display: a plain wheel over the page or the thumbnails turns pages (one
// page per 120 units, small steps add up), Ctrl+wheel zooms without turning, Alt+wheel rotates
// in Deskew, controls in the page area keep their wheel, and a new page is drawn sharp at once
// (no quick preview that changes a moment later).
void HomeScreenChecks::wheel(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  settle();
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Wheel check blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  // A new page view restores the saved zoom on a zero-delay timer; waitForIdle lets it run first.
  auto& thumbView = *child<QGraphicsView>(window, "thumbView");
  auto pages = Access::thumbnails(window).toPageSequence();
  auto leader = [&] { return Access::thumbnails(window).selectionLeader().id(); };
  auto view = [&] {
    auto* v = Access::primaryImageView(Access::imageFrameLayout(window).currentWidget());
    if (!v)
      throw std::runtime_error("no page view");
    return v;
  };
  auto sendWheel = [&](QWidget* target, int dy, Qt::KeyboardModifiers mods) {
    const QPoint pos = target->rect().center();
    QWheelEvent event(QPointF(pos), QPointF(target->mapToGlobal(pos)), QPoint(), QPoint(0, dy), Qt::NoButton, mods,
                      Qt::NoScrollPhase, false);
    QApplication::sendEvent(target, &event);
  };
  waitForIdle(window, 30s, "the wheel check");
  Access::switchStage(window, 4);
  waitForIdle(window, 30s, "the wheel check");
  Access::goToPage(window, pages.pageAt(10).id());
  waitForIdle(window, 30s, "the wheel check");
  // The two pictures below are compared pixel for pixel, so the view must keep its size between them. The
  // thumbnail panel follows the widest thumbnail, and the new page's thumbnail changes once the page is
  // processed; hold the panel at its width so only the picture itself can differ.
  auto* thumbnailsDock = child<QDockWidget>(window, "thumbnailsDockWidget");
  thumbnailsDock->setFixedWidth(thumbnailsDock->width());
  // A new page is drawn sharp at once: the first picture equals the one shown a moment later.
  // No settling pause here: the first picture must be grabbed as soon as the page is shown.
  Access::goToPage(window, pages.pageAt(11).id());
  waitForIdle(window, 30s, "the page being shown");
  const QImage first = view()->grab().toImage();
  holdFor(500ms, "the picture must not change after the page is shown");
  const QImage later = view()->grab().toImage();
  require(first == later, "New page first appeared as a quick preview and changed afterwards");
  thumbnailsDock->setMinimumWidth(0);
  thumbnailsDock->setMaximumWidth(QWIDGETSIZE_MAX);
  // The quick preview is no longer built on every visit; it must still be available on demand.
  require(!view()->downscaledPixmap().isNull(), "The quick preview cannot be built on demand");
  require(leader() == pages.pageAt(11).id(), "Navigation to the start page failed");
  sendWheel(view()->viewport(), -120, Qt::NoModifier);
  waitForIdle(window, 30s, "the wheel check");
  require(leader() == pages.pageAt(12).id(), "Wheel down over the page did not go to the next page");
  sendWheel(view()->viewport(), 120, Qt::NoModifier);
  waitForIdle(window, 30s, "the wheel check");
  require(leader() == pages.pageAt(11).id(), "Wheel up over the page did not go to the previous page");
  sendWheel(view()->viewport(), -60, Qt::NoModifier);
  waitForIdle(window, 30s, "the wheel check");
  require(leader() == pages.pageAt(11).id(), "Half a wheel step turned the page");
  sendWheel(view()->viewport(), -60, Qt::NoModifier);
  waitForIdle(window, 30s, "the wheel check");
  require(leader() == pages.pageAt(12).id(), "Two half wheel steps did not turn one page");
  sendWheel(thumbView.viewport(), -120, Qt::NoModifier);
  waitForIdle(window, 30s, "the wheel check");
  require(leader() == pages.pageAt(13).id(), "Wheel over the thumbnails did not go to the next page");
  QPointer<ImageViewBase> zoomView = view();
  const double zoomBefore = zoomView->zoomLevel();
  sendWheel(zoomView->viewport(), 120, Qt::ControlModifier);
  waitForIdle(window, 30s, "the wheel check");
  std::cout << "zoom: same view " << (zoomView && zoomView == view()) << " before " << zoomBefore << " after "
            << (zoomView ? zoomView->zoomLevel() : -1) << " current " << view()->zoomLevel() << " captured "
            << (zoomView ? zoomView->interactionState().captured() : -1) << std::endl;
  require(leader() == pages.pageAt(13).id(), "Ctrl+wheel turned the page");
  require(zoomView && zoomView->zoomLevel() > zoomBefore, "Ctrl+wheel did not zoom in");
  {
    auto& imageViewFrame = *child<QFrame>(window, "imageViewFrame");
    QSpinBox spin(&imageViewFrame);
    require(!Access::wheelTurnsPage(window, &spin), "A spin box in the page area lost its wheel");
    QLabel label(&imageViewFrame);
    require(Access::wheelTurnsPage(window, &label), "A label in the page area does not turn pages");
  }
  Access::switchStage(window, 3);
  waitForIdle(window, 30s, "the wheel check");
  auto* angle = window.findChild<QDoubleSpinBox*>("angleSpinBox");
  require(angle && angle->isVisible(), "Deskew angle box missing");
  const double angleBefore = angle->value();
  sendWheel(view()->viewport(), 120, Qt::ControlModifier);
  waitForIdle(window, 30s, "the wheel check");
  require(angle->value() == angleBefore, "Ctrl+wheel rotated in Deskew");
  require(leader() == pages.pageAt(13).id(), "Ctrl+wheel turned the page in Deskew");
  sendWheel(view()->viewport(), 120, Qt::AltModifier);
  waitForIdle(window, 30s, "the wheel check");
  require(std::abs(angle->value() - angleBefore) > 0.05, "Alt+wheel did not rotate in Deskew");
  require(leader() == pages.pageAt(13).id(), "Alt+wheel turned the page in Deskew");
  std::cout << "wheel check ok" << std::endl;
  Access::closeWithoutSaving(window);
}

void HomeScreenChecks::navigation(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  // A missing output folder opens the (window-modal) Relinking dialog, which blocks
  // the tab shortcuts; fail clearly instead of "did not enter Fill Zones".
  settle();
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Navigation blocked by modal dialog '" + modal->windowTitle().toStdString()
                             + "' (does the project's output folder exist?)");
  waitForIdle(window, 20s, "the navigation test");
  Access::switchStage(window, 6);
  waitForIdle(window, 20s, "the navigation test");
  scenario::activate(window);
  const bool outputTab = qEnvironmentVariable("STA_NAV_TAB") == "output";
  QTest::keyClick(&window, outputTab ? Qt::Key_1 : Qt::Key_3, Qt::AltModifier);
  waitForIdle(window, 20s, "the navigation test");
  if (!outputTab && !Access::session(window).stages()->outputFilter()->fillZoneTabActive())
    throw std::runtime_error("Navigation test did not enter Fill Zones");
  holdFor(1200ms, "the Fill Zones tab ends its own background work before the timing starts");
  QJsonArray times;
  for (int n : {37, 38, 39, 40, 39, 38, 37}) {
    const PageInfo page = scenario::pageNumbered(window, n);
    QElapsedTimer timer;
    timer.start();
    Access::goToPage(window, page.id());
    waitForIdle(window, 20s, "the navigation test");
    double ms = timer.nsecsElapsed() / 1e6;
    const int direction = Access::navigationDirection(window);
    times.append(QJsonObject{{"page", n}, {"elapsed_ms", ms}, {"direction", direction}});
    std::cout << "NAV " << n << " " << ms << " ms direction=" << direction << std::endl;
    holdFor(std::chrono::milliseconds(
                qEnvironmentVariableIsSet("STA_NAV_DWELL_MS") ? qEnvironmentVariableIntValue("STA_NAV_DWELL_MS") : 350),
            "dwell between page turns");
  }
  std::cout << "NAVREADS " << ImageLoader::physicalReadCount() << std::endl;
  QJsonObject report{{"decoded_cache_MiB", ImageLoader::cacheBudgetMiB()}, {"navigation", times}};
  QFile file(qEnvironmentVariable("STA_NAVIGATION_REPORT"));
  if (file.open(QIODevice::WriteOnly))
    file.write(QJsonDocument(report).toJson());
  Access::closeWithoutSaving(window);
}

// Holding Page Up or Page Down (or Q or W) keeps turning pages, as holding an arrow key does: the keyboard repeats
// the key press, and the page actions must accept the repeats.
static void checkHeldPageKeysRepeat(MainWindow& window) {
  auto leader = [&] { return Access::thumbnails(window).selectionLeader().id(); };
  QWindow* handle = window.windowHandle();
  require(handle != nullptr, "the main window has no native window");
  const PageSequence pages = Access::thumbnails(window).toPageSequence();
  require(pages.numPages() >= 3, "the held key check needs three pages");
  Access::goToPage(window, pages.pageAt(pages.numPages() / 2).id());
  waitForIdle(window, 30s, "the held key check");
  struct HeldKey {
    Qt::Key key;
    Qt::KeyboardModifiers modifiers;
    bool forward;
    const char* name;
  };
  const HeldKey keys[] = {{Qt::Key_PageDown, Qt::NoModifier, true, "Page Down"},
                          {Qt::Key_PageUp, Qt::NoModifier, false, "Page Up"},
                          {Qt::Key_W, Qt::NoModifier, true, "W"},
                          {Qt::Key_Q, Qt::NoModifier, false, "Q"}};
  for (const HeldKey& held : keys) {
    const PageId before = leader();
    const PageId expected = held.forward ? Access::thumbnails(window).nextPage(before).id()
                                         : Access::thumbnails(window).prevPage(before).id();
    require(!expected.isNull(), std::string("no page to turn to with ") + held.name);
    // Only the repeated press: a key that is held down sends these after the first press.
    QTest::simulateEvent(handle, true, held.key, held.modifiers, QString(), true);
    QTest::simulateEvent(handle, false, held.key, held.modifiers, QString(), true);
    waitForIdle(window, 30s, "the held key check");
    require(leader() == expected, std::string("holding ") + held.name + " did not keep turning pages");
  }
  std::cout << "held Page Up, Page Down, Q and W keep turning pages" << std::endl;
}

void HomeScreenChecks::hotkeys(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  settle();
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  waitForIdle(window, 30s, "the hotkeys check");
  scenario::activate(window);
  const Qt::Key digits[] = {Qt::Key_1, Qt::Key_2, Qt::Key_3, Qt::Key_4, Qt::Key_5, Qt::Key_6};
  for (int i : {5, 0, 3, 1, 4, 2, 3}) {
    QTest::keyClick(&window, digits[i], Qt::ControlModifier);
    waitForIdle(window, 30s, "the hotkeys check");
    std::cout << "Ctrl+" << i + 1 << " -> stage " << Access::currentStageIndex(window) + 1 << std::endl;
    if (Access::currentStageIndex(window) != i)
      throw std::runtime_error("Ctrl+digit did not select the stage");
  }
  for (const auto& p : window.allPages())
    if (QFileInfo(p.imageId().filePath()).completeBaseName() == "page-037") {
      Access::goToPage(window, p.id());
      break;
    }
  waitForIdle(window, 30s, "the hotkeys check");
  QWidget* view = nullptr;
  for (auto* w : window.findChildren<QWidget*>())
    if (QString::fromLatin1(w->metaObject()->className()) == "select_content::ImageView" && w->isVisible())
      view = w;
  if (!view)
    throw std::runtime_error("Select Content view missing");
  QRectF last;
  auto* sc = qobject_cast<select_content::ImageView*>(view);
  if (!sc)
    throw std::runtime_error("cast");
  QObject::connect(sc, &select_content::ImageView::manualContentRectSet, [&](const QRectF& r) { last = r; });
  struct Press {
    Qt::Key key;
    Qt::KeyboardModifiers mods;
    double dw;
    double dh;
    const char* name;
  };
  const Press presses[] = {{Qt::Key_BracketLeft, Qt::NoModifier, -10, 0, "["},
                           {Qt::Key_BracketRight, Qt::NoModifier, 10, 0, "]"},
                           {Qt::Key_BracketRight, Qt::NoModifier, 10, 0, "]"},
                           {Qt::Key_BraceRight, Qt::ShiftModifier, 0, 10, "Shift+] as }"},
                           {Qt::Key_BracketLeft, Qt::ShiftModifier, 0, -10, "Shift+["},
                           {Qt::Key_BraceLeft, Qt::ShiftModifier, 0, -10, "Shift+[ as {"}};
  sc->adjustContentBoxSize(0, 0);
  QRectF before;
  {
    QRectF probe;
    // The lambda refers to probe, which ends with this block: the connection must too, or the next signal writes
    // into a dead stack slot (it crashed on macOS).
    const QMetaObject::Connection probeConnection
        = QObject::connect(sc, &select_content::ImageView::manualContentRectSet, [&](const QRectF& r) { probe = r; });
    sc->adjustContentBoxSize(2, 0);
    sc->adjustContentBoxSize(-2, 0);
    before = probe;
    QObject::disconnect(probeConnection);
  }
  if (before.isEmpty())
    throw std::runtime_error("page has no content box");
  for (const auto& press : presses) {
    QTest::keyClick(&window, press.key, press.mods);
    settle();
    const double dw = last.width() - before.width(), dh = last.height() - before.height();
    std::cout << press.name << ": width " << dw << " height " << dh << " centre shift "
              << QLineF(last.center(), before.center()).length() << std::endl;
    if (std::abs(dw - press.dw) > 1e-6 || std::abs(dh - press.dh) > 1e-6)
      throw std::runtime_error(std::string("wrong resize for ") + press.name);
    before = last;
  }
  QTest::keyClick(&window, Qt::Key_5, Qt::ControlModifier);
  waitForIdle(window, 30s, "the hotkeys check");
  QTest::keyClick(&window, Qt::Key_BracketLeft);
  settle();
  if (Access::currentStageIndex(window) != 4)
    throw std::runtime_error("[ outside Select Content changed stage");
  {
    // Fill preset keys in the Output tab: 1 applies the preset to this page, Esc removes it.
    QTest::keyClick(&window, Qt::Key_6, Qt::ControlModifier);
    waitForIdle(window, 30s, "the hotkeys check");
    auto outputSettings = Access::session(window).stages()->outputFilter()->settings();
    const PageId page = Access::thumbnails(window).selectionLeader().id();
    output::Settings::NamedFill preset;
    preset.name = "Top band";
    preset.zones.add(
        Zone(SerializableSpline(QPolygonF{QPointF(.1, .01), QPointF(.9, .01), QPointF(.9, .03), QPointF(.1, .03)}),
             PropertySet()));
    outputSettings->setNamedFill(0, preset);
    const QString id = outputSettings->namedFill(0).id;
    auto applied = [&] {
      for (const auto& zone : outputSettings->fillZonesForPage(page))
        if (zone.properties().locateOrDefault<output::FillColorProperty>()->namedFillId() == id)
          return true;
      return false;
    };
    const auto before = outputSettings->fillZonesForPage(page);
    QTest::keyClick(&window, Qt::Key_1);
    waitForIdle(window, 30s, "the hotkeys check");
    if (!applied())
      throw std::runtime_error("Key 1 in the Output tab did not apply fill preset 1");
    QTest::keyClick(&window, Qt::Key_1);
    waitForIdle(window, 30s, "the hotkeys check");
    int count = 0;
    for (const auto& zone : outputSettings->fillZonesForPage(page)) {
      (void) zone;
      ++count;
    }
    int countBefore = 0;
    for (const auto& zone : before) {
      (void) zone;
      ++countBefore;
    }
    if (count != countBefore + 1)
      throw std::runtime_error("Pressing 1 twice applied the Output preset twice");
    QTest::keyClick(&window, Qt::Key_Escape);
    waitForIdle(window, 30s, "the hotkeys check");
    if (applied())
      throw std::runtime_error("Esc in the Output tab did not remove the preset just applied");
    QTest::keyClick(&window, Qt::Key_1);
    waitForIdle(window, 30s, "the hotkeys check");
    QTest::keyClick(&window, Qt::Key_Delete);
    waitForIdle(window, 30s, "the hotkeys check");
    if (applied())
      throw std::runtime_error("Del in the Output tab did not remove the preset just applied");
    QTest::keyClick(&window, Qt::Key_Escape);
    waitForIdle(window, 30s, "the hotkeys check");
    if (applied())
      throw std::runtime_error("A second Esc changed the page");
    std::cout << "output preset keys ok" << std::endl;
  }
  checkHeldPageKeysRepeat(window);
  Access::closeWithoutSaving(window);
  std::cout << "hotkeys check ok" << std::endl;
}

// Ctrl+A (1.0.55): selects every shown thumbnail; in a filtered view only the filtered pages.
void HomeScreenChecks::selectAllShown(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  settle();
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  waitForIdle(window, 30s, "the select-all check");
  QTest::keyClick(&window, Qt::Key_4, Qt::ControlModifier);
  waitForIdle(window, 30s, "the select-all check");
  auto* action = window.findChild<QAction*>("actionSelectAllThumbnails");
  if (!action)
    throw std::runtime_error("Ctrl+A action missing");
  if (action->shortcut() != QKeySequence(QKeySequence::SelectAll))
    throw std::runtime_error("action is not on Ctrl+A");
  const auto all = window.allPages();
  // Exclude 12 more pages from the size calculation and show only the excluded ones.
  std::set<PageId> excluded;
  int n = 0;
  for (const auto& p : all)
    if (n++ % 10 == 3 && excluded.size() < 12) {
      Access::session(window).stages()->pageLayoutFilter()->setUseForSize(p.id(), false);
      excluded.insert(p.id());
    }
  for (const auto& p : all)
    if (!Access::session(window).stages()->pageLayoutFilter()->useForSize(p.id()))
      excluded.insert(p.id());  // the project's own exclusions too
  Access::invalidateAllThumbnails(window);
  auto& sizeFilter = *child<QComboBox>(window, "sizeReferenceFilter");
  sizeFilter.setCurrentIndex(2);
  waitForIdle(window, 30s, "the select-all check");
  const auto shown = Access::thumbnails(window).toPageSequence().selectAll();
  std::cout << "filtered view: " << shown.size() << " of " << all.numPages() << " pages shown, "
            << Access::thumbnails(window).selectedItems().size() << " selected before Ctrl+A" << std::endl;
  if (shown != excluded)
    throw std::runtime_error("filter does not show the excluded pages");
  const PageId leader = Access::thumbnails(window).selectionLeader().id();
  action->trigger();
  waitForIdle(window, 30s, "the select-all check");
  const auto selected = Access::thumbnails(window).selectedItems();
  std::cout << "after Ctrl+A: " << selected.size() << " selected" << std::endl;
  if (selected != excluded)
    throw std::runtime_error("Ctrl+A did not select exactly the shown pages");
  if (!leader.isNull() && Access::thumbnails(window).selectionLeader().id() != leader)
    throw std::runtime_error("Ctrl+A changed the current page");
  // The selection is what "Selected pages" in an Apply dialog uses.
  if (Access::newPageSelectionAccessor(window).selectedPages() != excluded)
    throw std::runtime_error("Apply dialogs would not see the selection");
  sizeFilter.setCurrentIndex(0);
  waitForIdle(window, 30s, "the select-all check");
  action->trigger();
  waitForIdle(window, 30s, "the select-all check");
  std::cout << "unfiltered Ctrl+A: " << Access::thumbnails(window).selectedItems().size() << " selected" << std::endl;
  if (Access::thumbnails(window).selectedItems().size() != all.numPages())
    throw std::runtime_error("unfiltered Ctrl+A did not select every page");
}

// End in a size-sorted list (1.0.77): stays on the last thumbnail, also when the last pages
// are not up to date in Select Content (they used to sort to the back and jump away on a visit).
void HomeScreenChecks::endKeySorted(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  settle();
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  waitForIdle(window, 30s, "the End key check");
  auto& sortOptions = *child<QComboBox>(window, "sortOptions");
  for (int stage : {4, 5}) {
    QTest::keyClick(&window, stage == 4 ? Qt::Key_4 : Qt::Key_5, Qt::ControlModifier);
    waitForIdle(window, 30s, "the End key check");
    int height = -1;
    for (int i = 0; i < sortOptions.count(); ++i)
      if (sortOptions.itemText(i).contains("height", Qt::CaseInsensitive)
          && sortOptions.itemText(i).contains("ncreas", Qt::CaseInsensitive))
        height = i;
    if (height < 0)
      for (int i = 0; i < sortOptions.count(); ++i)
        if (sortOptions.itemText(i).contains("height", Qt::CaseInsensitive)) {
          height = i;
          break;
        }
    if (height < 0)
      throw std::runtime_error("no height sort order in stage " + std::to_string(stage));
    sortOptions.setCurrentIndex(height);
    waitForIdle(window, 30s, "the End key check");
    std::cout << "stage " << stage << " sort '" << sortOptions.currentText().toStdString() << "'" << std::endl;
    for (int press = 1; press <= 3; ++press) {
      QTest::keyClick(&window, Qt::Key_End);
      waitForIdle(window, 30s, "the End key check");
      const PageId current = Access::thumbnails(window).selectionLeader().id();
      const PageId last = Access::thumbnails(window).lastPage().id();
      const auto pages = Access::thumbnails(window).toPageSequence();
      int index = -1, i = 0;
      for (const auto& p : pages) {
        if (p.id() == current)
          index = i;
        ++i;
      }
      std::cout << "  End #" << press << ": current at " << index + 1 << " of " << pages.numPages()
                << (current == last ? " (last)" : " (NOT last)") << std::endl;
      if (current != last)
        throw std::runtime_error("End did not stay on the last thumbnail in stage " + std::to_string(stage));
    }
  }
}

// Ctrl+click on a small mark next to an existing fill zone (1.0.69): a "fill outside rectangle"
// preset leaves the text block as a hole; a speck inside the hole, close to its edge, must still
// get its own spot zone. Args: project, page file name. Every small mark within 150 px of the
// hole's corners is Ctrl+clicked; marks outside the hole are already filled and must be refused.
// 1.0.70: Shift makes a spin box arrow click, wheel notch or Up/Down key move ten steps; Paper tolerance is whole
// numbers.
void HomeScreenChecks::shiftStep(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  settle();
  waitForIdle(window, 60s, "the Shift step check");
  window.resize(1600, 1100);
  int failures = 0;
  auto expect = [&](const QString& what, double got, double want) {
    const bool ok = std::abs(got - want) < 1e-6;
    if (!ok)
      ++failures;
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what.toStdString() << ": " << got << " (expected " << want << ")"
              << std::endl;
  };
  auto wheel = [](QAbstractSpinBox* box, Qt::KeyboardModifiers mods) {
    const QPointF at(box->width() / 2., box->height() / 2.);
    QPoint notch(0, 120);
#ifdef Q_OS_MACOS
    // macOS turns Shift+wheel of a real mouse into a horizontal wheel, and QAbstractSpinBox reads it from x there.
    if (mods & Qt::ShiftModifier)
      notch = QPoint(120, 0);
#endif
    QWheelEvent event(at, box->mapToGlobal(at), QPoint(), notch, Qt::NoButton, mods, Qt::NoScrollPhase, false);
    QApplication::sendEvent(box, &event);
  };
  // Arrow click, wheel and key on a spin box in the app style, step 1 as Paper tolerance.
  {
    QDoubleSpinBox box;
    box.setRange(0, 100);
    box.setDecimals(0);
    box.setValue(20);
    box.resize(90, 24);
    box.show();
    settle();
    QStyleOptionSpinBox opt;
    opt.initFrom(&box);
    opt.subControls = QStyle::SC_All;
    opt.buttonSymbols = box.buttonSymbols();
    opt.frame = box.hasFrame();
    opt.stepEnabled = QAbstractSpinBox::StepUpEnabled | QAbstractSpinBox::StepDownEnabled;
    const QPoint up = box.style()->subControlRect(QStyle::CC_SpinBox, &opt, QStyle::SC_SpinBoxUp, &box).center();
    QTest::mouseClick(&box, Qt::LeftButton, Qt::NoModifier, up);
    expect("arrow click", box.value(), 21);
    QTest::mouseClick(&box, Qt::LeftButton, Qt::ShiftModifier, up);
    expect("Shift+arrow click", box.value(), 31);
    QTest::mouseClick(&box, Qt::LeftButton, Qt::ShiftModifier, up);
    expect("Shift+arrow click again", box.value(), 41);
    wheel(&box, Qt::NoModifier);
    expect("wheel", box.value(), 42);
    wheel(&box, Qt::ShiftModifier);
    expect("Shift+wheel", box.value(), 52);
    box.setFocus();
    QTest::keyClick(&box, Qt::Key_Up, Qt::ShiftModifier);
    expect("Shift+Up", box.value(), 62);
    QTest::keyClick(&box, Qt::Key_Down, Qt::ShiftModifier);
    expect("Shift+Down", box.value(), 52);
  }
  // The real boxes: one Shift+wheel notch moves ten single steps, a plain notch one.
  auto check = [&](QAction* stage, const char* name) {
    stage->trigger();
    waitForIdle(window, 60s, "the Shift step check");
    auto* box = window.findChild<QDoubleSpinBox*>(name);
    if (!box) {
      ++failures;
      std::cout << "  FAIL  " << name << " not found" << std::endl;
      return;
    }
    if (!box->isEnabled()) {
      std::cout << "  skip  " << name << " is disabled here" << std::endl;
      return;
    }
    const double step = box->singleStep(), start = box->value();
    box->setValue(start);
    wheel(box, Qt::NoModifier);
    const double one = box->value() - start;
    box->setValue(start);
    wheel(box, Qt::ShiftModifier);
    const double ten = box->value() - start;
    std::cout << "  " << name << ": step " << step << ", plain " << one << ", Shift " << ten << std::endl;
    expect(QString(name) + " plain notch", one, std::min(step, box->maximum() - start));
    expect(QString(name) + " Shift notch", ten, std::min(10 * step, box->maximum() - start));
    box->setValue(start);
    waitForIdle(window, 60s, "the Shift step check");
  };
  check(child<QAction>(window, "actionSwitchFilter3"), "angleSpinBox");
  check(child<QAction>(window, "actionSwitchFilter3"), "obliqueSpinBox");
  check(child<QAction>(window, "actionSwitchFilter4"), "trimTopSpinBox");
  check(child<QAction>(window, "actionSwitchFilter5"), "topMarginSpinBox");
  child<QAction>(window, "actionSwitchFilter6")->trigger();
  waitForIdle(window, 60s, "the Shift step check");
  if (auto* tolerance = window.findChild<QDoubleSpinBox*>("paperToleranceSpin"))
    expect("Output Paper tolerance decimals", tolerance->decimals(), 0);
  else {
    ++failures;
    std::cout << "  FAIL  paperToleranceSpin not found" << std::endl;
  }
  {
    DefaultParamsDialog dialog(&window);
    auto* tolerance = dialog.findChild<QDoubleSpinBox*>("paperToleranceSpin");
    if (tolerance)
      expect("Default parameters Paper tolerance decimals", tolerance->decimals(), 0);
    else {
      ++failures;
      std::cout << "  FAIL  default paperToleranceSpin not found" << std::endl;
    }
  }
  if (failures)
    throw std::runtime_error(std::to_string(failures) + " Shift step checks failed");
  std::cout << "Shift step: all checks passed" << std::endl;
}

// Tab order (1.0.93): in every stage panel Tab follows reading order (rows top to bottom, left to
// right), the panel's stops sit together in the window's chain, and the thumbnails come after it.
void HomeScreenChecks::tabOrder(MainWindow& window, const QString& path, int pageIndex) {
  window.resize(1400, 900);
  window.show();
  window.openProject(path);
  settle();
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  waitForIdle(window, 60s, "the tab order check");
  Access::goToPage(window, window.allPages().pageAt(pageIndex).id());
  waitForIdle(window, 60s, "the tab order check");
  auto* filterList = child<StageListView>(window, "filterList");
  auto* thumbView = child<QGraphicsView>(window, "thumbView");
  auto* thumbnailsDock = child<QDockWidget>(window, "thumbnailsDockWidget");
  auto composite = [](QWidget* w, QWidget* root) {
    for (QWidget* p = w->parentWidget(); p && p != root; p = p->parentWidget())
      if (qobject_cast<QAbstractItemView*>(p) || qobject_cast<QAbstractSpinBox*>(p) || qobject_cast<QComboBox*>(p))
        return true;
    return false;
  };
  int problems = 0;
  for (int stage = 1; stage <= 6; ++stage) {
    QTest::keyClick(&window, Qt::Key(Qt::Key_0 + stage), Qt::ControlModifier);
    waitForIdle(window, 60s, "the tab order check");
    QWidget* panel = Access::optionsWidget(window);
    if (!panel)
      throw std::runtime_error("no panel in stage " + std::to_string(stage));
    // The window's chain from the stage list, as Tab walks it.
    std::vector<QWidget*> chain;
    QWidget* w = filterList;
    for (int n = 0; n < 5000; ++n) {
      w = w->nextInFocusChain();
      if (!w || w == filterList)
        break;
      if (!(w->focusPolicy() & Qt::TabFocus) || !w->isVisibleTo(&window))
        continue;
      chain.push_back(w);
    }
    std::vector<QWidget*> stops;
    int firstPanel = -1, lastPanel = -1, firstThumb = -1;
    for (int i = 0; i < int(chain.size()); ++i) {
      QWidget* c = chain[i];
      if (panel->isAncestorOf(c) && !composite(c, panel)) {
        if (firstPanel < 0)
          firstPanel = i;
        lastPanel = i;
        stops.push_back(c);
      } else if (firstThumb < 0 && thumbView && (c == thumbView || thumbnailsDock->isAncestorOf(c)))
        firstThumb = i;
    }
    int stageProblems = 0;
    for (int i = firstPanel; i >= 0 && i <= lastPanel; ++i)
      if (!panel->isAncestorOf(chain[i])) {
        ++stageProblems;
        std::cout << "  stage " << stage << ": " << chain[i]->metaObject()->className() << " '"
                  << chain[i]->objectName().toStdString() << "' sits between the panel's stops" << std::endl;
      }
    if (firstThumb >= 0 && firstThumb < firstPanel) {
      ++stageProblems;
      std::cout << "  stage " << stage << ": thumbnails come before the panel" << std::endl;
    }
    const int tolerance = std::max(4, panel->fontMetrics().height() / 2);
    auto at = [&](QWidget* c) {
      const QPoint p = c->mapTo(panel, QPoint(0, 0));
      return QPoint(p.x(), p.y() + c->height() / 2);
    };
    auto name = [](QWidget* c) {
      const QString text = qobject_cast<QAbstractButton*>(c) ? qobject_cast<QAbstractButton*>(c)->text() : QString();
      return (c->objectName().isEmpty() ? QString(c->metaObject()->className()) : c->objectName())
             + (text.isEmpty() ? QString() : " \"" + text + "\"");
    };
    QStringList walk;
    for (QWidget* c : stops)
      walk << name(c);
    for (size_t i = 1; i < stops.size(); ++i) {
      const QPoint a = at(stops[i - 1]), b = at(stops[i]);
      const bool backwards = b.y() < a.y() - tolerance || (std::abs(b.y() - a.y()) <= tolerance && b.x() < a.x());
      if (backwards) {
        ++stageProblems;
        std::cout << "  stage " << stage << ": " << name(stops[i - 1]).toStdString() << " -> "
                  << name(stops[i]).toStdString() << " goes back" << std::endl;
      }
    }
    std::cout << "stage " << stage << ": " << stops.size() << " stops, " << stageProblems << " problems" << std::endl;
    if (qEnvironmentVariableIsSet("STA_TAB_ORDER_LIST"))
      std::cout << "  " << walk.join(" | ").toStdString() << std::endl;
    problems += stageProblems;
  }
  Access::closeWithoutSaving(window);
  if (problems)
    throw std::runtime_error(std::to_string(problems) + " tab order problems");
  std::cout << "tab order ok" << std::endl;
}

// A point in the gap in front of thumbnail index, in scene coordinates: the space between it and the thumbnail
// before it when both are in one row or one column; when index starts a new row of a grid, the leading quarter of
// the thumbnail, which counts as the gap in front of it (1.0.84).
static QPointF gapInFrontOf(const std::vector<std::pair<PageInfo, QRectF>>& rects, int index) {
  const QRectF& previous = rects[size_t(index) - 1].second;
  const QRectF& current = rects[size_t(index)].second;
  const bool sameRow = std::abs(previous.top() - current.top()) < 2;
  if (sameRow) {
    return QPointF((previous.right() + current.left()) / 2, current.center().y());
  }
  const bool sameColumn = std::abs(previous.left() - current.left()) < 2;
  if (sameColumn) {
    return QPointF(current.center().x(), (previous.bottom() + current.top()) / 2);
  }
  return QPointF(current.left() + current.width() / 8, current.center().y());
}

// A point fraction of the way through thumbnail index along the axis its gaps run on: across the row when it shares
// the row with others (gaps left and right), down the column otherwise (gaps above and below).
static QPointF alongThumbnail(const std::vector<std::pair<PageInfo, QRectF>>& rects, int index, double fraction) {
  const QRectF& rect = rects[size_t(index)].second;
  bool sideBySide = false;
  for (size_t other = 0; other < rects.size(); ++other) {
    if (other != size_t(index) && std::abs(rects[other].second.top() - rect.top()) < 2) {
      sideBySide = true;
    }
  }
  if (sideBySide) {
    return QPointF(rect.left() + rect.width() * fraction, rect.center().y());
  }
  return QPointF(rect.center().x(), rect.top() + rect.height() * fraction);
}

// Inserting several files before or after a page keeps them in name order (1.0.46: two files
// inserted before a page came out as page-002, page-001).
// Drag and drop in the thumbnails (1.0.81). The drag itself cannot run off screen, so the
// drag events are sent to the list as Qt would: a thumbnail dropped in a gap moves its scan,
// image files dropped in a gap are inserted there, a drop on a thumbnail or in a sorted list
// is refused, and the saved project keeps the new order.
void HomeScreenChecks::thumbnailDragDrop(MainWindow& window, const QString& path) {
  const QString dir = QFileInfo(path).absolutePath() + "/dnd-files";
  QDir(dir).removeRecursively();
  QDir().mkpath(dir);
  auto make = [&](const QString& name) {
    QImage img(400, 600, QImage::Format_RGB32);
    img.fill(Qt::white);
    img.setDotsPerMeterX(11811);
    img.setDotsPerMeterY(11811);
    require(img.save(dir + "/" + name), "cannot write " + name.toStdString());
    return dir + "/" + name;
  };
  const QString f1 = make("dnd-001.png"), f2 = make("dnd-002.png");
  require(QFileInfo::exists(path), "project file not found: " + path.toStdString());
  window.resize(1200, 900);
  window.show();
  window.openProject(path);
  settle();
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  waitForIdle(window, 30s, "the drag and drop check");
  QTest::keyClick(&window, Qt::Key_4, Qt::ControlModifier);
  waitForIdle(window, 30s, "the drag and drop check");
  auto* dd = Access::thumbDragDrop(window);
  require(dd != nullptr, "drag and drop not set up");
  auto& thumbView = *child<QGraphicsView>(window, "thumbView");
  auto& sortOptions = *child<QComboBox>(window, "sortOptions");
  auto* viewport = thumbView.viewport();
  require(viewport->acceptDrops(), "thumbnail list does not accept drops");
  auto names = [&] {
    QStringList out;
    for (const PageInfo& p : Access::session(window).pages()->toPageSequence(IMAGE_VIEW))
      out << QFileInfo(p.imageId().filePath()).completeBaseName();
    return out;
  };
  auto rects = [&] { return Access::thumbnails(window).itemSceneRects(); };
  auto toView = [&](const QPointF& scene) {
    thumbView.ensureVisible(QRectF(scene, QSizeF(1, 1)), 0, 40);
    settle();
    return QPointF(thumbView.mapFromScene(scene));
  };
  // A point in the gap in front of thumbnail i. The pane shows one column with Windows' font, but a wider font
  // (Linux, macOS) widens the docks and the thumbnails then sit two to a row, so the gap depends on the layout.
  auto gapBefore = [&](int i) { return gapInFrontOf(rects(), i); };
  auto onThumb = [&](int i) { return rects()[size_t(i)].second.center(); };
  // Gap detection.
  require(!dd->gapAt(onThumb(3)).valid, "a thumbnail counts as a drop place");
  {
    const QPointF probe = gapBefore(3);
    auto g = dd->gapAt(probe);
    if (!(g.valid && g.index == 3)) {
      const auto all = rects();
      std::cout << "gap probe at " << probe.x() << "," << probe.y() << ": valid " << g.valid << " index " << g.index
                << ", " << all.size() << " thumbnails" << std::endl;
      for (size_t i = 0; i < all.size() && i < 6; ++i)
        std::cout << "  thumbnail " << i << ": " << all[i].second.left() << "," << all[i].second.top() << " "
                  << all[i].second.width() << "x" << all[i].second.height() << std::endl;
    }
    require(g.valid && g.index == 3, "the gap in front of the fourth thumbnail was not found");
  }
  // 1.0.84: the outer quarter of a thumbnail counts as the gap next to it.
  {
    const QRectF r = rects()[3].second;
    auto top = dd->gapAt(alongThumbnail(rects(), 3, 0.1));
    require(top.valid && top.index == 3, "the top edge of a thumbnail does not count as the gap in front of it");
    auto bottom = dd->gapAt(alongThumbnail(rects(), 3, 0.9));
    require(bottom.valid && bottom.index == 4, "the bottom edge of a thumbnail does not count as the gap after it");
    require(!dd->gapAt(alongThumbnail(rects(), 3, 0.4)).valid, "the middle of a thumbnail accepts a drop");
    std::cout << "edge bands: thumbnail " << r.height() << " px tall, top and bottom bands accepted, middle refused"
              << std::endl;
  }
  // 1.0.85: in front of the first thumbnail too.
  {
    auto g = dd->gapAt(alongThumbnail(rects(), 0, 0.1));
    require(g.valid && g.index == 0, "the top edge of the first thumbnail does not count as the place in front of it");
  }
  // Send a drag with these data at a scene point; returns whether the move/drop was accepted.
  auto send = [&](QMimeData* mime, const QPointF& scene, Qt::DropAction action, bool drop) {
    const QPointF at = toView(scene);
    QDragEnterEvent enter(at.toPoint(), action, mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &enter);
    QDragMoveEvent move(at.toPoint(), action, mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &move);
    bool ok = move.isAccepted();
    if (drop) {
      QDropEvent d(at, action, mime, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(viewport, &d);
      ok = d.isAccepted();
    } else {
      QDragLeaveEvent leave;
      QApplication::sendEvent(viewport, &leave);
    }
    settle();  // the drop is carried out on a zero-delay timer
    return ok;
  };
  // External files: refused on a thumbnail, accepted in a gap.
  const QStringList start = names();
  {
    QMimeData mime;
    mime.setUrls({QUrl::fromLocalFile(f2), QUrl::fromLocalFile(f1)});
    require(!send(&mime, onThumb(3), Qt::CopyAction, true), "files dropped on a thumbnail were accepted");
    require(names() == start, "a refused drop changed the pages");
    require(send(&mime, gapBefore(3), Qt::CopyAction, true), "files dropped in a gap were refused");
    waitUntil([&] { return names().size() == start.size() + 2; }, 10s, "the dropped files to be inserted");
  }
  {
    const QStringList got = names();
    std::cout << "after file drop: " << got.mid(1, 5).join(", ").toStdString() << std::endl;
    require(got.size() == start.size() + 2 && got.mid(3, 2) == QStringList({"dnd-001", "dnd-002"}) && got[2] == start[2]
                && got[5] == start[3],
            "dropped files are not in the gap, in name order");
  }
  {
    QMimeData mime;
    mime.setUrls({QUrl::fromLocalFile(f1)});
    require(!send(&mime, gapBefore(2), Qt::CopyAction, false), "a file already in the project was accepted");
  }
  // Moving: the scan of thumbnail 8 into the gap in front of thumbnail 1.
  const QStringList beforeMove = names();
  const PageInfo moving = rects()[8].first;
  dd->setDraggingForTest({moving.imageId()});
  {
    auto* mime = new QMimeData;
    mime->setData("application/x-scantailor-alternative-thumbnail-move", "1");
    require(!send(mime, onThumb(4), Qt::MoveAction, false), "a thumbnail could be dropped on a thumbnail");
    require(send(mime, gapBefore(1), Qt::MoveAction, true), "a thumbnail dropped in a gap was refused");
    delete mime;
  }
  dd->setDraggingForTest({});
  QStringList want = beforeMove;
  want.removeAt(8);
  want.insert(1, beforeMove[8]);
  waitUntil([&] { return names() == want; }, 10s, "the moved scan to reach its gap");
  waitForIdle(window, 30s, "the drag and drop check");
  {
    const QStringList got = names();
    std::cout << "after move: " << got.mid(0, 4).join(", ").toStdString() << std::endl;
    require(got == want, "the moved scan is not in the gap");
    QStringList shown;
    for (const auto& r : rects())
      shown << QFileInfo(r.first.imageId().filePath()).completeBaseName();
    QStringList unique;
    for (const auto& s : shown)
      if (unique.isEmpty() || unique.back() != s)
        unique << s;
    require(unique == want, "the thumbnails do not show the new order");
  }
  // 1.0.85: a page dropped on the top edge of the first thumbnail becomes the first page.
  {
    const QStringList before = names();
    const PageInfo last = rects()[6].first;
    dd->setDraggingForTest({last.imageId()});
    auto* mime = new QMimeData;
    mime->setData("application/x-scantailor-alternative-thumbnail-move", "1");
    require(send(mime, alongThumbnail(rects(), 0, 0.1), Qt::MoveAction, true),
            "a drop in front of the first page was refused");
    delete mime;
    dd->setDraggingForTest({});
    const QString movedName = QFileInfo(last.imageId().filePath()).completeBaseName();
    waitUntil([&] { return names().first() == movedName; }, 10s, "the moved page to become the first page");
    waitForIdle(window, 30s, "the drag and drop check");
    const QStringList got = names();
    std::cout << "move to the front: " << got.mid(0, 3).join(", ").toStdString() << std::endl;
    require(got.first() == QFileInfo(last.imageId().filePath()).completeBaseName(),
            "the page did not become the first page");
  }
  // The saved project keeps the order.
  {
    auto& session = Access::session(window);
    ProjectWriter writer(session.pages(), session.selectedPage(), session.fileNames());
    const QByteArray bytes = writer.toBytes(session.projectFile(), session.stages()->filters());
    QDomDocument doc;
    require(bool(doc.setContent(bytes)), "saved project is not XML");
    ProjectReader reader(doc, session.projectFile());
    require(reader.success(), "saved project cannot be read");
    QStringList saved;
    for (const PageInfo& p : reader.pages()->toPageSequence(IMAGE_VIEW))
      saved << QFileInfo(p.imageId().filePath()).completeBaseName();
    require(saved == names(), "the saved project does not keep the new order");
  }
  // A sorted list refuses both.
  if (sortOptions.count() > 1) {
    sortOptions.setCurrentIndex(1);
    waitForIdle(window, 30s, "the drag and drop check");
    QMimeData mime;
    mime.setUrls({QUrl::fromLocalFile(make("dnd-003.png"))});
    require(!send(&mime, gapBefore(2), Qt::CopyAction, true), "a drop in a sorted list was accepted");
    sortOptions.setCurrentIndex(0);
    waitForIdle(window, 30s, "the drag and drop check");
  }
  // 1.0.82: the Create comic book window counts again after a change, and a page dropped on a
  // cover slot becomes that cover and leaves the project.
  {
    Access::comicExporter(window).showDialog();
    ComicBookDialog* comic = nullptr;
    waitUntil(
        [&] {
          comic = Access::comicExporter(window).dialog();
          return comic && comic->isVisible();
        },
        10s, "the comic book window");
    require(comic && comic->isVisible(), "comic book window did not open");
    const int pagesBefore = int(ComicAccess::pageFiles(*comic).size());
    const PageInfo cover = rects()[2].first;
    const QString coverFile = cover.imageId().filePath();
    require(ThumbnailDragDrop::pageFromMimeData(ThumbnailDragDrop::pageMimeData(cover.id())) == cover.id(),
            "page drag data does not round-trip");
    require(comic->pageToCover(1, ThumbnailDragDrop::pageMimeData(cover.id())),
            "a dropped page did not become the cover");
    waitForIdle(window, 30s, "the drag and drop check");
    std::cout << "cover drop: inner front cover " << QFileInfo(comic->settings().covers[1]).fileName().toStdString()
              << ", pages " << pagesBefore << " -> " << ComicAccess::pageFiles(*comic).size() << std::endl;
    require(comic->settings().covers[1] == coverFile, "the cover is not the page's scan file");
    require(!names().contains(QFileInfo(coverFile).completeBaseName()), "the page is still in the project");
    require(int(ComicAccess::pageFiles(*comic).size()) == pagesBefore - 1, "the comic still counts the page");
    // 1.0.85: two selected pages onto the inner back cover fill it and the empty back cover after it.
    {
      std::vector<PageInfo> jpgs;
      for (const auto& r : rects())
        if (r.first.imageId().filePath().endsWith(".jpg", Qt::CaseInsensitive) && jpgs.size() < 2)
          jpgs.push_back(r.first);
      require(jpgs.size() == 2, "no two JPG pages");
      const PageInfo a = jpgs[0], b = jpgs[1];
      const QString fa = a.imageId().filePath(), fb = b.imageId().filePath();
      require(comic->settings().covers[2].isEmpty() && comic->settings().covers[3].isEmpty(),
              "test expects empty back covers");
      const bool placed = comic->pageToCover(
          2, ThumbnailDragDrop::pageMimeData(a.id()) + "\n\n" + ThumbnailDragDrop::pageMimeData(b.id()));
      for (auto* w : QApplication::topLevelWidgets())
        if (qobject_cast<QMessageBox*>(w) && w->isVisible())
          w->close();
      std::cout << "cover notes: " << comic->m_coverProblems.join(" / ").toStdString() << std::endl;
      require(placed, "two dropped pages did not become covers");
      waitForIdle(window, 30s, "the drag and drop check");
      std::cout << "two pages to covers: " << QFileInfo(comic->settings().covers[2]).fileName().toStdString() << ", "
                << QFileInfo(comic->settings().covers[3]).fileName().toStdString() << std::endl;
      require(comic->settings().covers[2] == fa && comic->settings().covers[3] == fb,
              "the second page did not go onto the next empty cover slot");
      require(
          !names().contains(QFileInfo(fa).completeBaseName()) && !names().contains(QFileInfo(fb).completeBaseName()),
          "the pages are still in the project");
    }
    // A move refreshes the window's count by itself.
    ComicAccess::setNotCurrentCount(*comic, -99);
    dd->setDraggingForTest({rects()[5].first.imageId()});
    {
      auto* mime = new QMimeData;
      mime->setData("application/x-scantailor-alternative-thumbnail-move", "1");
      require(send(mime, gapBefore(1), Qt::MoveAction, true), "move refused");
      delete mime;
    }
    dd->setDraggingForTest({});
    waitForIdle(window, 30s, "the drag and drop check");
    holdFor(1200ms, "the comic window recounts after its debounce");
    std::cout << "comic window not-up-to-date count after a move: " << ComicAccess::notCurrentCount(*comic)
              << std::endl;
    require(ComicAccess::notCurrentCount(*comic) != -99, "the comic book window did not count again after a change");
    comic->close();
    settle();
  }
  std::cout << "thumbnail drag and drop checks passed" << std::endl;
  Access::closeWithoutSaving(window);
}

// The File menu as drawn, and its entries (1.0.94: one divider looked different).
static int fileMenuShot(const QStringList& args) {
  if (qEnvironmentVariable("STA_SCHEME") == "light")
    ColorSchemeManager::instance().setColorScheme(LightColorScheme());
  MainWindow window;
  window.resize(1200, 800);
  window.show();
  settle();
  QMenu* menu = window.findChild<QMenu*>("menuFile");
  if (!menu)
    return 1;
  menu->popup(window.mapToGlobal(QPoint(10, 30)));
  settle();
  for (QAction* a : menu->actions())
    std::cout << (a->isSeparator() ? "----" : a->text().toStdString()) << (a->isVisible() ? "" : " (hidden)")
              << "  geometry y=" << menu->actionGeometry(a).y() << " h=" << menu->actionGeometry(a).height()
              << std::endl;
  const QImage shot = menu->grab().toImage();
  shot.save(args[2]);
  // Every divider is one screen pixel high, whatever the display scale (1.0.94).
  const qreal dpr = shot.devicePixelRatio();
  const int x = shot.width() - int(14 * dpr);
  int bad = 0;
  for (QAction* a : menu->actions()) {
    if (!a->isSeparator() || !a->isVisible())
      continue;
    const QRect g = menu->actionGeometry(a);
    int lineRows = 0;
    const QRgb bg = shot.pixel(x, std::max(0, int(g.top() * dpr) - 3));
    for (int y = std::max(0, int(g.top() * dpr) - 2); y <= std::min(shot.height() - 1, int((g.bottom() + 1) * dpr) + 2);
         ++y)
      if (qGray(shot.pixel(x, y)) < qGray(bg) - 20 || qGray(shot.pixel(x, y)) > qGray(bg) + 20)
        ++lineRows;
    std::cout << "divider at " << g.y() << ": " << lineRows << " screen rows" << std::endl;
    if (lineRows != 1)
      ++bad;
  }
  menu->hide();
  std::cout << "saved " << args[2].toStdString() << " (scale " << dpr << ")" << std::endl;
  if (bad) {
    std::cerr << bad << " dividers not one screen pixel" << std::endl;
    return 1;
  }
  std::cout << "menu dividers ok" << std::endl;
  return 0;
}

static int tabOrderMode(const QStringList& args) {
  return scenario::runWithWindow([&](MainWindow& window) {
    HomeScreenChecks::tabOrder(window, args[2], args.size() == 4 ? args[3].toInt() : 20);
  });
}

void scenario::registerNavigationModes(std::vector<ScenarioMode>& modes) {
  modes.push_back(windowMode("--hotkeys-project", &HomeScreenChecks::hotkeys));
  modes.push_back({"--file-menu-shot", 1, 1, "<png>", fileMenuShot});
  modes.push_back({"--tab-order-project", 1, 2, "<project> [<page index>]", tabOrderMode});
  modes.push_back(windowMode("--thumb-dnd-project", &HomeScreenChecks::thumbnailDragDrop));
  modes.push_back(windowMode("--end-key-project", &HomeScreenChecks::endKeySorted));
  modes.push_back(windowMode("--select-all-project", &HomeScreenChecks::selectAllShown));
  modes.push_back(windowMode("--shift-step-project", &HomeScreenChecks::shiftStep));
  modes.push_back(windowMode("--wheel-project", &HomeScreenChecks::wheel));
  modes.push_back(windowMode("--navigation-project", &HomeScreenChecks::navigation));
  modes.push_back(windowMode("--sorted-endpoints", &HomeScreenChecks::sortedEndpoints));
}
