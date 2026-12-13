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
using scenario::require;
using scenario::settle;
using scenario::waitForIdle;
using scenario::waitUntil;

// The widgets of the main window that its .ui file names; the names are unique in the window.
static QGraphicsView* thumbView(MainWindow& window) {
  return child<QGraphicsView>(window, "thumbView");
}

static StageListView* filterList(MainWindow& window) {
  return child<StageListView>(window, "filterList");
}

static QDockWidget* filterDockWidget(MainWindow& window) {
  return child<QDockWidget>(window, "filterDockWidget");
}

static QDockWidget* thumbnailsDockWidget(MainWindow& window) {
  return child<QDockWidget>(window, "thumbnailsDockWidget");
}

static QWidget* filterOptions(MainWindow& window) {
  return child<QWidget>(window, "filterOptions");
}

static QScrollArea* scrollArea(MainWindow& window) {
  return child<QScrollArea>(window, "scrollArea");
}

void HomeScreenChecks::theme(const QString& path) {
  auto nearColor = [](QRgb a, const QColor& b, int tol) {
    return std::abs(qRed(a) - b.red()) <= tol && std::abs(qGreen(a) - b.green()) <= tol
           && std::abs(qBlue(a) - b.blue()) <= tol;
  };
  auto share = [&](const QImage& img, const QRect& r, const QColor& c, int tol) {
    int hit = 0, all = 0;
    for (int y = std::max(0, r.top()); y <= std::min(img.height() - 1, r.bottom()); ++y) {
      for (int x = std::max(0, r.left()); x <= std::min(img.width() - 1, r.right()); ++x) {
        ++all;
        if (nearColor(img.pixel(x, y), c, tol))
          ++hit;
      }
    }
    return all ? double(hit) / all : 0.0;
  };
  const QString shots = qEnvironmentVariable("STA_THEME_SHOTS");
  for (const bool darkScheme : {true, false}) {
    const char* name = darkScheme ? "dark" : "light";
    if (darkScheme)
      ColorSchemeManager::instance().setColorScheme(DarkColorScheme());
    else
      ColorSchemeManager::instance().setColorScheme(LightColorScheme());
    const QColor mark = accent::mark(), text = accent::text();
    require(mark == (darkScheme ? QColor("#46B3B8") : QColor("#23767B")),
            std::string(name) + ": accent colour not from the scheme");
    MainWindow window;
    window.resize(1500, 950);
    window.show();
    window.openProject(path);
    waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the project to open");
    waitForIdle(window, 60s, "the project to open");
    Access::switchStage(window, 6);
    waitForIdle(window, 60s, "Output to render the first page");
    Access::goToPage(window, Access::thumbnails(window).toPageSequence().pageAt(4).id());
    waitForIdle(window, 60s, "the fifth page in Output");
    settle();
    const qreal dpr = window.devicePixelRatioF();
    const QImage shot = window.grab().toImage().convertToFormat(QImage::Format_RGB32);
    if (!shots.isEmpty()) {
      QDir().mkpath(shots);
      shot.save(shots + QString("/window-%1.png").arg(name));
    }
    auto toShot = [&](QWidget* w, const QRect& r) {
      const QPoint at = w->mapTo(&window, r.topLeft());
      return QRect(QPointF(at * dpr).toPoint(), (QSizeF(r.size()) * dpr).toSize());
    };
    std::cout << name << ":";

    // Old blues gone (hover and focus borders, text selection, progress bars).
    int blue = 0;
    for (int y = 0; y < shot.height(); ++y) {
      for (int x = 0; x < shot.width(); ++x) {
        const QRgb p = shot.pixel(x, y);
        if (nearColor(p, QColor("#0f64d2"), 6) || nearColor(p, QColor("#1e76e3"), 6)
            || nearColor(p, QColor("#3399ff"), 6))
          ++blue;
      }
    }
    std::cout << " old-blue pixels " << blue;
    require(blue < 20, std::string(name) + ": the old blue is still drawn");

    // The Go button: a teal pill at the end of the selected stage.
    QWidget* go = filterList(window)->findChild<QWidget*>("stageLaunchButton");
    require(go && go->isVisible() && go->size() == accent::goButtonSize(),
            std::string(name) + ": Go button missing or not a pill");
    const double goShare = share(shot, toShot(go, go->rect()), mark, 12);
    std::cout << ", Go pill teal " << int(goShare * 100) << "%";
    require(goShare > 0.45, std::string(name) + ": the Go button is not teal");

    // The selected stage: its number section with a teal bar at the left.
    QHeaderView* numbers = filterList(window)->verticalHeader();
    const QModelIndexList picked = filterList(window)->selectionModel()->selectedRows(0);
    const int row = picked.isEmpty() ? -1 : picked.front().row();
    require(row == Access::session(window).stages()->outputFilterIdx(),
            std::string(name) + ": Output is not the selected stage");
    const QRect section(0, numbers->sectionViewportPosition(row), numbers->width(), numbers->sectionSize(row));
    const QRect bar = toShot(numbers->viewport(), QRect(section.left(), section.top() + 2, 3, section.height() - 4));
    const double barShare = share(shot, bar, mark, 12);
    std::cout << ", stage bar " << int(barShare * 100) << "%";
    require(barShare > 0.8, std::string(name) + ": no teal bar on the selected stage");
    const QRect otherBar = toShot(numbers->viewport(),
                                  QRect(0, numbers->sectionViewportPosition(0) + 2, 3, numbers->sectionSize(0) - 4));
    require(share(shot, otherBar, mark, 12) < 0.1, std::string(name) + ": an unselected stage has the teal bar");

    // The thumbnail of the page in the editor: a teal outline.
    const QRectF leaderScene = Access::thumbnails(window).selectionLeaderSceneRect();
    const QRect leader = thumbView(window)->mapFromScene(leaderScene).boundingRect();
    const QRect leftEdge = toShot(thumbView(window)->viewport(), QRect(leader.left(), leader.center().y() - 20, 2, 40));
    const double outline = share(shot, leftEdge, mark, 30);
    std::cout << ", thumbnail outline " << int(outline * 100) << "%";
    require(outline > 0.5, std::string(name) + ": the selected thumbnail has no teal outline");

    // Section titles and chevrons in the Output panel.
    const auto titles = window.findChildren<QLabel*>("outputSectionTitle");
    int shownTitles = 0;
    for (QLabel* t : titles) {
      if (!t->isVisible())
        continue;
      ++shownTitles;
      const QColor shown = t->palette().color(QPalette::Active, t->foregroundRole());
      if (t->isEnabled())
        require(shown == text,
                std::string(name) + ": section title '" + t->text().toStdString() + "' not in the accent");
      else
        require(
            t->palette().color(QPalette::Disabled, t->foregroundRole()) != text,
            std::string(name) + ": unavailable section title '" + t->text().toStdString() + "' still in the accent");
    }
    require(shownTitles >= 4, std::string(name) + ": section titles missing");
    for (QToolButton* b : window.findChildren<QToolButton*>("collapseButton")) {
      if (b->isVisible())
        require(b->text().isEmpty() && !b->icon().isNull(),
                std::string(name) + ": a section toggle still shows - or +");
    }
    std::cout << ", " << shownTitles << " teal section titles";

    // A checked box is teal.
    QCheckBox* checked = nullptr;
    for (QCheckBox* c : filterOptions(window)->findChildren<QCheckBox*>()) {
      if (c->isVisible() && c->isChecked() && c->isEnabled()) {
        checked = c;
        break;
      }
    }
    require(checked != nullptr, std::string(name) + ": no checked box to look at");
    QStyleOptionButton option;
    option.initFrom(checked);
    const QRect indicator = checked->style()->subElementRect(QStyle::SE_CheckBoxIndicator, &option, checked);
    const double box = share(shot, toShot(checked, indicator), mark, 16);
    std::cout << ", checked box teal " << int(box * 100) << "%";
    require(box > 0.3, std::string(name) + ": a checked box is not teal");

    // No "Apply to…" cut off, even with the panel squeezed.
    auto applyClipped = [&] {
      int clipped = 0, seen = 0;
      const QRect view = scrollArea(window)->viewport()->rect();
      for (QPushButton* b : filterOptions(window)->findChildren<QPushButton*>()) {
        if (!b->isVisible() || !b->text().startsWith("Apply to"))
          continue;
        ++seen;
        const QRect r(b->mapTo(scrollArea(window)->viewport(), QPoint(0, 0)), b->size());
        if (r.right() > view.right() || b->width() < b->sizeHint().width())
          ++clipped;
      }
      return std::make_pair(seen, clipped);
    };
    auto before = applyClipped();
    window.resizeDocks({filterDockWidget(window)}, {150}, Qt::Horizontal);
    settle();
    auto after = applyClipped();
    std::cout << ", Apply to buttons " << before.first << " (cut off " << before.second << "; squeezed to "
              << filterDockWidget(window)->width() << " px: cut off " << after.second << ")" << std::endl;
    require(before.first >= 4 && before.second == 0 && after.second == 0,
            std::string(name) + ": an Apply to… button is cut off");
    // Another stage's panel (plain group boxes, option buttons), for looking at.
    Access::switchStage(window, 3);
    waitForIdle(window, 60s, "the Deskew stage to open");
    if (!shots.isEmpty())
      filterDockWidget(window)->grab().save(shots + QString("/deskew-panel-%1.png").arg(name));
    Access::closeWithoutSaving(window);
  }
  ColorSchemeManager::instance().setColorScheme(DarkColorScheme());
  std::cout << "theme check ok" << std::endl;
}

// Panel style (1.0.60): every panel in the six stages is a section like Output's.
void HomeScreenChecks::panelStyle(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the project to open");
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  waitForIdle(window, 30s, "the project to open");
  window.resize(1600, 1000);
  window.resizeDocks({filterDockWidget(window)}, {360}, Qt::Horizontal);
  settle();  // the user's panel width
  const QString shots = qEnvironmentVariable("STA_PANEL_STYLE_SHOTS");
  if (!shots.isEmpty())
    QDir().mkpath(shots);
  for (int i = 0; i < 6; ++i) {
    child<QAction>(window, QString("actionSwitchFilter%1").arg(i + 1))->trigger();
    waitForIdle(window, 30s, "the stage to open");
    QWidget* panel = nullptr;
    for (auto* w : filterOptions(window)->findChildren<FilterOptionsWidget*>())
      if (w->isVisible())
        panel = w;
    if (!panel)
      throw std::runtime_error("no options panel in stage " + std::to_string(i + 1));
    QStringList old, sections;
    for (auto* g : panel->findChildren<CollapsibleGroupBox*>()) {
      if (!g->isVisibleTo(panel) && !(g->parentWidget() && g->parentWidget()->isVisibleTo(panel)))
        continue;
      if (!g->title().isEmpty())
        old << g->title();
      else if (g->parentWidget() && g->parentWidget()->objectName().endsWith("Section"))
        sections << g->objectName();
    }
    std::cout << "stage " << i + 1 << " (" << panel->metaObject()->className() << "): sections "
              << sections.join(", ").toStdString() << std::endl;
    if (!old.isEmpty())
      throw std::runtime_error("old-style panels in stage " + std::to_string(i + 1) + ": "
                               + old.join(", ").toStdString());
    if (sections.isEmpty())
      throw std::runtime_error("no sections in stage " + std::to_string(i + 1));
    // 1.0.61: labels in the panels have no colon.
    QStringList colons;
    for (auto* l : panel->findChildren<QLabel*>())
      if (l->text().trimmed().endsWith(':'))
        colons << l->text();
    if (!colons.isEmpty())
      throw std::runtime_error("labels with a colon in stage " + std::to_string(i + 1) + ": "
                               + colons.join(" | ").toStdString());
    if (i == 2) {
      // 1.0.62: Deskew is one centred block: right-aligned labels, equal buttons and angle fields.
      auto* group = panel->findChild<QWidget*>("deskewGroupBox");
      if (group && qobject_cast<CollapsibleGroupBox*>(group)->isCollapsed()) {
        qobject_cast<CollapsibleGroupBox*>(group)->setCollapsed(false);
        settle();
      }
      QStringList names = {"gridViewBtn",    "frameViewBtn",     "autoBtn",      "manualBtn",
                           "obliqueAutoBtn", "obliqueManualBtn", "angleSpinBox", "obliqueSpinBox"};
      QSet<int> widths;
      int right = 0;
      for (const auto& n : names) {
        auto* w = group->findChild<QWidget*>(n);
        widths << w->width();
        if (n.endsWith("ManualBtn") || n == "manualBtn" || n == "frameViewBtn")
          right = std::max(right, w->mapTo(group, QPoint(w->width(), 0)).x());
      }
      QSet<int> labelRights;
      int left = 1 << 30;
      for (const char* n : {"viewLabel", "rotationLabel", "angleLabel", "obliqueModeLabel", "obliqueLabel"}) {
        auto* l = group->findChild<QLabel*>(n);
        const QRect text = l->fontMetrics().boundingRect(l->text());
        const int r = l->mapTo(group, QPoint(l->width(), 0)).x() - std::max(0, l->indent());
        labelRights << r;
        left = std::min(left, r - text.width());
      }
      std::cout << "Deskew block: control widths " << widths.size() << " distinct (" << *widths.begin()
                << " px), label right edges " << labelRights.size() << " distinct, " << left << " px free left, "
                << group->width() - right << " px right" << std::endl;
      if (widths.size() != 1) {
        QStringList each;
        for (const auto& n : names) {
          auto* c = group->findChild<QWidget*>(n);
          each << QString("%1 %2 (min %3 max %4 hint %5 minhint %6)")
                      .arg(n)
                      .arg(c->width())
                      .arg(c->minimumWidth())
                      .arg(c->maximumWidth())
                      .arg(c->sizeHint().width())
                      .arg(c->minimumSizeHint().width());
        }
        throw std::runtime_error("Deskew buttons and angle fields are not the same width: "
                                 + each.join(", ").toStdString());
      }
      // 1.0.63: compact, 10 px less on each side of the widest button (Manual); angle values centred.
      int natural = 0;
      int textNeed = 0;
      for (const char* n :
           {"gridViewBtn", "frameViewBtn", "autoBtn", "manualBtn", "obliqueAutoBtn", "obliqueManualBtn"}) {
        QPushButton plain(group->findChild<QPushButton*>(n)->text(), group);
        plain.ensurePolished();
        natural = std::max(natural, plain.sizeHint().width());
        // The panel never makes a button narrower than its text needs; with a font wider than Segoe UI (Linux, macOS)
        // that bound, not "20 px less", can decide the width.
        QPushButton bare(plain.text(), group);
        bare.setStyleSheet(QStringLiteral("QPushButton { min-width: 0px; }"));
        bare.ensurePolished();
        textNeed = std::max(textNeed, bare.sizeHint().width());
      }
      // The angle fields get the buttons' width, so a spin box wider than every button (macOS) sets it.
      for (const char* n : {"angleSpinBox", "obliqueSpinBox"})
        natural = std::max(natural, group->findChild<QWidget*>(n)->sizeHint().width());
      std::cout << "Deskew buttons: " << *widths.begin() << " px, widest natural " << natural << " px, text needs "
                << textNeed << " px" << std::endl;
      if (*widths.begin() != std::max(natural - 20, textNeed))
        throw std::runtime_error("Deskew buttons are not 20 px narrower than the widest button");
      for (const char* n : {"angleSpinBox", "obliqueSpinBox"})
        if (!(group->findChild<QAbstractSpinBox*>(n)->alignment() & Qt::AlignHCenter))
          throw std::runtime_error("Deskew angle value is not centred");
      if (labelRights.size() != 1)
        throw std::runtime_error("Deskew labels are not right-aligned together");
      if (std::abs(left - (group->width() - right)) > 14)
        throw std::runtime_error("the Deskew block is not centred");
      auto* check = group->findChild<QWidget*>("topEdgeCheckBox");
      const int cl = check->mapTo(group, QPoint()).x(), cr = group->width() - (cl + check->width());
      if (std::abs(cl - cr) > 14)
        throw std::runtime_error("the top-edge checkbox is not centred");
    }
    if (i == 3) {
      // 1.0.64: Select Content compact like Deskew. Each box: Auto, Manual, Disable on one centred row;
      // the Deskew section: Auto deskew and Auto oblique on one row, Reset centred below.
      for (const char* n : {"pageBoxGroup", "contentBoxGroup", "geometryGroup"})
        if (auto* g = panel->findChild<CollapsibleGroupBox*>(n); g && g->isCollapsed()) {
          g->setCollapsed(false);
          settle();
        }
      auto natural = [&](const QStringList& names) {
        int m = 0;
        for (const auto& n : names) {
          QPushButton plain(panel->findChild<QPushButton*>(n)->text(), panel);
          plain.ensurePolished();
          m = std::max(m, plain.sizeHint().width());
        }
        return m;
      };
      auto centreOf = [&](QWidget* w, QWidget* in) { return w->mapTo(in, QPoint(w->width() / 2, 0)).x(); };
      const QStringList boxes = {"pageDetectAutoBtn",    "pageDetectManualBtn",    "pageDetectDisableBtn",
                                 "contentDetectAutoBtn", "contentDetectManualBtn", "contentDetectDisableBtn"};
      // Not narrower than the longest text needs, as in the panel (a font wider than Segoe UI can decide the width).
      auto textNeed = [&](const QStringList& names) {
        int need = 0;
        for (const auto& n : names) {
          QPushButton bare(panel->findChild<QPushButton*>(n)->text(), panel);
          bare.setStyleSheet("QPushButton { min-width: 0px; }");
          bare.ensurePolished();
          need = std::max(need, bare.sizeHint().width());
        }
        return need;
      };
      const int boxWidth = std::max(natural(boxes) - 20, textNeed(boxes));
      for (int b = 0; b < 2; ++b) {
        QWidget* w[3];
        for (int k = 0; k < 3; ++k)
          w[k] = panel->findChild<QWidget*>(boxes[b * 3 + k]);
        QWidget* group = w[0]->parentWidget();
        for (int k = 0; k < 3; ++k)
          if (w[k]->width() != boxWidth)
            throw std::runtime_error(boxes[b * 3 + k].toStdString() + " is not the compact width");
        const int y = w[0]->mapTo(group, QPoint()).y();
        for (int k = 1; k < 3; ++k) {
          if (w[k]->mapTo(group, QPoint()).y() != y)
            throw std::runtime_error("box buttons are not on one row");
          if (w[k]->mapTo(group, QPoint()).x() <= w[k - 1]->mapTo(group, QPoint()).x())
            throw std::runtime_error("box buttons are not in the order Auto, Manual, Disable");
        }
        if (std::abs(centreOf(w[1], group) - group->width() / 2) > 14)
          throw std::runtime_error("box button row is not centred");
      }
      const QStringList geo = {"geometryAutoDeskewButton", "geometryAutoObliqueButton", "geometryResetButton"};
      int textNeeds = 0;
      for (const auto& n : geo) {
        QPushButton bare(panel->findChild<QPushButton*>(n)->text(), panel);
        bare.setStyleSheet("QPushButton { min-width: 0px; }");
        bare.ensurePolished();
        textNeeds = std::max(textNeeds, bare.sizeHint().width());
      }
      const int geoWidth = std::max(natural(geo) - 20, textNeeds);
      QWidget* g[3];
      for (int k = 0; k < 3; ++k) {
        g[k] = panel->findChild<QWidget*>(geo[k]);
        if (g[k]->width() != geoWidth)
          throw std::runtime_error(geo[k].toStdString() + " is not the compact width");
      }
      QWidget* group = g[0]->parentWidget();
      if (g[0]->mapTo(group, QPoint()).y() != g[1]->mapTo(group, QPoint()).y()
          || g[2]->mapTo(group, QPoint()).y() <= g[0]->mapTo(group, QPoint()).y())
        throw std::runtime_error("Deskew section: Reset is not below Auto deskew and Auto oblique");
      const int pairCentre = (centreOf(g[0], group) + centreOf(g[1], group)) / 2;
      if (std::abs(centreOf(g[2], group) - pairCentre) > 2 || std::abs(pairCentre - group->width() / 2) > 14)
        throw std::runtime_error("Deskew section rows are not centred");
      std::cout << "Select Content: box buttons " << boxWidth
                << " px in the order Auto, Manual, Disable; Deskew buttons " << geoWidth << " px, Reset centred below"
                << std::endl;
    }
    if (!shots.isEmpty())
      panel->grab().save(QString("%1/stage%2.png").arg(shots).arg(i + 1));
  }
  // Trim scan starts closed in every project, even after it was opened.
  child<QAction>(window, "actionSwitchFilter1")->trigger();
  waitForIdle(window, 30s, "the Fix Orientation stage to open");
  auto* trim = window.findChild<CollapsibleGroupBox*>("trimGroupBox");
  if (!trim || !trim->isCollapsed())
    throw std::runtime_error("Trim scan is not collapsed when the project opens");
  trim->setCollapsed(false);
  settle();
  Access::closeWithoutSaving(window);
  settle();
  window.openProject(path);
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the project to open again");
  waitForIdle(window, 30s, "the project to open again");
  child<QAction>(window, "actionSwitchFilter1")->trigger();
  waitForIdle(window, 30s, "the Fix Orientation stage to open again");
  trim = window.findChild<CollapsibleGroupBox*>("trimGroupBox");
  if (!trim || !trim->isCollapsed())
    throw std::runtime_error("Trim scan stays open in the next project");
  std::cout << "Trim scan collapsed when a project opens, also after it was opened before" << std::endl;
  // Select Content: Page Box and Content Box each apply only their own box.
  child<QAction>(window, "actionSwitchFilter4")->trigger();
  waitForIdle(window, 30s, "the Select Content stage to open");
  for (const char* name : {"applyPageBoxButton", "applyToBtn"}) {
    QPushButton* button = nullptr;  // other stages have an applyToBtn too
    for (auto* w : window.findChildren<QPushButton*>(name))
      for (QWidget* up = w; up; up = up->parentWidget())
        if (QString::fromLatin1(up->metaObject()->className()) == "select_content::OptionsWidget")
          button = w;
    if (!button)
      throw std::runtime_error(std::string("missing ") + name);
    auto* group
        = qobject_cast<CollapsibleGroupBox*>(button->parentWidget()->parentWidget()->findChild<CollapsibleGroupBox*>());
    if (group && group->isCollapsed())
      group->setCollapsed(false);
    settle();
    button->click();
    QDialog* dialog = nullptr;
    const auto applyDialogShown = [&] {
      for (auto* w : QApplication::topLevelWidgets())
        if (QString::fromLatin1(w->metaObject()->className()) == "select_content::ApplyDialog" && w->isVisible())
          dialog = qobject_cast<QDialog*>(w);
      return dialog != nullptr;
    };
    waitUntil(applyDialogShown, 5s, std::string("the Apply dialog from ") + name);
    auto* pageBox = dialog->findChild<QCheckBox*>("applyPageBoxOption");
    auto* contentBox = dialog->findChild<QCheckBox*>("applyContentBoxOption");
    const bool wantPage = std::string(name) == "applyPageBoxButton";
    std::cout << name << ": " << dialog->windowTitle().toStdString() << std::endl;
    if (pageBox->isChecked() != wantPage || contentBox->isChecked() == wantPage)
      throw std::runtime_error(std::string("wrong box applied by ") + name);
    dialog->reject();
    settle();
  }
}

// Project info window: facts, live update, unsaved changes, begun date kept across a save and
// reopen (and never added to an older project's file), Clear cache keeps thumbnails, Copy all.
// Tools > Create comic book file: cover rules and names, drops on the cover slots, a CBR and a
// CBZ checked with WinRAR's own tools and with Windows' tar (libarchive), JPG only, cancel, and
// the settings kept in the project file. Pages and covers are made here; nothing outside the
// folder of the project copy is written.
// Teal accents and rounded controls (1.0.40), in the dark and the light scheme, measured in the
// window itself: the Go pill, the selected stage, the thumbnail outline, section titles and
// chevrons, checked boxes, no old blue, and no "Apply to…" cut off however narrow the panel.
// Screenshots for the manual, off screen, driven by a JSON file of scenes (Light scheme unless a
// scene says "scheme":"dark"). The file: {"scenes":[{...}, ...]}. Each scene:
//   "name": output file name without .png
//   "stage": 1..6, "page": "page-003" (image file name) or a 1-based number in thumbnail order
//   "tab": "Output" | "Picture zones" | "Fill zones" | "Dewarping" | "Despeckling" (Output stage)
//   "size": [w, h] the window in logical pixels (default 1517 x 864 = 1896 x 1080 at 125%)
//   "actions": run before the grab, in order:
//     {"click": "<objectName>", "times": n}       a button
//     {"check": "<objectName>", "value": true}    a check box or checkable button
//     {"combo": "<objectName>", "text": "..."}    a drop-down list entry
//     {"spin": "<objectName>", "value": 12.5}     a number field
//     {"text": "<objectName>", "value": "..."}    a text field
//     {"expand": "<section title>"} / {"collapse": "<section title>"}
//     {"key": "Alt+3"}                            a key on the main window
//     {"thumbs": "top" | "selected"}              scroll the thumbnails
//     {"wait": 500}
//   "grab": "window" | "stages" | "row" | "box:<title>" | "widget:<objectName>" | "view" (the
//           page area with its tabs)
//   "include": ["widget:<objectName>", "box:<title>", ...] also inside the picture
//   "pad": n logical pixels around the grabbed area
//   "annotate": [{"rect": "<target as in grab/include>", "pad": 4}]  red rectangles
//   "after": actions run after the grab (to put the state back)
//   More actions: {"trigger": "<QAction objectName>"} (menu items, e.g. actionSettings),
//     {"clickText": "Solid"} (a visible button by its text), {"tabText": "Processing"} (a tab),
//     {"dock": "thumbnails" | "filters", "width": 360}
//   "grab": "dialog" pictures the dialog the actions open, after its "dialogActions";
//     "toplevel:<objectName>" a separate window (Project info, comic book window)
//   "dialogAnswer": "accept" | "cancel" for dialogs that open (default: a question box is
//     accepted, e.g. "Convert and continue"; other dialogs are cancelled)
//   "crop": [x, y, w, h] in logical pixels from the grabbed area's corner; "scale": 0.8
// Every target or action that is not found is reported and the scene is still saved.
void HomeScreenChecks::scenes(const QString& path, const QString& scenesFile, const QString& outDir) {
  QFile f(scenesFile);
  if (!f.open(QIODevice::ReadOnly))
    throw std::runtime_error("cannot read " + scenesFile.toStdString());
  const QJsonArray list = QJsonDocument::fromJson(f.readAll()).object().value("scenes").toArray();
  if (list.isEmpty())
    throw std::runtime_error("no scenes in " + scenesFile.toStdString());
  ColorSchemeManager::instance().setColorScheme(LightColorScheme());
  QDir().mkpath(outDir);
  MainWindow window;
  window.resize(1517, 864);
  window.show();
  window.openProject(path);
  // A screenshot tool: besides the finished page job, the panels' delayed updates must show in the picture.
  auto afterAction = [&] {
    waitForIdle(window, 120s, "the page to be processed");
    holdFor(300ms, "delayed panel updates before the screenshot");
  };
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the project to open");
  afterAction();
  auto visibleNamed = [&](const QString& name) -> QWidget* {
    QWidget* any = nullptr;
    for (QWidget* w : window.findChildren<QWidget*>(name)) {
      if (w->isVisible())
        return w;
      if (!any)
        any = w;
    }
    return any;
  };
  auto sectionShell = [&](const QString& title) -> QWidget* {
    for (QLabel* l : window.findChildren<QLabel*>("outputSectionTitle")) {
      if (l->isVisible() && l->text() == title)
        return l->parentWidget()->parentWidget();
    }
    for (QGroupBox* g : window.findChildren<QGroupBox*>()) {
      if (g->isVisible() && g->title() == title)
        return g;
    }
    return nullptr;
  };
  auto collapsible = [&](const QString& title) -> CollapsibleGroupBox* {
    for (QLabel* l : window.findChildren<QLabel*>("outputSectionTitle")) {
      if (l->text() == title) {
        if (auto* g = l->parentWidget()->parentWidget()->findChild<CollapsibleGroupBox*>())
          return g;
      }
    }
    for (CollapsibleGroupBox* g : window.findChildren<CollapsibleGroupBox*>()) {
      if (g->title() == title)
        return g;
    }
    return nullptr;
  };
  auto rectOf = [&](const QString& spec) -> QRect {  // in window coordinates
    QWidget* w = nullptr;
    if (spec == "window")
      return window.rect();
    if (spec == "stages")
      w = filterList(window);
    else if (spec == "view")
      w = window.findChild<QWidget*>("imageViewFrame") ? window.findChild<QWidget*>("imageViewFrame")->parentWidget()
                                                       : nullptr;
    else if (spec.startsWith("box:"))
      w = sectionShell(spec.mid(4));
    else if (spec.startsWith("widget:"))
      w = visibleNamed(spec.mid(7));
    if (spec == "row") {
      const QModelIndexList picked = filterList(window)->selectionModel()->selectedRows(0);
      const int row = picked.isEmpty() ? 0 : picked.front().row();
      QHeaderView* h = filterList(window)->verticalHeader();
      const QPoint top = filterList(window)->viewport()->mapTo(&window, QPoint(0, h->sectionViewportPosition(row)));
      return QRect(QPoint(filterList(window)->mapTo(&window, QPoint(0, 0)).x(), top.y()),
                   QSize(filterList(window)->width(), h->sectionSize(row)));
    }
    if (!w || !w->isVisible())
      return QRect();
    return QRect(w->mapTo(&window, QPoint(0, 0)), w->size());
  };
  auto runActions = [&](const QString& scene, const QJsonArray& actions) {
    for (const QJsonValue& v : actions) {
      const QJsonObject a = v.toObject();
      auto report
          = [&](const QString& what) { std::cout << scene.toStdString() << ": " << what.toStdString() << std::endl; };
      if (a.contains("click")) {
        auto* b = qobject_cast<QAbstractButton*>(visibleNamed(a.value("click").toString()));
        if (!b) {
          report("no button " + a.value("click").toString());
          continue;
        }
        for (int i = 0; i < std::max(1, a.value("times").toInt(1)); ++i) {
          b->click();
          afterAction();
        }
      } else if (a.contains("check")) {
        auto* b = qobject_cast<QAbstractButton*>(visibleNamed(a.value("check").toString()));
        if (!b) {
          report("no check box " + a.value("check").toString());
          continue;
        }
        if (b->isChecked() != a.value("value").toBool(true))
          b->click();
        afterAction();
      } else if (a.contains("combo")) {
        auto* c = qobject_cast<QComboBox*>(visibleNamed(a.value("combo").toString()));
        const int i = c ? c->findText(a.value("text").toString()) : -1;
        if (i < 0) {
          report("no combo or entry " + a.value("combo").toString() + " = " + a.value("text").toString());
          continue;
        }
        c->setCurrentIndex(i);
        emit c->activated(i);
        afterAction();
      } else if (a.contains("spin")) {
        QWidget* w = visibleNamed(a.value("spin").toString());
        if (auto* d = qobject_cast<QDoubleSpinBox*>(w)) {
          d->setValue(a.value("value").toDouble());
          emit d->editingFinished();
        } else if (auto* s = qobject_cast<QSpinBox*>(w)) {
          s->setValue(a.value("value").toInt());
          emit s->editingFinished();
        } else {
          report("no number field " + a.value("spin").toString());
          continue;
        }
        afterAction();
      } else if (a.contains("text")) {
        auto* e = qobject_cast<QLineEdit*>(visibleNamed(a.value("text").toString()));
        if (!e) {
          report("no text field " + a.value("text").toString());
          continue;
        }
        e->setText(a.value("value").toString());
        emit e->textEdited(e->text());
        emit e->editingFinished();
        afterAction();
      } else if (a.contains("expand") || a.contains("collapse")) {
        const bool open = a.contains("expand");
        CollapsibleGroupBox* g = collapsible(a.value(open ? "expand" : "collapse").toString());
        if (!g) {
          report("no section " + a.value(open ? "expand" : "collapse").toString());
          continue;
        }
        g->setCollapsed(!open);
        afterAction();
      } else if (a.contains("key")) {
        const QKeySequence k(a.value("key").toString());
        if (k.isEmpty()) {
          report("bad key " + a.value("key").toString());
          continue;
        }
        window.activateWindow();
        QTest::keySequence(&window, k);
        afterAction();
      } else if (a.contains("thumbs")) {
        if (a.value("thumbs").toString() == "top")
          thumbView(window)->verticalScrollBar()->setValue(0);
        else
          thumbView(window)->ensureVisible(Access::thumbnails(window).selectionLeaderSceneRect());
        settle();
      } else if (a.contains("trigger")) {
        QAction* act = nullptr;
        for (QAction* x : window.findChildren<QAction*>(a.value("trigger").toString())) {
          act = x;
          break;
        }
        if (!act) {
          report("no menu action " + a.value("trigger").toString());
          continue;
        }
        act->trigger();
        afterAction();
      } else if (a.contains("clickText")) {
        const QString want = a.value("clickText").toString();
        QAbstractButton* hit = nullptr;
        for (QAbstractButton* b : window.findChildren<QAbstractButton*>()) {
          if (b->isVisible() && QString(b->text()).remove('&') == want) {
            hit = b;
            break;
          }
        }
        if (!hit) {
          report("no button with text " + want);
          continue;
        }
        hit->click();
        afterAction();
      } else if (a.contains("tabText")) {
        bool found = false;
        for (QTabWidget* t : window.findChildren<QTabWidget*>()) {
          if (!t->isVisible())
            continue;
          for (int i = 0; i < t->count(); ++i) {
            if (QString(t->tabText(i)).remove('&') == a.value("tabText").toString()) {
              t->setCurrentIndex(i);
              found = true;
            }
          }
        }
        if (!found)
          report("no tab " + a.value("tabText").toString());
        settle();
      } else if (a.contains("dock")) {
        QDockWidget* d
            = a.value("dock").toString() == "filters" ? filterDockWidget(window) : thumbnailsDockWidget(window);
        window.resizeDocks({d}, {a.value("width").toInt()}, Qt::Horizontal);
        settle();
      } else if (a.contains("wait")) {
        holdFor(std::chrono::milliseconds(a.value("wait").toInt()), "wait requested by the scene file");
      } else {
        report("unknown action");
      }
    }
  };
  const QStringList tabs{"Output", "Picture zones", "Fill zones", "Dewarping", "Despeckling"};
  int saved = 0;
  // The final picture: "crop":[x,y,w,h] (logical, from the grabbed area's corner), "scale": f.
  auto finish = [](QPixmap shot, const QJsonObject& s) {
    const QJsonArray crop = s.value("crop").toArray();
    if (crop.size() == 4) {
      const qreal d = shot.devicePixelRatio();
      shot = shot.copy(
          QRectF(crop[0].toDouble() * d, crop[1].toDouble() * d, crop[2].toDouble() * d, crop[3].toDouble() * d)
              .toRect());
    }
    const double scale = s.value("scale").toDouble(1.0);
    if (scale > 0 && std::abs(scale - 1.0) > 1e-6) {
      shot = shot.scaled((QSizeF(shot.size()) * scale).toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return shot;
  };
  // Questions and dialogs: a scene with "grab":"dialog" pictures the dialog its actions open
  // (after its "dialogActions"); every dialog is then answered: "dialogAnswer" "accept" or
  // "cancel" (default: a question box gets its accept button, other dialogs are cancelled).
  QJsonObject current;
  QString currentName;
  bool dialogGrabbed = false;
  QTimer watch;
  watch.setInterval(100);
  QObject::connect(&watch, &QTimer::timeout, [&] {
    QWidget* m = QApplication::activeModalWidget();
    if (!m || m->property("staSceneSeen").toBool())
      return;
    m->setProperty("staSceneSeen", true);
    QPointer<QWidget> guard(m);
    QTimer::singleShot(500, m, [&, guard] {
      if (!guard)
        return;
      QWidget* dlg = guard.data();
      const QString title = dlg->windowTitle();
      if (current.value("grab").toString() == "dialog" && !dialogGrabbed) {
        runActions(currentName + " (dialog)", current.value("dialogActions").toArray());
        settle();
        if (guard) {
          const QPixmap shot = finish(dlg->grab(), current);
          shot.save(outDir + "/" + currentName + ".png");
          std::cout << currentName.toStdString() << ": dialog '" << title.toStdString() << "' " << shot.width() << "x"
                    << shot.height() << std::endl;
          dialogGrabbed = true;
        }
      } else {
        std::cout << currentName.toStdString() << ": answered dialog '" << title.toStdString() << "'" << std::endl;
      }
      if (!guard)
        return;
      const QString answer = current.value("dialogAnswer").toString();
      if (auto* box = qobject_cast<QMessageBox*>(dlg)) {
        QAbstractButton* yes = nullptr;
        for (QAbstractButton* b : box->buttons()) {
          const auto role = box->buttonRole(b);
          if (role == QMessageBox::AcceptRole || role == QMessageBox::YesRole) {
            yes = b;
            break;
          }
        }
        if (answer != "cancel" && yes)
          yes->click();
        else
          box->reject();
      } else if (auto* d = qobject_cast<QDialog*>(dlg)) {
        if (answer == "accept")
          d->accept();
        else
          d->reject();
      } else {
        dlg->close();
      }
    });
  });
  watch.start();
  for (const QJsonValue& value : list) {
    const QJsonObject s = value.toObject();
    const QString name = s.value("name").toString();
    if (name.isEmpty())
      continue;
    const QJsonArray size = s.value("size").toArray();
    window.resize(size.size() == 2 ? QSize(size[0].toInt(), size[1].toInt()) : QSize(1517, 864));
    const int stage = s.value("stage").toInt(6);
    switch (stage) {
      case 1:
        Access::switchStage(window, 1);
        break;
      case 2:
        Access::switchStage(window, 2);
        break;
      case 3:
        Access::switchStage(window, 3);
        break;
      case 4:
        Access::switchStage(window, 4);
        break;
      case 5:
        Access::switchStage(window, 5);
        break;
      default:
        Access::switchStage(window, 6);
        break;
    }
    afterAction();
    const QJsonValue page = s.value("page");
    PageInfo target;
    const PageSequence seq = Access::thumbnails(window).toPageSequence();
    if (page.isString()) {
      for (const PageInfo& p : seq) {
        if (QFileInfo(p.imageId().filePath()).completeBaseName() == page.toString()) {
          target = p;
          break;
        }
      }
    } else if (page.isDouble() && page.toInt() >= 1 && size_t(page.toInt()) <= seq.numPages()) {
      target = seq.pageAt(size_t(page.toInt() - 1));
    }
    if (!target.isNull())
      Access::goToPage(window, target.id());
    else if (!page.isUndefined())
      std::cout << name.toStdString() << ": no page " << page.toVariant().toString().toStdString() << std::endl;
    afterAction();
    const int tab = tabs.indexOf(s.value("tab").toString());
    if (stage == 6 && tab >= 0) {
      window.activateWindow();
      QTest::keyClick(&window, Qt::Key(Qt::Key_1 + tab), Qt::AltModifier);
      afterAction();
      settle();
    }
    current = s;
    currentName = name;
    dialogGrabbed = false;
    runActions(name, s.value("actions").toArray());
    settle();
    if (s.value("grab").toString() == "dialog") {
      try {
        waitUntil([&] { return dialogGrabbed; }, 10s, "the scene's dialog to open");
      } catch (const std::runtime_error&) {
        // Not an error of the tool: the scene is reported as "no dialog opened" below and the run goes on.
      }
      if (dialogGrabbed)
        ++saved;
      else
        std::cout << name.toStdString() << ": no dialog opened" << std::endl;
      runActions(name + " (after)", s.value("after").toArray());
      continue;
    }
    if (s.value("grab").toString().startsWith("toplevel:")) {
      QWidget* top = nullptr;
      for (QWidget* w : QApplication::topLevelWidgets()) {
        if (w->isVisible() && w->objectName() == s.value("grab").toString().mid(9))
          top = w;
      }
      if (!top) {
        std::cout << name.toStdString() << ": no window " << s.value("grab").toString().mid(9).toStdString()
                  << std::endl;
      } else {
        const QPixmap shot = finish(top->grab(), s);
        shot.save(outDir + "/" + name + ".png");
        std::cout << name.toStdString() << ": " << shot.width() << "x" << shot.height() << std::endl;
        ++saved;
      }
      runActions(name + " (after)", s.value("after").toArray());
      continue;
    }
    QRect area = rectOf(s.value("grab").toString("window"));
    if (area.isNull()) {
      std::cout << name.toStdString() << ": grab target not found: " << s.value("grab").toString().toStdString()
                << std::endl;
      area = window.rect();
    }
    for (const QJsonValue& inc : s.value("include").toArray()) {
      const QRect r = rectOf(inc.toString());
      if (r.isNull())
        std::cout << name.toStdString() << ": include not found: " << inc.toString().toStdString() << std::endl;
      else
        area = area.united(r);
    }
    const int pad = s.value("pad").toInt(0);
    area = area.adjusted(-pad, -pad, pad, pad).intersected(window.rect());
    QPixmap shot = window.grab(area);
    const QJsonArray notes = s.value("annotate").toArray();
    if (!notes.isEmpty()) {
      QPainter p(&shot);
      p.setRenderHint(QPainter::Antialiasing);
      p.setPen(QPen(QColor(220, 30, 30), 3));
      for (const QJsonValue& n : notes) {
        const QJsonObject o = n.toObject();
        const QRect r = rectOf(o.value("rect").toString());
        if (r.isNull()) {
          std::cout << name.toStdString() << ": annotate target not found" << std::endl;
          continue;
        }
        const int np = o.value("pad").toInt(4);
        p.drawRect(QRectF(r.adjusted(-np, -np, np, np).translated(-area.topLeft())));
      }
    }
    shot = finish(shot, s);
    shot.save(outDir + "/" + name + ".png");
    std::cout << name.toStdString() << ": " << shot.width() << "x" << shot.height() << std::endl;
    ++saved;
    runActions(name + " (after)", s.value("after").toArray());
  }
  watch.stop();
  Access::closeWithoutSaving(window);
  std::cout << saved << " scenes saved" << std::endl;
}

static int manualScenesMode(const QStringList& args) {
  return scenario::runGuarded([&] { HomeScreenChecks::scenes(args[2], args[3], args[4]); });
}

void scenario::registerLookModes(std::vector<ScenarioMode>& modes) {
  modes.push_back(pathMode("--theme-project", &HomeScreenChecks::theme));
  modes.push_back(windowMode("--panel-style-project", &HomeScreenChecks::panelStyle));
  modes.push_back({"--manual-scenes", 3, 3, "<project> <scenes json> <output folder>", manualScenesMode});
}
