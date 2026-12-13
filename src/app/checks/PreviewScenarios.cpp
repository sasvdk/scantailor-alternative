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
using scenario::child;
using scenario::holdFor;
using scenario::pageNumbered;
using scenario::settle;
using scenario::waitForIdle;
using scenario::waitUntil;

namespace {
// True when the outcome came true within the limit. Unlike waitUntil, running out of time is an expected
// result here (a candidate click that changed nothing), so it does not throw.
bool outcomeWithin(const std::function<bool()>& outcome, std::chrono::milliseconds limit) {
  try {
    waitUntil(outcome, limit, "an outcome of a click");
    return true;
  } catch (const std::runtime_error&) {
    return false;
  }
}
}  // namespace

void HomeScreenChecks::previewMode(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  settle();
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  waitForIdle(window, 30s, "the page being processed");
  auto* imageViewFrame = child<QFrame>(window, "imageViewFrame");
  auto* filterDockWidget = child<QDockWidget>(window, "filterDockWidget");
  auto* thumbnailsDockWidget = child<QDockWidget>(window, "thumbnailsDockWidget");
  auto* previewAction = child<QAction>(window, "actionPreview");
  auto* previewFromStartAction = child<QAction>(window, "actionPreviewFromStart");
  const QList<QAction*> tools = child<QMenu>(window, "menuDebug")->actions();
  if (!tools.contains(previewAction) || !tools.contains(previewFromStartAction))
    throw std::runtime_error("Preview is not in the Tools menu");
  if (previewAction->shortcut() != QKeySequence("Ctrl+P")
      || previewFromStartAction->shortcut() != QKeySequence("Ctrl+Shift+P"))
    throw std::runtime_error("Preview shortcuts are not Ctrl+P and Ctrl+Shift+P");
  const auto all = window.allPages();
  const int count = int(all.numPages());
  const PageId start = pageNumbered(window, 37).id();
  auto outputSettings = Access::session(window).stages()->outputFilter()->settings();
  // Ctrl+P (1.0.96): the Fill zones editor alone, full screen, in the main window itself.
  const int outputIdx = Access::session(window).stages()->outputFilterIdx();
  const auto outputOptions = Access::session(window).stages()->outputFilter();
  auto zoneCount = [&](const PageId& pg) {
    int n = 0;
    for (const auto& z : outputSettings->fillZonesForPage(pg)) {
      (void) z;
      ++n;
    }
    return n;
  };
  auto leader = [&] { return Access::thumbnails(window).selectionLeader().id(); };
  auto inMode = [&] {
    return Access::fillScreenActive(window) && Access::fillScreenEditor(window)
           && Access::scheduler(window).interactiveIdle();
  };
  auto checkMode = [&](const char* what) -> output::FillZoneEditor* {
    const std::string where = std::string(" (") + what + ")";
    if (!Access::fillScreenActive(window) || !window.isFullScreen())
      throw std::runtime_error("the mode is not on or the window is not full screen" + where);
    if (window.menuBar()->isVisible() || window.QMainWindow::statusBar()->isVisible() || filterDockWidget->isVisible()
        || thumbnailsDockWidget->isVisible())
      throw std::runtime_error("the menu bar, the status bar or a panel is still shown" + where);
    if (Access::currentStageIndex(window) != outputIdx || outputOptions->lastTab() != output::TAB_FILL_ZONES)
      throw std::runtime_error("not in Output, Fill zones" + where);
    auto* editor = Access::fillScreenEditor(window);
    if (!editor)
      throw std::runtime_error("no Fill zones editor" + where);
    auto* tabs = Access::outputTabs(window);
    if (!tabs)
      throw std::runtime_error("no Output tab view" + where);
    auto* bar = tabs->findChild<QTabBar*>(QString(), Qt::FindDirectChildrenOnly);
    if (!bar || bar->isVisible())
      throw std::runtime_error("the tab bar is shown" + where);
    int bars = 0;
    for (auto* fb : imageViewFrame->findChildren<QWidget*>("namedFillBar")) {
      ++bars;
      if (fb->isVisible())
        throw std::runtime_error("the fill preset bar is shown" + where);
    }
    if (!bars)
      throw std::runtime_error("no fill preset bar was built" + where);
    const QSize w = window.size(), e = editor->size();
    if (e.width() < w.width() - 2 || e.height() < w.height() - 2)
      throw std::runtime_error("the editor does not fill the window: " + std::to_string(e.width()) + "x"
                               + std::to_string(e.height()) + " in " + std::to_string(w.width()) + "x"
                               + std::to_string(w.height()) + where);
    return editor;
  };
  auto enter = [&] {
    QTest::keyClick(&window, Qt::Key_P, Qt::ControlModifier);
    waitUntil(inMode, 60s, "Ctrl+P into the full screen Fill zones");
    waitForIdle(window, 30s, "the page being processed");
  };
  auto leave = [&](Qt::Key k, Qt::KeyboardModifiers m) {
    QTest::keyClick(&window, k, m);
    waitUntil([&] { return !Access::fillScreenActive(window); }, 10s, "leaving the full screen Fill zones");
    waitForIdle(window, 30s, "the page being processed");
  };
  scenario::activate(window);
  Access::switchStage(window, 4);
  waitForIdle(window, 30s, "the page being processed");
  Access::goToPage(window, start);
  waitForIdle(window, 30s, "the page being processed");  // Select Content
  const int stageBefore = Access::currentStageIndex(window);
  const auto tabBefore = outputOptions->lastTab();
  const bool fullBefore = window.isFullScreen(), maxBefore = window.isMaximized();
  const QRect geometryBefore = window.geometry();
  const auto frameBefore = imageViewFrame->frameShape();
  const QMargins marginsBefore = window.centralWidget()->layout()->contentsMargins();
  const bool menuBefore = window.menuBar()->isVisible(), statusBefore = window.QMainWindow::statusBar()->isVisible(),
             filterBefore = filterDockWidget->isVisible(), thumbsBefore = thumbnailsDockWidget->isVisible();
  if (stageBefore == outputIdx || !menuBefore || !statusBefore || !filterBefore || !thumbsBefore)
    throw std::runtime_error("unexpected state before Ctrl+P");
  auto restored = [&](const char* what, int stage, output::ImageViewTab tab) {
    const std::string where = std::string(" (") + what + ")";
    if (window.isFullScreen() != fullBefore || window.isMaximized() != maxBefore || window.geometry() != geometryBefore)
      throw std::runtime_error("the window state was not restored" + where);
    if (window.menuBar()->isVisible() != menuBefore || window.QMainWindow::statusBar()->isVisible() != statusBefore
        || filterDockWidget->isVisible() != filterBefore || thumbnailsDockWidget->isVisible() != thumbsBefore)
      throw std::runtime_error("the menu bar, the status bar or a panel was not restored" + where);
    if (imageViewFrame->frameShape() != frameBefore
        || window.centralWidget()->layout()->contentsMargins() != marginsBefore)
      throw std::runtime_error("the page frame or the margins around it were not restored" + where);
    if (Access::currentStageIndex(window) != stage || outputOptions->lastTab() != tab)
      throw std::runtime_error("the stage or the Output tab was not restored" + where);
  };
  // The page background: the scheme's color before, black in the mode, the same color after.
  auto sideColor = [&]() -> QColor {
    ImageViewBase* view = nullptr;
    for (auto* v : imageViewFrame->findChildren<ImageViewBase*>())
      if (v->isVisible() && v->viewport()->width() > 100)
        view = v;
    if (!view)
      throw std::runtime_error("no page view to read the background from");
    // A point beside the page: left, right, above or below it, wherever there is room.
    const QRect page = view->getOccupiedWidgetRect().toAlignedRect(), area = view->viewport()->rect();
    QPoint at(-1, -1);
    if (page.left() - area.left() > 6)
      at = QPoint(area.left() + 3, area.center().y());
    else if (area.right() - page.right() > 6)
      at = QPoint(area.right() - 3, area.center().y());
    else if (page.top() - area.top() > 6)
      at = QPoint(area.center().x(), area.top() + 3);
    else if (area.bottom() - page.bottom() > 6)
      at = QPoint(area.center().x(), area.bottom() - 3);
    if (at.x() < 0)
      throw std::runtime_error("the page fills the whole view; no background to read");
    view->viewport()->repaint();
    return view->viewport()->grab().toImage().pixelColor(at);
  };
  const QColor grayBefore = sideColor();
  enter();
  auto* editor = checkMode("Ctrl+P from Select Content");
  {
    const QColor inMode = sideColor();
    if (inMode != QColor(Qt::black))
      throw std::runtime_error("the background beside the page is not black in the mode: "
                               + inMode.name().toStdString());
    std::cout << "background beside the page: " << grayBefore.name().toStdString() << " before, "
              << inMode.name().toStdString() << " in the mode" << std::endl;
  }
  std::cout << "Ctrl+P from Select Content: full screen " << window.width() << "x" << window.height()
            << ", Output Fill zones, no menu bar, status bar or panels, no tab bar or preset bar, editor "
            << editor->width() << "x" << editor->height() << std::endl;
  // Page Down turns the page, the mode stays.
  const PageId first = leader();
  const PageId second = Access::thumbnails(window).nextPage(first).id();
  QTest::keyClick(&window, Qt::Key_PageDown);
  waitUntil([&] { return leader() == second && inMode(); }, 60s, "Page Down in the mode");
  waitForIdle(window, 30s, "the page being processed");
  editor = checkMode("after Page Down");
  std::cout << "Page Down: next page, still full screen with the bars hidden" << std::endl;
  // Quiet zones (1.0.97): arriving on a page shows no outline of the zones it has; only zones made during the visit.
  auto coloredPixels = [&](output::FillZoneEditor* ed) {
    ed->viewport()->repaint();
    const QImage shot = ed->viewport()->grab().toImage();
    int n = 0;
    for (int y = 0; y < shot.height(); ++y)
      for (int x = 0; x < shot.width(); ++x) {
        const QColor c = shot.pixelColor(x, y);
        if (std::max({c.red(), c.green(), c.blue()}) - std::min({c.red(), c.green(), c.blue()}) > 80)
          ++n;
      }
    return n;
  };
  auto expectOutlines = [&](output::FillZoneEditor* ed, bool shown, const char* what) {
    const int n = coloredPixels(ed);
    std::cout << "outline pixels " << what << ": " << n << (shown ? " (shown)" : " (none)") << std::endl;
    if (shown ? n < 60 : n > 20)
      throw std::runtime_error(std::string(shown ? "the outlines are missing " : "outlines are drawn ") + what + ": "
                               + std::to_string(n) + " colored pixels");
  };
  auto turnAndBack = [&] {
    const PageId away = Access::thumbnails(window).nextPage(second).id();
    QTest::keyClick(&window, Qt::Key_PageDown);
    waitUntil([&] { return leader() == away && inMode(); }, 60s, "Page Down away");
    waitForIdle(window, 30s, "the page being processed");
    QTest::keyClick(&window, Qt::Key_PageUp);
    waitUntil([&] { return leader() == second && inMode(); }, 60s, "Page Up back");
    waitForIdle(window, 30s, "the page being processed");
    return checkMode("after coming back");
  };
  {
    const ZoneSet savedZones = outputSettings->fillZonesForPage(second);
    expectOutlines(editor, false, "on arrival (1 existing zone)");
    {
      const auto counts = editor->quietCounts();
      if (counts.first != counts.second || counts.second != 1)
        throw std::runtime_error("on arrival the page's zone is not quiet");
    }
    // Hovering the page shows no hint over it: only the editor's notices appear there (1.0.98).
    {
      const QPointF mid(editor->viewport()->width() * .5, editor->viewport()->height() * .5);
      for (int i = 0; i < 3; ++i) {
        QMouseEvent move(QEvent::MouseMove, mid + QPointF(i * 7, i * 5), mid + QPointF(i * 7, i * 5), Qt::NoButton,
                         Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(editor->viewport(), &move);
        holdFor(30ms, "a hover hint would appear while the pointer moves");
      }
      holdFor(150ms, "a hover hint would appear after the pointer stopped");
      if (Access::fillScreenMessage(window) && Access::fillScreenMessage(window)->isVisible())
        throw std::runtime_error("a hint is shown over the page: "
                                 + Access::fillScreenMessage(window)->text().toStdString());
      std::cout << "hovering the page: no hint over it" << std::endl;
    }
    auto toW = [&](QPointF p) { return editor->imageToWidget().map(p); };
    auto send = [&](QEvent::Type type, QPointF pos, Qt::MouseButton button, Qt::MouseButtons buttons) {
      QMouseEvent event(type, pos, pos, button, buttons, Qt::ShiftModifier);
      QApplication::sendEvent(editor->viewport(), &event);
    };
    const QSizeF sz = editor->baseImage().size();
    const QPointF a(sz.width() * .35, sz.height() * .02), b(sz.width() * .55, sz.height() * .06);
    send(QEvent::MouseMove, toW(a), Qt::NoButton, Qt::NoButton);
    send(QEvent::MouseButtonPress, toW(a), Qt::LeftButton, Qt::LeftButton);
    send(QEvent::MouseMove, toW(b), Qt::NoButton, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, toW(b), Qt::LeftButton, Qt::NoButton);
    waitUntil([&] { return zoneCount(second) == 2 && inMode(); }, 10s, "the editor saving the new rectangle");
    waitForIdle(window, 30s, "the page being processed");
    output::FillZoneEditor* before = editor;
    editor = checkMode("after the rectangle");  // the page may have been built again: the new zone stays outlined,
                                                // the old one does not
    {
      const auto counts = editor->quietCounts();
      std::cout << "after drawing: editor " << (editor == before ? "kept" : "rebuilt") << ", quiet zones "
                << counts.first << " of " << counts.second << std::endl;
      if (counts.second != 2 || counts.first != 1)
        throw std::runtime_error("after drawing a new zone the old zone must be quiet and the new one not");
    }
    expectOutlines(editor, true, "after drawing a new zone");
    editor = turnAndBack();
    expectOutlines(editor, false, "back on the page (2 existing zones)");
    {
      const auto counts = editor->quietCounts();
      std::cout << "back on the page: quiet zones " << counts.first << " of " << counts.second << std::endl;
      if (counts.first != 2 || counts.second != 2)
        throw std::runtime_error("back on the page both zones must be quiet");
    }
    // As on a page of the user's (1.0.98): several margin rectangles stored the way fill presets store
    // them (output relative), plus the page's own zone. Drawing a new zone must leave all of them quiet.
    {
      ZoneSet many = savedZones;
      for (int k = 0; k < 3; ++k) {
        PropertySet props;
        auto fill = props.locateOrCreate<output::FillColorProperty>();
        fill->setColor(Qt::white);
        fill->setOutputRelative(true);
        const double top = .15 + k * .22;
        many.add(Zone(SerializableSpline(QPolygonF{QPointF(.92, top), QPointF(.97, top), QPointF(.97, top + .15),
                                                   QPointF(.92, top + .15)}),
                      props));
      }
      outputSettings->setFillZones(second, many);
      editor = turnAndBack();
      const int old = zoneCount(second);
      {
        const auto counts = editor->quietCounts();
        if (counts.first != old || counts.second != old)
          throw std::runtime_error("arriving with " + std::to_string(old) + " zones: " + std::to_string(counts.first)
                                   + " quiet");
      }
      expectOutlines(editor, false, "on arrival (4 existing zones)");
      auto toW2 = [&](QPointF p) { return editor->imageToWidget().map(p); };
      auto send2 = [&](QEvent::Type type, QPointF pos, Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, pos, pos, button, buttons, Qt::ShiftModifier);
        QApplication::sendEvent(editor->viewport(), &event);
      };
      const QSizeF sz2 = editor->baseImage().size();
      const QPointF c(sz2.width() * .30, sz2.height() * .02), d(sz2.width() * .50, sz2.height() * .06);
      send2(QEvent::MouseMove, toW2(c), Qt::NoButton, Qt::NoButton);
      send2(QEvent::MouseButtonPress, toW2(c), Qt::LeftButton, Qt::LeftButton);
      send2(QEvent::MouseMove, toW2(d), Qt::NoButton, Qt::LeftButton);
      send2(QEvent::MouseButtonRelease, toW2(d), Qt::LeftButton, Qt::NoButton);
      waitUntil([&] { return zoneCount(second) == old + 1 && inMode(); }, 10s,
                "the editor saving the new rectangle (4 zones)");
      waitForIdle(window, 30s, "the page being processed");
      editor = checkMode("after the rectangle (4 zones)");
      const auto counts = editor->quietCounts();
      std::cout << "4 existing zones, then a new one: quiet zones " << counts.first << " of " << counts.second
                << std::endl;
      if (counts.first != old || counts.second != old + 1)
        throw std::runtime_error("after drawing a new zone the 4 existing zones must stay quiet");
      expectOutlines(editor, true, "after drawing a new zone (4 existing zones)");
    }
    outputSettings->setFillZones(second, savedZones);
    editor = turnAndBack();  // the page as before
    if (zoneCount(second) != 1)
      throw std::runtime_error("the page was not put back to its one zone");
  }
  // A Shift-drag in the top margin draws a rectangle; Backspace right after removes it.
  const QSizeF size = editor->baseImage().size();
  auto toWidget = [&](QPointF p) { return editor->imageToWidget().map(p); };
  auto sendMouse = [&](QEvent::Type type, QPointF pos, Qt::MouseButton button, Qt::MouseButtons buttons,
                       Qt::KeyboardModifiers mods) {
    QMouseEvent event(type, pos, pos, button, buttons, mods);
    QApplication::sendEvent(editor->viewport(), &event);
  };
  auto hover = [&](QPointF imagePoint) {
    const QPointF pos = toWidget(imagePoint);
    sendMouse(QEvent::MouseMove, pos, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
  };
  auto click = [&](QPointF imagePoint, Qt::KeyboardModifiers mods = Qt::NoModifier) {
    const QPointF pos = toWidget(imagePoint);
    hover(imagePoint);
    sendMouse(QEvent::MouseButtonPress, pos, Qt::LeftButton, Qt::LeftButton, mods);
    sendMouse(QEvent::MouseButtonRelease, pos, Qt::LeftButton, Qt::NoButton, mods);
  };
  const int zones0 = zoneCount(second);
  {
    const QPointF a(size.width() * .35, size.height() * .02), b(size.width() * .55, size.height() * .06);
    hover(a);
    sendMouse(QEvent::MouseButtonPress, toWidget(a), Qt::LeftButton, Qt::LeftButton, Qt::ShiftModifier);
    sendMouse(QEvent::MouseMove, toWidget(b), Qt::NoButton, Qt::LeftButton, Qt::ShiftModifier);
    sendMouse(QEvent::MouseButtonRelease, toWidget(b), Qt::LeftButton, Qt::NoButton, Qt::ShiftModifier);
    waitUntil([&] { return zoneCount(second) == zones0 + 1; }, 10s, "the editor saving the rectangle");
    // The save processes the page again and builds a new editor; a user presses Backspace after that,
    // so the new editor must still know which zone was just drawn.
    waitForIdle(window, 30s, "the page being processed");
    editor = checkMode("after the Shift-drag");
    QTest::keyClick(editor->viewport(), Qt::Key_Backspace);
    waitUntil([&] { return zoneCount(second) == zones0; }, 10s, "Backspace removing the new rectangle");
    std::cout << "Shift-drag: fill zones " << zones0 << " -> " << zones0 + 1 << " (saved); Backspace: back to "
              << zones0 << std::endl;
  }
  // A Ctrl-click that is refused says why over the page (the status bar is hidden).
  {
    auto* label = Access::fillScreenMessage(window);
    if (!label)
      throw std::runtime_error("no message label");
    std::vector<QPointF> candidates{QPointF(3, 3)};
    waitUntil(inMode, 20s, "the page after the edits");
    editor = checkMode("before the Ctrl-clicks");
    const QImage base = editor->baseImage();
    for (int y = int(size.height() * .2); y < int(size.height() * .8) && candidates.size() < 40;
         y += std::max(8, int(size.height() / 60)))
      for (int x = int(size.width() * .1); x < int(size.width() * .9) && candidates.size() < 40;
           x += std::max(8, int(size.width() / 60)))
        if (qGray(base.pixel(x, y)) < 90)
          candidates.push_back(QPointF(x, y));
    QString refusal;
    for (const QPointF& spot : candidates) {
      waitUntil(inMode, 20s, "the page after an edit");
      editor = checkMode("before a Ctrl-click");  // an edit can rebuild the page
      label->hide();
      window.QMainWindow::statusBar()->clearMessage();
      const QPointF pos = toWidget(spot);
      QTest::mouseMove(editor->viewport(), pos.toPoint());
      if (!editor->viewport()->underMouse())
        editor->viewport()->setAttribute(Qt::WA_UnderMouse, true);  // offscreen: no real pointer
      const int before = zoneCount(second);
      click(spot, Qt::ControlModifier);
      bool added = false;
      outcomeWithin(
          [&] {
            if (label->isVisible() && label->text().contains("mark")) {
              refusal = label->text();
              return true;
            }
            added = zoneCount(second) != before;
            return added;
          },
          4s);
      if (!refusal.isEmpty())
        break;
      if (added) {
        waitUntil(inMode, 20s, "the page after a speck zone");
        editor = checkMode("after a speck zone");
        QTest::keyClick(editor->viewport(), Qt::Key_Backspace);
        waitUntil([&] { return zoneCount(second) == zones0; }, 10s, "removing a speck zone");
      }
    }
    if (refusal.isEmpty())
      throw std::runtime_error("no refused Ctrl-click showed its reason over the page");
    const QRect box = label->geometry();
    const int frameWidth = imageViewFrame->width();
    if (label->parentWidget() != imageViewFrame || std::abs(box.center().x() - frameWidth / 2) > 3
        || box.bottom() > imageViewFrame->height() || box.top() < imageViewFrame->height() / 2)
      throw std::runtime_error("the message is not at the bottom center of the page area");
    if (!label->testAttribute(Qt::WA_TransparentForMouseEvents))
      throw std::runtime_error("the message takes mouse clicks");
    std::cout << "Ctrl-click refused: \"" << refusal.toStdString() << "\" shown over the page" << std::endl;
    holdFor(3800ms, "the refusal message hides after 3.5 seconds");
    if (label->isVisible())
      throw std::runtime_error("the message did not go away after 3.5 seconds");
  }
  // Esc cancels a polygon in progress and the mode stays; the next Esc leaves.
  {
    waitUntil(inMode, 20s, "the page before the polygon");
    editor = checkMode("before the polygon");
    const int zonesNow = zoneCount(second);
    click(QPointF(size.width() * .2, size.height() * .02));
    click(QPointF(size.width() * .3, size.height() * .02));
    if (!editor->escapeWanted())
      throw std::runtime_error("two clicks did not start a polygon");
    QTest::keyClick(&window, Qt::Key_Escape);
    settle();
    if (!Access::fillScreenActive(window) || !window.isFullScreen())
      throw std::runtime_error("Esc left the mode while a polygon was being drawn");
    if (editor->escapeWanted() || zoneCount(second) != zonesNow)
      throw std::runtime_error("Esc did not cancel the polygon");
    checkMode("after Esc cancelled a polygon");
    std::cout << "Esc while drawing a polygon: polygon cancelled, mode still on" << std::endl;
  }
  leave(Qt::Key_Escape, Qt::NoModifier);
  restored("after Esc", stageBefore, tabBefore);
  {
    const QColor after = sideColor();
    if (after != grayBefore)
      throw std::runtime_error("the background beside the page is " + after.name().toStdString()
                               + " after leaving, not " + grayBefore.name().toStdString());
    std::cout << "background beside the page after Esc: " << after.name().toStdString() << std::endl;
  }
  if (leader() != second)
    throw std::runtime_error("the page last seen is not the selected page after leaving");
  std::cout << "Esc: window state, menu bar, status bar, panels, stage and Output tab as before; the page last seen "
               "is selected"
            << std::endl;
  // Ctrl+P twice.
  enter();
  checkMode("second entry");
  leave(Qt::Key_P, Qt::ControlModifier);
  restored("after Ctrl+P twice", stageBefore, tabBefore);
  std::cout << "Ctrl+P twice: entered and left, everything as before" << std::endl;
  // Another stage (Ctrl+3) ends the mode and shows that stage with the window as it was.
  enter();
  checkMode("entry before Ctrl+3");
  QTest::keyClick(&window, Qt::Key_3, Qt::ControlModifier);
  waitUntil([&] { return !Access::fillScreenActive(window); }, 10s, "Ctrl+3 ending the mode");
  waitForIdle(window, 30s, "the page being processed");
  {
    const int deskew = Access::currentStageIndex(window);
    if (deskew == outputIdx)
      throw std::runtime_error("Ctrl+3 did not switch the stage");
    restored("after Ctrl+3", deskew, tabBefore);
  }
  Access::switchStage(window, 4);
  waitForIdle(window, 30s, "the page being processed");
  std::cout << "Ctrl+3 in the mode: the mode ends, Deskew is shown with the window as it was" << std::endl;
  // From Output, Fill zones: nothing is rebuilt.
  Access::switchStage(window, 6);
  waitForIdle(window, 30s, "the page being processed");
  QTest::keyClick(&window, Qt::Key_3, Qt::AltModifier);
  waitForIdle(window, 30s, "the page being processed");
  if (outputOptions->lastTab() != output::TAB_FILL_ZONES || !Access::fillScreenEditor(window))
    throw std::runtime_error("Alt+3 did not open Fill zones");
  {
    auto* before = Access::fillScreenEditor(window);
    QTest::keyClick(&window, Qt::Key_P, Qt::ControlModifier);
    waitUntil([&] { return Access::fillScreenActive(window); }, 10s, "entering from Fill zones");
    waitForIdle(window, 30s, "the page being processed");
    if (Access::fillScreenEditor(window) != before)
      throw std::runtime_error("entering from Output, Fill zones rebuilt the page");
    checkMode("from Output, Fill zones");
    expectOutlines(Access::fillScreenEditor(window), false, "in the mode, entered from Output, Fill zones");
    QTest::keyClick(&window, Qt::Key_P, Qt::ControlModifier);
    waitUntil([&] { return !Access::fillScreenActive(window); }, 10s, "leaving to Fill zones");
    waitForIdle(window, 30s, "the page being processed");
    if (Access::fillScreenEditor(window) != before || Access::currentStageIndex(window) != outputIdx
        || outputOptions->lastTab() != output::TAB_FILL_ZONES)
      throw std::runtime_error("leaving to Output, Fill zones rebuilt the page or changed the tab");
    auto* tabs = Access::outputTabs(window);
    auto* bar = tabs->findChild<QTabBar*>(QString(), Qt::FindDirectChildrenOnly);
    if (!bar->isVisible())
      throw std::runtime_error("the tab bar did not come back");
    for (auto* fb : imageViewFrame->findChildren<QWidget*>("namedFillBar"))
      if (!fb->isVisible())
        throw std::runtime_error("the preset bar did not come back");
    if (window.isFullScreen() || !window.menuBar()->isVisible() || !thumbnailsDockWidget->isVisible())
      throw std::runtime_error("the window did not come back");
    expectOutlines(Access::fillScreenEditor(window), true, "in the normal Fill zones tab after the mode");
    std::cout << "From Output, Fill zones: same page widgets before and after, bars back" << std::endl;
  }
  // Ctrl+Shift+P: the rendered pages, read only.
  previewFromStartAction->trigger();
  waitUntil([&] { return Access::preview(window) != nullptr; }, 10s, "the preview window to open");
  PagePreviewWindow* preview = Access::preview(window);
  if (!preview)
    throw std::runtime_error("Ctrl+Shift+P opened no preview");
  if (!(preview->windowState() & Qt::WindowFullScreen))
    throw std::runtime_error("preview is not full screen");
  if (int(preview->items().size()) != count)
    throw std::runtime_error("Ctrl+Shift+P preview does not hold every page (or holds covers)");
  if (preview->currentIndex() != 0 || preview->currentItem().page != all.pageAt(0).id())
    throw std::runtime_error("Ctrl+Shift+P did not start at the first page");
  std::cout << "Ctrl+Shift+P: " << preview->items().size() << " pages, starts at "
            << preview->currentItem().label.toStdString() << std::endl;
  auto key = [&](Qt::Key k, Qt::KeyboardModifiers m = Qt::NoModifier) {
    QTest::keyClick(preview, k, m);
    settle();
  };
  key(Qt::Key_PageDown);
  if (preview->currentIndex() != 1)
    throw std::runtime_error("Page Down");
  key(Qt::Key_PageUp);
  if (preview->currentIndex() != 0)
    throw std::runtime_error("Page Up");
  key(Qt::Key_PageUp);
  if (preview->currentIndex() != 0)
    throw std::runtime_error("Page Up before the first page");
  key(Qt::Key_End);
  if (preview->currentIndex() != count - 1)
    throw std::runtime_error("End");
  key(Qt::Key_Home);
  if (preview->currentIndex() != 0)
    throw std::runtime_error("Home");
  key(Qt::Key_End);
  {
    QWheelEvent up(QPointF(50, 50), QPointF(50, 50), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
                   Qt::NoScrollPhase, false);
    QApplication::sendEvent(preview, &up);
  }
  if (preview->currentIndex() != count - 2)
    throw std::runtime_error("wheel up");
  {
    QWheelEvent down(QPointF(50, 50), QPointF(50, 50), QPoint(), QPoint(0, -240), Qt::NoButton, Qt::NoModifier,
                     Qt::NoScrollPhase, false);
    QApplication::sendEvent(preview, &down);
  }
  if (preview->currentIndex() != count - 1)
    throw std::runtime_error("wheel down");
  auto goTo = [&](int number, Qt::KeyboardModifiers m) {
    bool answered = false;
    QTimer::singleShot(150, [&] {
      if (auto* d = qobject_cast<QInputDialog*>(QApplication::activeModalWidget())) {
        d->setIntValue(number);
        d->accept();
        answered = true;
      }
    });
    key(Qt::Key_G, m);
    waitUntil([&] { return answered; }, 3s, "Go To Page dialog");
    settle();
    if (preview->currentIndex() != number - 1)
      throw std::runtime_error("Go to page");
  };
  goTo(10, Qt::NoModifier);
  goTo(20, Qt::ControlModifier);
  std::cout << "Page Up/Down, Home, End, wheel, G and Ctrl+G work" << std::endl;
  // [ and ] on a grayscale page change its tone and show it rendered again.
  goTo(12, Qt::NoModifier);
  const PageId toned = preview->currentItem().page;
  {
    auto color = outputSettings->getParams(toned).colorParams();
    color.setColorMode(output::PAPER_GRAYSCALE);
    auto common = color.colorCommonOptions();
    auto paper = common.paperRestoration();
    paper.enabled = true;
    common.setPaperRestoration(paper);
    color.setColorCommonOptions(common);
    outputSettings->setColorParams(toned, color);
  }
  const QString file = preview->currentItem().path;
  QFile::remove(file);
  const int reloads = preview->reloadCount();
  key(Qt::Key_BracketRight);
  waitUntil([&] { return preview->reloadCount() > reloads; }, 120s, "render after ]");
  waitUntil([&] { return !preview->shownImage().isNull(); }, 20s, "rendered page shown");
  const int tone = outputSettings->getParams(toned).colorParams().colorCommonOptions().paperRestoration().tone;
  std::cout << "] on a grayscale page: tone " << tone << ", output "
            << (QFileInfo::exists(file) ? "written" : "missing") << ", shown " << preview->shownImage().width() << "x"
            << preview->shownImage().height() << std::endl;
  if (tone != 1 || !QFileInfo::exists(file))
    throw std::runtime_error("] did not darken and render the page");
  if (!qEnvironmentVariable("STA_PREVIEW_SHOT").isEmpty())
    preview->grab().save(qEnvironmentVariable("STA_PREVIEW_SHOT"));
  key(Qt::Key_BracketLeft);
  waitUntil([&] { return preview->reloadCount() > reloads + 1; }, 120s, "render after [");
  if (outputSettings->getParams(toned).colorParams().colorCommonOptions().paperRestoration().tone != 0)
    throw std::runtime_error("[ did not lighten");
  key(Qt::Key_PageDown);
  const PageId lastSeen = preview->currentItem().page;
  // Esc shows the page behind the window first; the window closes only when it is loaded.
  auto escape = [&](PagePreviewWindow* p, const PageId& expected, const char* what) {
    PageId leaderAtClose;
    bool processedAtClose = false, closedSeen = false;
    auto previous = p->closed;
    p->closed = [&, previous](const PagePreviewWindow::Item& item) {
      leaderAtClose = Access::thumbnails(window).selectionLeader().id();
      processedAtClose = Access::scheduler(window).interactiveIdle();
      closedSeen = true;
      if (previous)
        previous(item);
    };
    QTest::keyClick(p, Qt::Key_Escape);
    waitUntil([&] { return !Access::preview(window); }, 10s, what);
    if (!closedSeen)
      throw std::runtime_error(std::string("closed callback did not run: ") + what);
    if (leaderAtClose != expected || !processedAtClose)
      throw std::runtime_error(std::string("the main window did not show the page before Preview closed: ") + what);
    settle();
  };
  escape(preview, lastSeen, "Esc");
  waitForIdle(window, 30s, "the page being processed");
  if (Access::thumbnails(window).selectionLeader().id() != lastSeen)
    throw std::runtime_error("Esc did not go to the page seen last");
  std::cout << "Esc: main window showed the page before Preview closed" << std::endl;
  // Ctrl+Shift+P: from the first page, with the comic book covers around the pages.
  const QString dir = QFileInfo(path).absolutePath();
  QImage cover(300, 450, QImage::Format_RGB32);
  cover.fill(QColor(180, 40, 40));
  cover.save(dir + "/preview-front.jpg");
  cover.fill(QColor(40, 40, 180));
  cover.save(dir + "/preview-back.jpg");
  comic::Settings book = Access::session(window).comicBook();
  book.covers[comic::FC] = dir + "/preview-front.jpg";
  book.covers[comic::BC] = dir + "/preview-back.jpg";
  Access::session(window).setComicBook(book);
  previewFromStartAction->trigger();
  waitUntil([&] { return Access::preview(window) != nullptr; }, 10s, "the preview window to open");
  preview = Access::preview(window);
  if (!preview)
    throw std::runtime_error("Ctrl+Shift+P opened no preview");
  if (int(preview->items().size()) != count + 2 || preview->currentIndex() != 0
      || !preview->currentItem().page.isNull())
    throw std::runtime_error("Ctrl+Shift+P does not start at the front cover");
  waitUntil([&] { return !preview->shownImage().isNull(); }, 20s, "front cover shown");
  key(Qt::Key_PageDown);
  if (preview->currentItem().page != all.pageAt(0).id())
    throw std::runtime_error("the first page does not follow the front cover");
  key(Qt::Key_End);
  if (!preview->currentItem().page.isNull() || preview->currentItem().label != QObject::tr("Back cover"))
    throw std::runtime_error("the back cover is not last");
  std::cout << "Ctrl+Shift+P: " << preview->items().size() << " items, front cover first, back cover last" << std::endl;
  escape(preview, all.pageAt(all.numPages() - 1).id(), "Esc on the back cover");
  waitForIdle(window, 30s, "the page being processed");
  if (Access::thumbnails(window).selectionLeader().id() != all.pageAt(all.numPages() - 1).id())
    throw std::runtime_error("Esc on the back cover did not go to the last page");
  std::cout << "Esc on the back cover: main window showed the last page before Preview closed" << std::endl;
}

// The scheme is chosen before the window exists, so the window starts in it.
static int previewProjectMode(const QStringList& args) {
  return scenario::runGuarded([&] {
    if (qEnvironmentVariable("STA_SCHEME") == "light")
      ColorSchemeManager::instance().setColorScheme(LightColorScheme());
    MainWindow window;
    HomeScreenChecks::previewMode(window, args[2]);
  });
}

void scenario::registerPreviewModes(std::vector<ScenarioMode>& modes) {
  modes.push_back({"--preview-project", 1, 1, "<project>", previewProjectMode});
}
