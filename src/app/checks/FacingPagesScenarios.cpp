// SPDX-License-Identifier: GPL-3.0-or-later
// The "Facing pages" thumbnail layout on a generated project: the three layouts and the button and menu item that
// choose them, the saved setting, the pairing of pages (odd and even counts, one page, insert and remove,
// right-to-left), drag and drop in a spread, and the pause when the list is not in natural order.
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFrame>
#include <QGraphicsView>
#include <QImage>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QTimer>
#include <QToolButton>
#include <chrono>
#include <cmath>
#include <iostream>

#include "ApplicationSettings.h"
#include "MainWindow.h"
#include "MainWindowTestAccess.h"
#include "ProjectPages.h"
#include "ProjectSession.h"
#include "ScenarioHarness.h"
#include "ScenarioModes.h"
#include "StageSequence.h"
#include "ThumbnailDragDrop.h"
#include "ThumbnailLayoutControl.h"
#include "ThumbnailSequence.h"
#include "filters/page_layout/Filter.h"

using namespace std::chrono_literals;
using Access = MainWindow::TestAccess;
using scenario::child;
using scenario::holdFor;
using scenario::require;
using scenario::settle;
using scenario::waitForIdle;
using scenario::waitUntil;

namespace {
using Rects = std::vector<std::pair<PageInfo, QRectF>>;

constexpr double kGutter = 5.0;
// The selection frame around a thumbnail: the item rectangles include it, the spine distances do not.
constexpr double kFrameMargin = 10.0;
constexpr double kTolerance = 0.51;
const char* const kLayoutKey = "settings/thumbnail_layout";
const char* const kLegacyKey = "settings/single_column_thumbnail_display";

// The parts of the window the checks drive.
struct Panel {
  explicit Panel(MainWindow& owner)
      : window(owner),
        view(*child<QGraphicsView>(owner, "thumbView")),
        button(*child<QToolButton>(owner, "thumbColumnViewBtn")),
        facingAction(*child<QAction>(owner, "actionFacingPages")),
        bar(*child<QFrame>(owner, "facingPagesPauseBar")),
        sortOptions(*child<QComboBox>(owner, "sortOptions")),
        control(*owner.findChild<ThumbnailLayoutControl*>()) {}

  Rects rects() const { return Access::thumbnails(window).itemSceneRects(); }

  QString barText() const { return bar.findChild<QLabel*>()->text(); }

  QPushButton* barButton() const { return bar.findChild<QPushButton*>(); }

  void click() {
    button.click();
    settle();
  }

  bool tooltipHas(const QString& text) const { return button.toolTip().contains(text, Qt::CaseInsensitive); }

  MainWindow& window;
  QGraphicsView& view;
  QToolButton& button;
  QAction& facingAction;
  QFrame& bar;
  QComboBox& sortOptions;
  ThumbnailLayoutControl& control;
};

// Each thumbnail exactly where a book lies open: page 1 alone beside the spine, the pages of a spread touching it
// with the gutter between them, rows as the spread above them ends.
void requireFacing(const Rects& rects, const bool rightToLeft, const std::string& context) {
  const std::string where = " (" + context + ")";
  require(!rects.empty(), "no thumbnails" + where);
  const QRectF first = rects[0].second.adjusted(kFrameMargin, 0, -kFrameMargin, 0);
  const double spine = rightToLeft ? first.right() + kGutter / 2 : first.left() - kGutter / 2;
  for (size_t index = 0; index < rects.size(); ++index) {
    const QRectF page = rects[index].second.adjusted(kFrameMargin, 0, -kFrameMargin, 0);
    const bool onRight = (index % 2 == 0) != rightToLeft;
    const double edge = onRight ? page.left() - spine : spine - page.right();
    require(std::abs(edge - kGutter / 2) < kTolerance,
            "page " + std::to_string(index + 1) + " is not against the spine" + where);
    if (index % 2 == 1 && index + 1 < rects.size()) {
      require(std::abs(page.top() - rects[index + 1].second.top()) < 1, "a spread does not share its top" + where);
    }
    if (index > 0) {
      const size_t rowAbove = index % 2 == 1 ? index - 1 : index - 2;
      require(page.top() > rects[rowAbove].second.bottom() - 1, "a row overlaps the one above it" + where);
    }
  }
}

void requireOneColumn(const Rects& rects, const std::string& context) {
  for (size_t index = 1; index < rects.size(); ++index) {
    const QRectF& page = rects[index].second;
    require(page.top() >= rects[index - 1].second.bottom() - 1,
            "thumbnail " + std::to_string(index + 1) + " is not below the one before (" + context + ")");
  }
}

bool leaderVisible(const Panel& panel) {
  const QRectF leader = Access::thumbnails(panel.window).selectionLeaderSceneRect();
  const QRectF shown = panel.view.mapToScene(panel.view.viewport()->rect()).boundingRect();
  return !leader.isNull() && shown.adjusted(-1, -1, 1, 1).contains(leader);
}

void requireLeaderVisible(const Panel& panel, const std::string& context) {
  waitUntil([&] { return leaderVisible(panel); }, 5s, "the current page to be visible (" + context + ")");
}

// A context menu is a blocking call: this closes it from a timer after looking at what it holds.
bool menuEndsWithFacingPages(const Panel& panel, const std::function<void()>& open) {
  bool found = false;
  int attempts = 0;
  QTimer probe;
  probe.setInterval(50);
  QObject::connect(&probe, &QTimer::timeout, [&] {
    QMenu* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
    if (!menu) {
      for (QWidget* top : QApplication::topLevelWidgets()) {
        auto* candidate = qobject_cast<QMenu*>(top);
        menu = (candidate && candidate->isVisible()) ? candidate : menu;
      }
    }
    if (!menu && ++attempts < 60) {
      return;
    }
    if (menu) {
      const QList<QAction*> actions = menu->actions();
      found
          = actions.size() >= 2 && actions.last() == &panel.facingAction && actions[actions.size() - 2]->isSeparator();
      menu->close();
    }
    probe.stop();
  });
  probe.start();
  open();
  return found;
}

// Which layout the saved settings hold, read the way an older build would find it.
QString savedLayout() {
  QSettings raw;
  return raw.value(kLayoutKey).toString();
}

void checkSavedChoiceAndCarryOver(Panel& panel) {
  QSettings raw;
  raw.remove(kLayoutKey);
  raw.setValue(kLegacyKey, true);
  raw.sync();
  panel.control.reloadFromSettings();
  require(panel.tooltipHas("one column"), "the old setting 'single column' did not carry over");
  raw.setValue(kLegacyKey, false);
  panel.control.reloadFromSettings();
  require(panel.tooltipHas("grid"), "the old setting 'grid' did not carry over");
  raw.remove(kLegacyKey);
  raw.sync();
  std::cout << "old setting carried over: single column -> one column, grid -> grid" << std::endl;
}

void checkCycleAndMenu(Panel& panel) {
  require(ApplicationSettings::getInstance().thumbnailLayout() == ThumbnailLayout::Grid, "no setting: not the grid");
  panel.click();
  require(panel.tooltipHas("one column.") && savedLayout() == "one_column", "grid -> one column");
  requireOneColumn(panel.rects(), "one column");
  panel.click();
  require(panel.tooltipHas("facing pages.") && savedLayout() == "facing_pages", "one column -> facing pages");
  require(panel.facingAction.isChecked(), "the menu item is not ticked in facing pages");
  requireFacing(panel.rects(), false, "after the button");
  panel.click();
  require(panel.tooltipHas("grid.") && savedLayout() == "grid", "facing pages -> grid");
  require(!panel.facingAction.isChecked(), "the menu item is ticked in the grid");
  // The item: ticking goes to facing pages, unticking back to the layout before it.
  panel.facingAction.trigger();
  require(ApplicationSettings::getInstance().thumbnailLayout() == ThumbnailLayout::FacingPages, "item did not tick");
  requireFacing(panel.rects(), false, "after the menu item");
  panel.facingAction.trigger();
  require(ApplicationSettings::getInstance().thumbnailLayout() == ThumbnailLayout::Grid, "unticking did not go back");
  panel.click();
  panel.click();
  panel.facingAction.trigger();
  require(ApplicationSettings::getInstance().thumbnailLayout() == ThumbnailLayout::OneColumn,
          "unticking did not return to one column");
  std::cout << "button and menu item cycle the three layouts; the setting is saved" << std::endl;
}

void checkBothMenusEndWithFacingPages(Panel& panel) {
  auto& thumbnails = Access::thumbnails(panel.window);
  const PageInfo page = thumbnails.selectionLeader();
  require(menuEndsWithFacingPages(panel, [&] { thumbnails.pageContextMenuRequested(page, QPoint(40, 40), true); }),
          "the menu of a thumbnail does not end with Facing pages");
  require(menuEndsWithFacingPages(panel, [&] { thumbnails.pastLastPageContextMenuRequested(QPoint(40, 40)); }),
          "the menu below the last thumbnail does not end with Facing pages");
  std::cout << "both thumbnail menus end with the Facing pages item" << std::endl;
}

void checkCurrentPageStaysVisible(Panel& panel) {
  panel.window.resize(1200, 500);
  settle();
  const PageId last = Access::thumbnails(panel.window).lastPage().id();
  Access::goToPage(panel.window, last);
  waitForIdle(panel.window, 30s, "the facing pages check");
  requireLeaderVisible(panel, "go to the last page");
  for (int step = 0; step < 3; ++step) {
    panel.click();
    requireLeaderVisible(panel, "after switching layout " + std::to_string(step));
  }
  std::cout << "the current page stays visible when the layout changes" << std::endl;
}

void checkReadingDirection(Panel& panel) {
  auto* reverse = child<QAction>(panel.window, "actionReverseTwoPageOrder");
  reverse->trigger();
  waitForIdle(panel.window, 30s, "the facing pages check");
  requireFacing(panel.rects(), true, "right to left");
  reverse->trigger();
  waitForIdle(panel.window, 30s, "the facing pages check");
  requireFacing(panel.rects(), false, "left to right again");
  std::cout << "a right-to-left project mirrors the spreads" << std::endl;
}

// Clicks a thumbnail zoom button and waits until the list has its new thumbnails.
void zoomThumbnails(Panel& panel, const char* buttonName) {
  const double before = Access::thumbnails(panel.window).facingPagesWidth();
  child<QToolButton>(panel.window, buttonName)->click();
  waitUntil([&] { return Access::thumbnails(panel.window).facingPagesWidth() != before; }, 5s,
            "the thumbnails to change size");
  settle();
}

// The panel widens to fit a spread, up to half the window. When a spread needs more than that the thumbnails keep
// their size and the list scrolls sideways.
void checkPanelWidth(Panel& panel) {
  auto* dock = child<QDockWidget>(panel.window, "thumbnailsDockWidget");
  auto& thumbnails = Access::thumbnails(panel.window);
  require(thumbnails.facingPagesWidth() > 0, "no facing pages width while facing pages are shown");
  Access::updateThumbViewMinWidth(panel.window);
  panel.window.resizeDocks({dock}, {40}, Qt::Horizontal);
  settle();
  // The list lays its spreads out again 30 ms after a resize (MainWindow::eventFilter); a slow machine needs longer.
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (panel.view.horizontalScrollBar()->maximum() != 0 && std::chrono::steady_clock::now() < deadline) {
    holdFor(50ms, "the list to lay out its spreads after the resize");
  }
  if (panel.view.horizontalScrollBar()->maximum() != 0) {
    // The widths involved, so a failure on another system (other fonts, other screen) can be understood.
    auto* filters = child<QDockWidget>(panel.window, "filterDockWidget");
    std::cout << "window " << panel.window.width() << " (minimum " << panel.window.minimumWidth() << ", hint "
              << panel.window.minimumSizeHint().width() << "), screen "
              << panel.window.screen()->availableGeometry().width() << ", filters " << filters->width() << " (minimum "
              << filters->minimumSizeHint().width() << "), thumbnails dock " << dock->width() << ", list "
              << panel.view.width() << " (minimum " << panel.view.minimumWidth() << "), viewport "
              << panel.view.viewport()->width() << ", spread " << thumbnails.facingPagesWidth() << ", page area "
              << panel.window.centralWidget()->width() << std::endl;
  }
  require(panel.view.horizontalScrollBar()->maximum() == 0, "the panel did not widen to fit a spread");
  require(panel.view.viewport()->width() + 1 >= thumbnails.facingPagesWidth(), "the panel is narrower than a spread");

  int zoomSteps = 0;
  while (thumbnails.facingPagesWidth() <= panel.window.width() / 2.0 && zoomSteps < 30) {
    zoomThumbnails(panel, "magnifyThumbnailsBtn");
    ++zoomSteps;
  }
  require(thumbnails.facingPagesWidth() > panel.window.width() / 2.0,
          "the thumbnails did not grow past half the window");
  const Rects big = panel.rects();
  Access::updateThumbViewMinWidth(panel.window);
  panel.window.resizeDocks({dock}, {40}, Qt::Horizontal);
  waitUntil([&] { return panel.view.horizontalScrollBar()->maximum() > 0; }, 5s, "the list to scroll sideways");
  const Rects narrow = panel.rects();
  requireFacing(narrow, false, "narrow panel");
  for (size_t index = 0; index < narrow.size(); ++index) {
    require(std::abs(narrow[index].second.width() - big[index].second.width()) < 0.01,
            "a thumbnail changed its size in a narrow panel");
  }
  for (const auto& page : narrow) {
    require(panel.view.sceneRect().contains(page.second), "a thumbnail lies outside the scene");
  }
  for (; zoomSteps > 0; --zoomSteps) {
    zoomThumbnails(panel, "diminishThumbnailsBtn");
  }
  Access::updateThumbViewMinWidth(panel.window);
  panel.window.resizeDocks({dock}, {400}, Qt::Horizontal);
  settle();
  std::cout << "the panel widens to fit a spread; when a spread needs more than half the window the list scrolls "
               "sideways"
            << std::endl;
}

QString makeImage(const QString& dir, const QString& name) {
  QDir().mkpath(dir);
  QImage image(400, 600, QImage::Format_RGB32);
  image.fill(Qt::white);
  image.setDotsPerMeterX(11811);
  image.setDotsPerMeterY(11811);
  require(image.save(dir + "/" + name), "cannot write " + name.toStdString());
  return dir + "/" + name;
}

size_t pageCount(MainWindow& window) {
  return Access::thumbnails(window).toPageSequence().numPages();
}

void removeLastPages(Panel& panel, const size_t count) {
  const PageSequence pages = Access::thumbnails(panel.window).toPageSequence();
  std::set<PageId> doomed;
  for (size_t index = pages.numPages() - count; index < pages.numPages(); ++index) {
    doomed.insert(pages.pageAt(int(index)).id());
  }
  Access::removeFromProject(panel.window, doomed);
  waitForIdle(panel.window, 30s, "the facing pages check");
}

// Pairing follows the page count: odd and even, one page, a page inserted, pages removed.
void checkPairing(Panel& panel, const QString& dir) {
  const size_t start = pageCount(panel.window);
  requireFacing(panel.rects(), false, std::to_string(start) + " pages");
  const QString file = makeImage(dir, "facing-001.png");
  const ImageId first = Access::thumbnails(panel.window).firstPage().imageId();
  Access::insertFiles(panel.window, BEFORE, first, {file});
  waitUntil([&] { return pageCount(panel.window) == start + 1; }, 10s, "the inserted page");
  waitForIdle(panel.window, 30s, "the facing pages check");
  requireFacing(panel.rects(), false, "a page inserted in front: " + std::to_string(start + 1) + " pages");
  requireFacing(panel.rects(), false, "odd count");
  removeLastPages(panel, 1);
  requireFacing(panel.rects(), false, "a page removed: " + std::to_string(start) + " pages");
  removeLastPages(panel, start - 2);
  requireFacing(panel.rects(), false, "two pages");
  removeLastPages(panel, 1);
  require(pageCount(panel.window) == 1, "one page left");
  const Rects single = panel.rects();
  requireFacing(single, false, "one page");
  std::cout << "pairs follow insert and remove; odd, even and one page are laid out" << std::endl;
}

void checkDropGaps(Panel& panel, const bool rightToLeft) {
  auto* dragDrop = Access::thumbDragDrop(panel.window);
  require(dragDrop != nullptr, "drag and drop is not set up");
  const Rects rects = panel.rects();
  const QRectF& first = rects[1].second;
  const QRectF& second = rects[2].second;
  const QRectF& nearer = rightToLeft ? second : first;
  const QRectF& farther = rightToLeft ? first : second;
  const QPointF between((nearer.right() + farther.left()) / 2, first.center().y());
  const auto gap = dragDrop->gapAt(between);
  require(gap.valid && gap.index == 2, "the gap between the two pages of a spread is not a drop place");
  require(!dragDrop->gapAt(first.center()).valid, "the middle of a thumbnail accepts a drop");
  const auto along
      = [&](const double fraction) { return QPointF(first.left() + first.width() * fraction, first.center().y()); };
  const auto towardSpine = dragDrop->gapAt(along(rightToLeft ? 0.1 : 0.9));
  const auto awayFromSpine = dragDrop->gapAt(along(rightToLeft ? 0.9 : 0.1));
  require(towardSpine.valid && towardSpine.index == 2, "the edge of a page toward the spine is not the gap after it");
  require(awayFromSpine.valid && awayFromSpine.index == 1, "the outer edge of a page is not the gap before it");
  std::cout << (rightToLeft ? "right to left" : "left to right") << ": drop gaps in a spread found, middle refused"
            << std::endl;
}

bool sendDrop(QWidget* viewport, QGraphicsView& view, const QPointF& scene, QMimeData* mime) {
  view.ensureVisible(QRectF(scene, QSizeF(1, 1)), 0, 40);
  settle();
  const QPointF at = view.mapFromScene(scene);
  QDragEnterEvent enter(at.toPoint(), Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(viewport, &enter);
  QDragMoveEvent move(at.toPoint(), Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(viewport, &move);
  QDropEvent drop(at, Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(viewport, &drop);
  settle();
  return drop.isAccepted();
}

QStringList pageNames(MainWindow& window) {
  QStringList names;
  for (const PageInfo& page : Access::session(window).pages()->toPageSequence(IMAGE_VIEW)) {
    names << QFileInfo(page.imageId().filePath()).completeBaseName();
  }
  return names;
}

// A page dropped into the gap between the two pages of a spread moves there.
void checkDropMovesPage(Panel& panel) {
  auto* dragDrop = Access::thumbDragDrop(panel.window);
  const Rects rects = panel.rects();
  const QStringList before = pageNames(panel.window);
  const QPointF between((rects[1].second.right() + rects[2].second.left()) / 2, rects[1].second.center().y());
  dragDrop->setDraggingForTest({rects[8].first.imageId()});
  QMimeData mime;
  mime.setData("application/x-scantailor-alternative-thumbnail-move", "1");
  require(sendDrop(panel.view.viewport(), panel.view, between, &mime), "the drop in a spread gap was refused");
  dragDrop->setDraggingForTest({});
  QStringList want = before;
  want.removeAt(8);
  want.insert(2, before[8]);
  waitUntil([&] { return pageNames(panel.window) == want; }, 10s, "the moved page to reach the spread gap");
  waitForIdle(panel.window, 30s, "the facing pages check");
  requireFacing(panel.rects(), false, "after a move");
  std::cout << "a page dropped between the two pages of a spread moves there" << std::endl;
}

void requireListed(const Panel& panel, const bool paused, const QString& text, const std::string& context) {
  require(panel.bar.isVisible() == paused,
          "the message bar is " + std::string(paused ? "hidden" : "shown") + " (" + context + ")");
  if (paused) {
    require(panel.barText().contains(text), "the message does not say '" + text.toStdString() + "' (" + context + ")");
    requireOneColumn(panel.rects(), context);
  } else {
    requireFacing(panel.rects(), false, context);
  }
}

void checkPauseBySortOption(Panel& panel) {
  require(panel.sortOptions.count() > 1, "the stage has no sort options");
  panel.sortOptions.setCurrentIndex(1);
  waitForIdle(panel.window, 30s, "the facing pages check");
  requireListed(panel, true, panel.sortOptions.currentText(), "another sort option");
  require(panel.barButton()->text() == "Natural order", "the message bar has no Natural order button");
  panel.barButton()->click();
  waitForIdle(panel.window, 30s, "the facing pages check");
  require(panel.sortOptions.currentIndex() == 0, "Natural order did not choose the first sort option");
  requireListed(panel, false, QString(), "natural order button after a sort option");
}

void checkPauseByReversedOrder(Panel& panel) {
  auto* direction = child<QToolButton>(panel.window, "sortingOrderBtn");
  const PageId lastBefore = panel.rects().back().first.id();
  direction->click();
  waitForIdle(panel.window, 30s, "the facing pages check");
  requireListed(panel, true, "reverse", "natural order reversed");
  require(panel.rects().front().first.id() == lastBefore, "the reversed list does not start with the last page");
  panel.barButton()->click();
  waitForIdle(panel.window, 30s, "the facing pages check");
  require(!direction->isChecked(), "Natural order left the sort direction reversed");
  requireListed(panel, false, QString(), "natural order button after reversing");
}

// While sorting is paused the list shows natural order whatever the sort option says, so facing pages works.
void checkPauseButton(Panel& panel) {
  auto* pause = child<QToolButton>(panel.window, "pauseSortingBtn");
  panel.sortOptions.setCurrentIndex(1);
  waitForIdle(panel.window, 30s, "the facing pages check");
  requireListed(panel, true, panel.sortOptions.currentText(), "sorted before pausing");
  pause->click();
  waitForIdle(panel.window, 30s, "the facing pages check");
  requireListed(panel, false, QString(), "sorting paused shows natural order");
  pause->click();
  waitForIdle(panel.window, 30s, "the facing pages check");
  requireListed(panel, true, panel.sortOptions.currentText(), "sorting resumed");
  panel.barButton()->click();
  waitForIdle(panel.window, 30s, "the facing pages check");
  requireListed(panel, false, QString(), "natural order after resuming");
}

void checkPauseByFilter(Panel& panel) {
  auto& stages = *Access::session(panel.window).stages();
  const PageSequence pages = Access::thumbnails(panel.window).toPageSequence();
  for (int index = 0; index < 6 && index < int(pages.numPages()); ++index) {
    stages.pageLayoutFilter()->setUseForSize(pages.pageAt(index * 2).id(), false);
  }
  Access::invalidateAllThumbnails(panel.window);
  auto& filter = *child<QComboBox>(panel.window, "sizeReferenceFilter");
  filter.setCurrentIndex(2);
  waitForIdle(panel.window, 30s, "the facing pages check");
  requireListed(panel, true, "some of the pages", "a filter hides pages");
  require(panel.barButton()->text() == "All pages", "the message bar has no All pages button");
  panel.barButton()->click();
  waitForIdle(panel.window, 30s, "the facing pages check");
  require(filter.currentIndex() == 0, "All pages did not clear the filter");
  requireListed(panel, false, QString(), "all pages shown again");
}

void checkPause(Panel& panel) {
  Access::switchStage(panel.window, 5);
  waitForIdle(panel.window, 30s, "the facing pages check");
  requireListed(panel, false, QString(), "natural order in Margins");
  checkPauseBySortOption(panel);
  checkPauseByReversedOrder(panel);
  checkPauseButton(panel);
  checkPauseByFilter(panel);
  std::cout << "facing pages pauses for a sort option, a reversed list and a filter, and resumes" << std::endl;
}
}  // namespace

void HomeScreenChecks::facingPages(MainWindow& window, const QString& path) {
  window.resize(1200, 900);
  window.show();
  window.openProject(path);
  settle();
  waitForIdle(window, 30s, "the facing pages check");
  Panel panel(window);
  Access::switchStage(window, 1);
  waitForIdle(window, 30s, "the facing pages check");
  checkSavedChoiceAndCarryOver(panel);
  checkCycleAndMenu(panel);
  checkBothMenusEndWithFacingPages(panel);
  panel.control.setFacingPages(true);
  requireFacing(panel.rects(), false, "Fix Orientation pairs the scans");
  checkReadingDirection(panel);
  checkPanelWidth(panel);
  checkDropGaps(panel, false);
  child<QAction>(window, "actionReverseTwoPageOrder")->trigger();
  waitForIdle(window, 30s, "the facing pages check");
  checkDropGaps(panel, true);
  child<QAction>(window, "actionReverseTwoPageOrder")->trigger();
  waitForIdle(window, 30s, "the facing pages check");
  checkDropMovesPage(panel);
  checkPause(panel);
  panel.control.setFacingPages(false);
  checkCurrentPageStaysVisible(panel);
  panel.control.setFacingPages(true);
  checkPairing(panel, QFileInfo(path).absolutePath() + "/facing-files");
  Access::closeWithoutSaving(window);
  std::cout << "facing pages check ok" << std::endl;
}

void scenario::registerFacingPagesModes(std::vector<ScenarioMode>& modes) {
  modes.push_back(windowMode("--facing-pages-project", &HomeScreenChecks::facingPages));
}
