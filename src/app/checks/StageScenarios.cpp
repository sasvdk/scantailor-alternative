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

void HomeScreenChecks::autoContent(MainWindow& window, const QString& path, const QStringList& names) {
  auto childByAttribute = [](const QDomElement& parent, const QString& tag, const QString& key, const QString& value) {
    for (auto child = parent.firstChildElement(tag); !child.isNull(); child = child.nextSiblingElement(tag)) {
      if (child.attribute(key) == value) {
        return child;
      }
    }
    return QDomElement();
  };

  window.show();
  window.openProject(path);
  Access::switchStage(window, 4);
  require(window.windowTitle().contains("ScanTailor Alternative " VERSION), "Unexpected window title");
  Access::showAboutDialog(window);
  auto* about = window.findChild<QDialog*>("AboutDialog");
  require(about && about->windowTitle() == "ScanTailor Alternative", "Unexpected About title");
  auto* lead = about->findChild<QLabel*>("alternativeLeadName");
  auto* role = about->findChild<QLabel*>("alternativeLeadTitle");
  auto* version = about->findChild<QLabel*>("version");
  require(lead && lead->text() == "SAS" && role && role->text() == "Lead Developer of Alternative version",
          "Alternative author credit is missing");
  require(version && version->text() == "version " VERSION, "Unexpected About version");
  about->close();

  QTemporaryDir snapshots;
  require(snapshots.isValid(), "Cannot create an Auto Content test snapshot");
  const auto snapshot = snapshots.filePath("auto.ScanTailor");
  const auto pages = window.allPages();
  for (const auto& name : names) {
    PageInfo page;
    for (const auto& item : pages) {
      if (QFileInfo(item.imageId().filePath()).completeBaseName() == name) {
        page = item;
        break;
      }
    }
    require(!page.isNull(), "Auto Content fixture page not found");
    Access::goToPage(window, page.id());
    auto* button = window.findChild<QPushButton*>("contentDetectAutoBtn");
    require(button, "Content Box Auto button is missing");
    waitUntil([&] { return button->isEnabled() && Access::scheduler(window).interactiveIdle(); }, 15s,
              "Select Content to finish");
    require(!window.findChild<QObject*>("contentDetectorComparison"), "Comparison controls are still present");
    auto* pageOptions = window.findChild<QGroupBox*>("pageDetectOptions");
    auto* contentGroup = window.findChild<QGroupBox*>("contentBoxGroup");
    require(pageOptions && contentGroup, "Select Content groups are missing");
    const bool pageOptionsHidden = pageOptions->isHidden();
    const QRect contentGroupGeometry = contentGroup->geometry();
    button->click();
    QCoreApplication::sendPostedEvents(&window, QEvent::MetaCall);
    require(pageOptions->isHidden() == pageOptionsHidden && contentGroup->geometry() == contentGroupGeometry,
            "Content Box Auto moved the sidebar controls during refresh");
    waitUntil([&] { return button->isEnabled() && Access::scheduler(window).interactiveIdle(); }, 15s,
              "Select Content to finish");
    require(pageOptions->isHidden() == pageOptionsHidden && contentGroup->geometry() == contentGroupGeometry,
            "Content Box Auto moved the sidebar controls after refresh");
    require(Access::save(window, snapshot), "Cannot save the detected content box");

    QFile file(snapshot);
    QDomDocument doc;
    require(file.open(QIODevice::ReadOnly) && doc.setContent(&file), "Cannot read Auto Content snapshot");
    const auto root = doc.documentElement();
    const auto fileId = childByAttribute(root.firstChildElement("files"), "file", "name",
                                         QFileInfo(page.imageId().filePath()).fileName())
                            .attribute("id");
    const auto imageId = childByAttribute(root.firstChildElement("images"), "image", "fileId", fileId).attribute("id");
    const auto pageId = childByAttribute(root.firstChildElement("pages"), "page", "imageId", imageId).attribute("id");
    const auto filter = root.firstChildElement("filters").firstChildElement("select-content");
    const auto params = childByAttribute(filter, "page", "id", pageId).firstChildElement("params");
    const auto box = XmlUnmarshaller::rectF(params.firstChildElement("content-rect"));
    require(params.attribute("contentDetectionMode") == "auto" && box.isValid(), "Auto Content did not save a box");
    std::cout << name.toStdString() << " Auto " << box.x() << ' ' << box.y() << ' ' << box.width() << ' '
              << box.height() << std::endl;
  }
  Access::closeWithoutSaving(window);
}

// 1.0.86: on a page processed before, the Deskew panel shows the stored values at once, not "?"
// and disabled buttons until processing is done.
// 1.0.91: the side panel right after a stage switch must already look as it will after
// processing: same values, same enabled state, same positions. Prints every difference.
std::map<QString, QString> HomeScreenChecks::panelState(MainWindow& window) {
  std::map<QString, QString> state;
  QWidget* panel = Access::optionsWidget(window);
  if (!panel)
    return state;
  state["panel size"] = QString("%1x%2").arg(panel->width()).arg(panel->height());
  if (auto* outer = panel->parentWidget())
    state["panel parent size"]
        = QString("%1x%2 %3").arg(outer->width()).arg(outer->height()).arg(outer->metaObject()->className());
  int n = 0;
  for (QWidget* w : panel->findChildren<QWidget*>()) {
    if (!w->isVisibleTo(panel))
      continue;
    QString kind, value;
    if (auto* b = qobject_cast<QAbstractButton*>(w)) {
      kind = "button";
      value = b->text() + (b->isChecked() ? " [on]" : "");
    } else if (auto* sb = qobject_cast<QAbstractSpinBox*>(w)) {
      kind = "field";
      value = sb->text();
    } else if (auto* c = qobject_cast<QComboBox*>(w)) {
      kind = "combo";
      value = c->currentText();
    } else if (auto* l = qobject_cast<QLabel*>(w)) {
      kind = "label";
      value = l->text().left(40);
    } else
      continue;
    const QPoint at = w->mapTo(panel, QPoint(0, 0));
    const QString key = kind + " " + (w->objectName().isEmpty() ? QString("#%1").arg(n) : w->objectName());
    ++n;
    state[key] = QString("%1 | %2 | at %3,%4 %5x%6")
                     .arg(value, w->isEnabled() ? "enabled" : "DISABLED")
                     .arg(at.x())
                     .arg(at.y())
                     .arg(w->width())
                     .arg(w->height());
  }
  return state;
}

void HomeScreenChecks::panelSteady(MainWindow& window, const QString& path, int pageIndex) {
  window.resize(1400, qEnvironmentVariableIsSet("STA_PANEL_WINDOW_HEIGHT")
                          ? qEnvironmentVariableIntValue("STA_PANEL_WINDOW_HEIGHT")
                          : 900);
  window.show();
  window.openProject(path);
  settle();
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  waitForIdle(window, 60s, "the panel steady check");
  Access::goToPage(window, window.allPages().pageAt(pageIndex).id());
  waitForIdle(window, 60s, "the panel steady check");
  int differences = 0;
  std::vector<Qt::Key> order{Qt::Key_1, Qt::Key_2, Qt::Key_3, Qt::Key_4, Qt::Key_5, Qt::Key_6};
  if (qEnvironmentVariableIsSet("STA_PANEL_ORDER")) {
    order.clear();
    for (const auto& part : qEnvironmentVariable("STA_PANEL_ORDER").split(','))
      order.push_back(Qt::Key(Qt::Key_0 + part.toInt()));
  }
  for (int round = 0; round < 2; ++round)
    for (Qt::Key k : order) {
      QTest::keyClick(&window, k, Qt::ControlModifier);
      // Straight after the switch, before Qt runs any posted layout (1.0.92): what the first paint shows.
      const auto before = panelState(window);
      const bool doneAlready = Access::scheduler(window).interactiveIdle();
      waitForIdle(window, 60s, "the panel steady check");
      const auto after = panelState(window);
      int stageDiff = 0;
      for (const auto& [key, value] : after) {
        auto it = before.find(key);
        const QString was = it == before.end() ? "(not shown)" : it->second;
        if (was != value) {
          ++stageDiff;
          std::cout << "  " << (round ? "again" : "first") << " stage " << (k - Qt::Key_0) << " " << key.toStdString()
                    << ": " << was.toStdString() << "  ->  " << value.toStdString() << std::endl;
        }
      }
      for (const auto& [key, value] : before)
        if (!after.count(key)) {
          ++stageDiff;
          std::cout << "  " << (round ? "again" : "first") << " stage " << (k - Qt::Key_0) << " " << key.toStdString()
                    << ": " << value.toStdString() << "  ->  (hidden)" << std::endl;
        }
      {
        std::cout << (round ? "again" : "first") << " stage " << (k - Qt::Key_0) << ": " << stageDiff
                  << " differences (" << before.size() << " controls"
                  << (doneAlready ? ", already processed at the snapshot" : "") << ")" << std::endl;
        differences += stageDiff;
      }
    }
  Access::closeWithoutSaving(window);
  if (differences)
    throw std::runtime_error(std::to_string(differences) + " panel differences between a stage switch and its result");
  std::cout << "panel steady ok" << std::endl;
}

void HomeScreenChecks::deskewPanelInstant(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  settle();
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  waitForIdle(window, 30s, "the Deskew panel check");
  QTest::keyClick(&window, Qt::Key_3, Qt::ControlModifier);
  waitForIdle(window, 30s, "the Deskew panel check");
  QWidget* panel = Access::session(window).stages()->deskewFilter()->optionsPanel();
  require(panel, "no Deskew panel");
  auto* angle = panel->findChild<QDoubleSpinBox*>("angleSpinBox");
  auto* autoBtn = panel->findChild<QAbstractButton*>("autoBtn");
  require(angle && autoBtn, "Deskew controls not found");
  const auto pages = window.allPages();
  int checked = 0;
  for (int n : {10, 11, 12, 40}) {
    const PageInfo page = pages.pageAt(n);
    Access::goToPage(window, page.id());
    // No waiting: this is what the panel shows the moment the page opens.
    const bool known = angle->isEnabled() && autoBtn->isEnabled() && angle->specialValueText().isEmpty() == true
                       && angle->text() != QStringLiteral("?");
    const QString shown = angle->text();
    waitForIdle(window, 30s, "the Deskew panel check");
    std::cout << "page " << n + 1 << ": at once '" << shown.toStdString() << "', after processing '"
              << angle->text().toStdString() << "'" << std::endl;
    require(known, "the Deskew panel was not filled at once");
    require(shown == angle->text(), "the value shown at once differs from the processed one");
    ++checked;
  }
  std::cout << "deskew panel checks passed (" << checked << " pages)" << std::endl;
  // 1.0.87: Auto is measured once. A stored Auto angle stays on later visits (it used to be
  // measured again on every visit); a page marked for re-measuring is measured exactly once.
  {
    const auto settings = Access::session(window).stages()->deskewFilter()->settings();
    const PageInfo page = pages.pageAt(12), other = pages.pageAt(14);
    Access::goToPage(window, page.id());
    waitForIdle(window, 30s, "the Deskew panel check");
    const auto measured = settings->getPageParams(page.id());
    require(measured && measured->mode() == MODE_AUTO, "page 13 is not on Auto");
    const double real = measured->deskewAngle();
    settings->setPageParams(page.id(), deskew::Params(real + 2.5, measured->obliqueAngle(), measured->dependencies(),
                                                      MODE_AUTO, measured->obliqueMode()));
    Access::goToPage(window, other.id());
    waitForIdle(window, 30s, "the Deskew panel check");
    Access::goToPage(window, page.id());
    waitForIdle(window, 30s, "the Deskew panel check");
    const double kept = settings->getPageParams(page.id())->deskewAngle();
    settings->markForRemeasure(page.id());
    Access::goToPage(window, other.id());
    waitForIdle(window, 30s, "the Deskew panel check");
    Access::goToPage(window, page.id());
    waitForIdle(window, 30s, "the Deskew panel check");
    const double again = settings->getPageParams(page.id())->deskewAngle();
    std::cout << "auto once: measured " << real << ", stored " << real + 2.5 << " kept on revisit " << kept
              << ", after re-measure " << again << std::endl;
    require(std::abs(kept - (real + 2.5)) < 1e-9, "an Auto page was measured again on a revisit");
    require(std::abs(again - real) < 1e-9, "a page marked for re-measuring was not measured again");
  }
  Access::closeWithoutSaving(window);
}

// Select Content's Deskew row: Reset, Auto oblique, Auto deskew (hotkeys and buttons),
// content box detected again, and Apply To on the following pages.
// Trim panel in Select Content (1.0.54): placement, collapsed by default, linked chains,
// live trim of the current page, Apply To without stacking, trim kept through re-detection.
void HomeScreenChecks::contentTrim(MainWindow& window, const QString& path) {
  // As after an earlier session that closed the Trim section: its saved state is "collapsed".
  QSettings().setValue("CollapsibleGroupBox/contentTrimGroup/collapsed", true);
  window.show();
  window.openProject(path);
  settle();
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  // The trim applies 250 ms after the last change, so every wait here holds for 350 ms first.
  auto wait = [&] {
    holdFor(350ms, "trim applies 250 ms after the last change");
    waitForIdle(window, 30s, "the trim to be applied");
  };
  wait();
  scenario::activate(window);
  QTest::keyClick(&window, Qt::Key_4, Qt::ControlModifier);
  wait();
  const PageId page = scenario::pageNumbered(window, 37).id();
  Access::goToPage(window, page);
  wait();
  auto settings = Access::session(window).stages()->selectContentFilter()->settings();
  auto params = [&](const PageId& id) {
    auto p = settings->getPageParams(id);
    if (!p)
      throw std::runtime_error("no select content params");
    return *p;
  };
  QWidget* panel = nullptr;
  for (auto* w : window.findChildren<QWidget*>())
    if (QString::fromLatin1(w->metaObject()->className()) == "select_content::OptionsWidget" && w->isVisible())
      panel = w;
  auto* trim = window.findChild<CollapsibleGroupBox*>("contentTrimGroup");
  auto* size = window.findChild<QWidget*>("pageSizeCalculationGroup");
  auto* boxes = window.findChild<QWidget*>("pageBoxGroup");
  if (!panel || !trim || !size || !boxes)
    throw std::runtime_error("Select Content panel parts missing");
  auto* root = qobject_cast<QVBoxLayout*>(panel->layout());
  const int iBoxes = root->indexOf(boxes->parentWidget()), iTrim = root->indexOf(trim->parentWidget()),
            iSize = root->indexOf(size->parentWidget());
  std::cout << "panel order: page/content box group " << iBoxes << ", Trim " << iTrim << ", Page Size Calculation "
            << iSize << std::endl;
  if (!(iBoxes >= 0 && iBoxes < iTrim && iTrim < iSize))
    throw std::runtime_error("Trim panel is not between Page Box and Page Size Calculation");
  if (!trim->isCollapsed())
    throw std::runtime_error("Trim panel not collapsed by default");
  auto* applyTrim = window.findChild<QPushButton*>("applyTrimButton");
  if (!applyTrim || applyTrim->isVisible())
    throw std::runtime_error("Apply to… shown on the closed Trim section");
  const int closedHeader = applyTrim->parentWidget()->height();
  {
    // One click on the chevron opens it (1.0.59 needed two: the saved state closed it again).
    auto* chevron = trim->parentWidget()->findChild<QToolButton*>("collapseButton");
    if (!chevron)
      throw std::runtime_error("Trim chevron missing");
    QTest::mouseClick(chevron, Qt::LeftButton);
    settle();
    if (trim->isCollapsed())
      throw std::runtime_error("one click on the chevron did not open the Trim section");
    std::cout << "one click on the chevron opens Trim" << std::endl;
  }
  if (!applyTrim->isVisible())
    throw std::runtime_error("Apply to… hidden on the open Trim section");
  if (applyTrim->parentWidget()->height() != closedHeader)
    throw std::runtime_error("section header height changes with Apply to…");
  std::cout << "Apply to… hidden while closed, shown when open; header " << closedHeader << " px both ways"
            << std::endl;
  auto* top = window.findChild<QDoubleSpinBox*>("trimTopSpinBox");
  auto* bottom = window.findChild<QDoubleSpinBox*>("trimBottomSpinBox");
  auto* left = window.findChild<QDoubleSpinBox*>("trimLeftSpinBox");
  auto* right = window.findChild<QDoubleSpinBox*>("trimRightSpinBox");
  auto* tbLink = window.findChild<QToolButton*>("trimTopBottomLink");
  if (!top || !bottom || !left || !right || !tbLink)
    throw std::runtime_error("Trim fields missing");
  {
    // Centred like the Margins panel: about as much room left of the labels as right of the chains.
    QLabel* label = nullptr;
    for (auto* l : trim->findChildren<QLabel*>())
      if (l->buddy() == top)
        label = l;
    if (!label)
      throw std::runtime_error("Top label missing");
    const int leftGap = label->geometry().left(), rightGap = trim->width() - tbLink->geometry().right() - 1;
    std::cout << "Trim fields: " << leftGap << " px free on the left, " << rightGap << " px on the right" << std::endl;
    if (std::abs(leftGap - rightGap) > 16 || leftGap < 20)
      throw std::runtime_error("Trim fields not centred");
    // Same chain buttons and field width as the Margins panel in Page Layout.
    auto* lrLink = window.findChild<QToolButton*>("trimLeftRightLink");
    for (auto* b : {tbLink, lrLink})
      if (b->size() != QSize(20, 36) || b->iconSize() != QSize(18, 24) || b->autoRaise()
          || !b->styleSheet().contains("border: none"))
        throw std::runtime_error("Trim chain button differs from Margins");
    const int marginWidth = top->fontMetrics().horizontalAdvance(QStringLiteral("88,88")) + 34;
    for (auto* f : {top, bottom, left, right})
      if (f->width() != marginWidth)
        throw std::runtime_error("Trim field width differs from Margins");
    std::cout << "chains 20x36 with 18x24 icons, fields " << marginWidth << " px, as Margins" << std::endl;
  }
  panel->grab().save(qEnvironmentVariable("STA_TRIM_SHOT"));
  {
    // 1.0.61: typing in a Trim field. Fast keys are one change ("16" is 16 mm, not 1 mm), the box
    // on screen follows without reloading the page, and the box controls never flash.
    struct EnabledChanges : QObject {
      int count = 0;
      bool eventFilter(QObject* o, QEvent* e) override {
        if (e->type() == QEvent::EnabledChange)
          ++count;
        return QObject::eventFilter(o, e);
      }
    };
    EnabledChanges flashes;
    auto* contentGroup = window.findChild<QWidget*>("contentBoxGroup");
    contentGroup->installEventFilter(&flashes);
    auto shownView = [&] {
      select_content::ImageView* v = nullptr;
      for (auto* w : window.findChildren<select_content::ImageView*>())
        if (w->isVisible())
          v = w;
      return v;
    };
    auto* viewBefore = shownView();
    const QRectF before = params(page).contentRect();
    top->setFocus();
    top->selectAll();
    QTest::keyClicks(top, "16");
    holdFor(600ms, "typed quickly, then the trim debounce");
    wait();
    const auto typed = params(page);
    std::cout << "typed 16 quickly: field " << top->value() << ", trim " << typed.trimMm().top() << " mm, box top "
              << before.top() << " -> " << typed.contentRect().top() << ", shown "
              << (shownView() ? shownView()->shownContentRect().top() : -1) << ", box controls disabled "
              << flashes.count << " times" << std::endl;
    if (typed.trimMm().top() != 16.0 || typed.trimMm().bottom() != 16.0)
      throw std::runtime_error("typing 16 did not give a 16 mm trim");
    if (!shownView() || shownView() != viewBefore || shownView()->shownContentRect() != typed.contentRect())
      throw std::runtime_error("the box on screen does not follow the Trim fields");
    if (flashes.count != 0)
      throw std::runtime_error("the Page Box / Content Box controls flash while trimming");
    top->setValue(0);
    holdFor(600ms, "the trim debounce after the field is reset");
    wait();
    if (params(page).hasTrim() || params(page).contentRect() != before)
      throw std::runtime_error("trim 0 did not restore the box");
    contentGroup->removeEventFilter(&flashes);
  }
  const select_content::Params start = params(page);
  if (start.hasTrim())
    throw std::runtime_error("page starts with a trim");
  const QRectF base = start.contentRect();
  const QSizeF ppm = select_content::Params::pxPerMm(base, start.contentSizeMM());
  std::cout << "page-037 box " << base.width() << "x" << base.height() << " px, " << ppm.width() << " px/mm"
            << std::endl;
  auto expect = [&](const select_content::Params& p, const QRectF& from, double l, double t, double r, double b,
                    const char* step) {
    const QRectF want(from.left() + l * ppm.width(), from.top() + t * ppm.height(),
                      from.width() - (l + r) * ppm.width(), from.height() - (t + b) * ppm.height());
    const QRectF got = p.contentRect();
    std::cout << step << ": box " << got.left() << "," << got.top() << " " << got.width() << "x" << got.height()
              << " (want " << want.left() << "," << want.top() << " " << want.width() << "x" << want.height() << ")"
              << std::endl;
    auto near1 = [](double a, double c) { return std::abs(a - c) < 0.6; };
    if (!near1(got.left(), want.left()) || !near1(got.top(), want.top()) || !near1(got.right(), want.right())
        || !near1(got.bottom(), want.bottom()))
      throw std::runtime_error(std::string("wrong box after ") + step);
  };
  top->setValue(2.0);
  wait();
  if (bottom->value() != 2.0)
    throw std::runtime_error("linked bottom did not follow top");
  expect(params(page), base, 0, 2, 0, 2, "top 2 linked");
  left->setValue(1.0);
  wait();
  if (right->value() != 1.0)
    throw std::runtime_error("linked right did not follow left");
  expect(params(page), base, 1, 2, 1, 2, "left 1 linked");
  tbLink->click();
  bottom->setValue(0.0);
  wait();
  if (top->value() != 2.0)
    throw std::runtime_error("unlinked top changed with bottom");
  expect(params(page), base, 1, 2, 1, 0, "chain broken, bottom 0");
  top->setValue(3.0);
  wait();
  top->setValue(2.0);
  wait();
  expect(params(page), base, 1, 2, 1, 0, "top 3 then 2 (no stacking)");
  {
    auto p = params(page);
    QDomDocument doc;
    auto el = p.toXml(doc, "page");
    const select_content::Params back(el);
    if (back.trimMm().top() != 2.0 || back.trimMm().left() != 1.0
        || back.untrimmedContentRect() != p.untrimmedContentRect())
      throw std::runtime_error("trim lost in project XML");
  }
  // Apply To all pages, twice: every page is trimmed once from its own box.
  std::map<PageId, QRectF> before;
  for (const auto& p : window.allPages()) {
    auto sp = settings->getPageParams(p.id());
    if (sp && sp->contentDetectionMode() != MODE_DISABLED && !sp->contentRect().isEmpty())
      before[p.id()] = sp->contentRect();
  }
  before[page] = base;  // this page is already trimmed live
  auto applyAll = [&] {
    window.findChild<QPushButton*>("applyTrimButton")->click();
    QDialog* dialog = nullptr;
    auto findApplyDialog = [&] {
      for (auto* w : QApplication::topLevelWidgets())
        if (QString::fromLatin1(w->metaObject()->className()) == "select_content::ApplyDialog" && w->isVisible())
          dialog = qobject_cast<QDialog*>(w);
      return dialog != nullptr;
    };
    waitUntil(findApplyDialog, 10s, "the Apply Trim dialog");
    if (!dialog)
      throw std::runtime_error("Apply Trim dialog missing");
    dialog->findChild<QRadioButton*>("allPagesRB")->setChecked(true);
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    wait();
    for (int i = 0; i < 20; ++i) {
      if (auto* m = QApplication::activeModalWidget()) {
        std::cout << "message: " << m->windowTitle().toStdString() << std::endl;
        m->close();
      }
      settle();
    }
  };
  applyAll();
  std::map<PageId, QRectF> once;
  int trimmed = 0;
  for (const auto& [id, rect] : before) {
    auto p = params(id);
    once[id] = p.contentRect();
    if (id == page)
      continue;
    if (p.trimMm().left() != 1.0 || p.trimMm().top() != 2.0 || p.trimMm().bottom() != 0.0)
      throw std::runtime_error("page without the applied trim");
    if (p.untrimmedContentRect() != rect)
      throw std::runtime_error("untrimmed box is not the page's own box");
    if (p.contentRect().width() >= rect.width())
      throw std::runtime_error("page box not narrower after trim");
    ++trimmed;
  }
  std::cout << "Apply to all: " << trimmed << " other pages trimmed" << std::endl;
  if (trimmed < 50)
    throw std::runtime_error("too few pages trimmed");
  applyAll();
  for (const auto& [id, rect] : once)
    if (params(id).contentRect() != rect)
      throw std::runtime_error("second Apply stacked the trim");
  std::cout << "second Apply to all: no page changed" << std::endl;
  // Zero undoes it everywhere.
  tbLink->click();
  top->setValue(0.0);
  left->setValue(0.0);
  wait();
  applyAll();
  for (const auto& [id, rect] : before) {
    auto p = params(id);
    if (p.hasTrim() || p.contentRect() != rect)
      throw std::runtime_error("trim 0 did not restore the box");
  }
  std::cout << "trim 0 restores every box" << std::endl;
  // An Auto page keeps its trim when the box is detected again.
  top->setValue(2.0);
  wait();
  auto* contentAuto = window.findChild<QPushButton*>("contentDetectAutoBtn");
  if (params(page).contentDetectionMode() == MODE_AUTO) {
    QTest::mousePress(contentAuto, Qt::LeftButton);
    QTest::mouseRelease(contentAuto, Qt::LeftButton);
    wait();
    auto p = params(page);
    if (!p.hasTrim() || p.trimMm().top() != 2.0)
      throw std::runtime_error("trim lost on re-detection");
    expect(p, p.untrimmedContentRect(), 0, 2, 0, 2, "re-detected");
    if (top->value() != 2.0)
      throw std::runtime_error("fields do not show the page trim");
  }
  // Drawing or resizing the box by hand replaces the trim.
  if (auto* focus = QApplication::focusWidget())
    focus->clearFocus();  // as clicking the page: the keys are off while typing in a field
  window.findChild<QAction*>("actionBracketLeft")->trigger();
  wait();  // the [ key's action
  {
    auto p = params(page);
    auto* a = window.findChild<QAction*>("actionBracketLeft");
    std::cout << "after [: mode " << int(p.contentDetectionMode()) << " trim top " << p.trimMm().top() << " field "
              << top->value() << " action enabled " << (a && a->isEnabled()) << " focus "
              << (QApplication::focusWidget() ? QApplication::focusWidget()->objectName().toStdString()
                                              : std::string("none"))
              << std::endl;
  }
  if (params(page).hasTrim() || top->value() != 0.0)
    throw std::runtime_error("[ did not clear the trim");
  std::cout << "[ makes the box manual and clears the trim" << std::endl;
  {
    // The Margins panel in Page Layout uses the same compact fields and chains.
    window.resize(1600, 1000);  // a real screen's window, with the left column about as wide as the user's (~360 px)
    window.resizeDocks({child<QDockWidget>(window, "filterDockWidget")}, {360}, Qt::Horizontal);
    settle();
    child<QAction>(window, "actionSwitchFilter5")->trigger();
    wait();  // Page Layout (Ctrl+5)
    QWidget* layoutPanel = nullptr;
    for (auto* w : window.findChildren<QWidget*>())
      if (QString::fromLatin1(w->metaObject()->className()) == "page_layout::OptionsWidget" && w->isVisible())
        layoutPanel = w;
    if (!layoutPanel)
      throw std::runtime_error("Page Layout panel not shown");
    std::cout << "Page Layout panel width " << layoutPanel->width() << std::endl;
    auto* margin = layoutPanel->findChild<QDoubleSpinBox*>("topMarginSpinBox");
    auto* chain = layoutPanel->findChild<QToolButton*>("topBottomLink");
    if (!margin || !chain)
      throw std::runtime_error("Margins panel missing");
    std::cout << "Margins: field " << margin->width() << " px, chain " << chain->width() << "x" << chain->height()
              << "; Trim: field " << top->width() << " px, chain " << tbLink->width() << "x" << tbLink->height()
              << std::endl;
    if (margin->width() != top->width() || chain->size() != tbLink->size() || chain->iconSize() != tbLink->iconSize())
      throw std::runtime_error("Margins and Trim fields or chains differ");
    // 1.0.61: Source DPI and Fix DPI… on one row, inside the panel.
    auto* dpiCombo = layoutPanel->findChild<QComboBox*>("sourceDpiCombo");
    auto* fixDpi = layoutPanel->findChild<QPushButton*>("fixDpiBtn");
    auto* marginsBody = layoutPanel->findChild<QWidget*>("marginsGroup");
    if (!dpiCombo || !fixDpi || !marginsBody)
      throw std::runtime_error("Source DPI controls missing");
    const QRect c = dpiCombo->geometry(), f = QRect(fixDpi->mapTo(dpiCombo->parentWidget(), QPoint()), fixDpi->size());
    std::cout << "Source DPI row: combo " << c.left() << "-" << c.right() << " y " << c.center().y() << ", Fix DPI "
              << f.left() << "-" << f.right() << " y " << f.center().y() << ", panel width " << marginsBody->width()
              << std::endl;
    if (std::abs(c.center().y() - f.center().y()) > 3 || f.left() <= c.right())
      throw std::runtime_error("Fix DPI is not on the Source DPI row");
    if (fixDpi->mapTo(marginsBody, QPoint(fixDpi->width(), 0)).x() > marginsBody->width())
      throw std::runtime_error("Fix DPI does not fit in the Margins panel");
    auto* dpiLabel = layoutPanel->findChild<QLabel*>("sourceDpiLabel");
    const int rowLeft = dpiLabel->mapTo(marginsBody, QPoint()).x(),
              rowRight = fixDpi->mapTo(marginsBody, QPoint(fixDpi->width(), 0)).x();
    std::cout << "DPI row: label '" << dpiLabel->text().toStdString() << "', " << rowLeft << " px free left, "
              << marginsBody->width() - rowRight << " px right, combo shows '" << dpiCombo->itemText(1).toStdString()
              << "'" << std::endl;
    if (dpiLabel->text() != "DPI" || std::abs(rowLeft - (marginsBody->width() - rowRight)) > 12)
      throw std::runtime_error("the DPI row is not centred with a DPI label");
    if (!qEnvironmentVariable("STA_MARGINS_SHOT").isEmpty()) {
      QWidget* box = chain->parentWidget();
      while (box && !qobject_cast<QGroupBox*>(box))
        box = box->parentWidget();
      if (box)
        box->grab().save(qEnvironmentVariable("STA_MARGINS_SHOT"));
    }
  }
}

void HomeScreenChecks::geometry(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  settle();
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  waitForIdle(window, 30s, "the geometry check");
  scenario::activate(window);
  QTest::keyClick(&window, Qt::Key_4, Qt::ControlModifier);
  waitForIdle(window, 30s, "the geometry check");
  const PageId page = scenario::pageNumbered(window, 37).id();
  Access::goToPage(window, page);
  waitForIdle(window, 30s, "the geometry check");
  auto deskew = Access::session(window).stages()->deskewFilter();
  auto show = [&](const char* step) {
    auto p = deskew->pageParams(page);
    if (!p)
      throw std::runtime_error(std::string("no deskew params after ") + step);
    std::cout << step << ": rotation " << p->deskewAngle() << (p->mode() == MODE_AUTO ? " auto" : " manual")
              << ", oblique " << p->obliqueAngle() << (p->obliqueMode() == MODE_AUTO ? " auto" : " manual")
              << std::endl;
    return *p;
  };
  auto* contentAuto = window.findChild<QPushButton*>("contentDetectAutoBtn");
  if (!contentAuto)
    throw std::runtime_error("content Auto button missing");
  show("start");
  {
    // The Deskew section must not make the panel wider than its other sections.
    QWidget* panel = nullptr;
    for (auto* w : window.findChildren<QWidget*>())
      if (QString::fromLatin1(w->metaObject()->className()) == "select_content::OptionsWidget" && w->isVisible())
        panel = w;
    auto* geometryGroup = window.findChild<QWidget*>("geometryGroup");
    auto* sizeGroup = window.findChild<QWidget*>("pageSizeCalculationGroup");
    if (!panel || !geometryGroup || !sizeGroup)
      throw std::runtime_error("Select Content panel parts missing");
    const int geometryWidth = geometryGroup->parentWidget()->minimumSizeHint().width(),
              sizeWidth = sizeGroup->parentWidget()->minimumSizeHint().width();
    auto* boxGroup = window.findChild<QWidget*>("contentDetectAutoBtn")->parentWidget();
    std::cout << "minimum widths: Deskew section " << geometryWidth << ", Page Size section " << sizeWidth
              << ", content box group " << boxGroup->minimumSizeHint().width() << ", whole panel "
              << panel->minimumSizeHint().width() << std::endl;
    if (geometryWidth > std::max(sizeWidth, boxGroup->minimumSizeHint().width()))
      throw std::runtime_error("Deskew section widens the panel");
    panel->grab().save(qEnvironmentVariable("STA_PANEL_SHOT"));
  }
  // Make the content box manual first, so the re-detection can be seen.
  QTest::keyClick(&window, Qt::Key_BracketLeft);
  waitForIdle(window, 30s, "the geometry check");
  if (contentAuto->isChecked())
    throw std::runtime_error("[ did not make the content box manual");
  QTest::keyClick(&window, Qt::Key_R, Qt::ControlModifier | Qt::ShiftModifier);
  waitForIdle(window, 30s, "the geometry check");
  auto r = show("Ctrl+Shift+R reset");
  if (r.deskewAngle() != 0 || r.obliqueAngle() != 0 || r.mode() != MODE_MANUAL || r.obliqueMode() != MODE_MANUAL)
    throw std::runtime_error("reset failed");
  if (!contentAuto->isChecked())
    throw std::runtime_error("content box not detected again after reset");
  QTest::keyClick(&window, Qt::Key_O, Qt::ControlModifier | Qt::ShiftModifier);
  waitForIdle(window, 30s, "the geometry check");
  auto o = show("Ctrl+Shift+O auto oblique");
  if (o.deskewAngle() != 0 || o.mode() != MODE_MANUAL || o.obliqueMode() != MODE_AUTO || o.obliqueAngle() == 0)
    throw std::runtime_error("auto oblique failed");
  window.findChild<QPushButton*>("geometryResetButton")->click();
  waitForIdle(window, 30s, "the geometry check");
  show("Reset button");
  QTest::keyClick(&window, Qt::Key_A, Qt::ControlModifier | Qt::ShiftModifier);
  waitForIdle(window, 30s, "the geometry check");
  auto a = show("Ctrl+Shift+A auto deskew");
  if (a.mode() != MODE_AUTO || a.obliqueMode() != MODE_AUTO)
    throw std::runtime_error("auto deskew failed");
  // Apply To: reset this page and the following ones.
  auto* applyButton = window.findChild<QPushButton*>("applyGeometryButton");
  if (!applyButton || !applyButton->menu())
    throw std::runtime_error("Apply To menu missing");
  applyButton->menu()->actions().at(2)->trigger();
  QDialog* dialog = nullptr;
  auto findApplyDialog = [&] {
    for (auto* w : QApplication::topLevelWidgets())
      if (auto* d = qobject_cast<QDialog*>(w); d && d->isVisible() && d->windowTitle() == "Apply Deskew")
        dialog = d;
    return dialog != nullptr;
  };
  waitUntil(findApplyDialog, 10s, "the Apply Deskew dialog");
  if (!dialog)
    throw std::runtime_error("Apply Deskew dialog missing");
  dialog->findChild<QRadioButton*>("thisPageAndFollowersRB")->setChecked(true);
  dialog->findChild<QDialogButtonBox*>("buttonBox")->button(QDialogButtonBox::Ok)->click();
  waitForIdle(window, 30s, "the geometry check");
  int reset = 0, total = 0;
  bool started = false;
  for (const auto& p : window.allPages()) {
    if (p.id() == page)
      started = true;
    if (!started)
      continue;
    ++total;
    auto q = deskew->pageParams(p.id());
    if (q && q->deskewAngle() == 0 && q->obliqueAngle() == 0 && q->mode() == MODE_MANUAL)
      ++reset;
  }
  std::cout << "Apply To reset: " << reset << " of " << total << " pages from page 37 on" << std::endl;
  if (reset != total)
    throw std::runtime_error("Apply To did not reset every page");
  // Deskew stage itself: rotation Auto with Oblique on Auto must measure the oblique.
  scenario::activate(window);
  QTest::keyClick(&window, Qt::Key_3, Qt::ControlModifier);
  waitForIdle(window, 30s, "the geometry check");
  if (Access::currentStageIndex(window) != 2)
    throw std::runtime_error("Ctrl+3 after Apply To did not open Deskew");
  const PageId other = scenario::pageNumbered(window, 38).id();
  Access::goToPage(window, other);
  waitForIdle(window, 30s, "the geometry check");
  QWidget* deskewOptions = nullptr;
  for (auto* w : window.findChildren<QWidget*>())
    if (QString::fromLatin1(w->metaObject()->className()) == "deskew::OptionsWidget")
      deskewOptions = w;
  if (!deskewOptions)
    throw std::runtime_error("deskew options missing");
  auto* autoBtn = deskewOptions->findChild<QPushButton*>("autoBtn");
  auto* manualBtn = deskewOptions->findChild<QPushButton*>("manualBtn");
  auto* autoOblique = deskewOptions->findChild<QPushButton*>("obliqueAutoBtn");
  if (!autoBtn || !manualBtn || !autoOblique)
    throw std::runtime_error("deskew controls missing");
  // Oblique on Auto: rotation Auto measures the oblique too.
  if (!autoOblique->isChecked())
    autoOblique->click();
  waitForIdle(window, 30s, "the geometry check");
  manualBtn->click();
  waitForIdle(window, 30s, "the geometry check");
  autoBtn->click();
  waitForIdle(window, 30s, "the geometry check");
  {
    auto p = deskew->pageParams(other);
    if (!p)
      throw std::runtime_error("no params on page 38");
    std::cout << "Deskew Auto with automatic oblique: rotation " << p->deskewAngle() << ", oblique "
              << p->obliqueAngle() << (p->obliqueMode() == MODE_AUTO ? " auto" : " manual") << std::endl;
    if (p->obliqueMode() != MODE_AUTO || p->mode() != MODE_AUTO)
      throw std::runtime_error("Deskew Auto did not run automatic oblique");
  }
  // Oblique mode Manual, set 0 by hand, then Oblique mode Auto: must measure again.
  {
    auto* obliqueManual = deskewOptions->findChild<QPushButton*>("obliqueManualBtn");
    auto* obliqueAuto = deskewOptions->findChild<QPushButton*>("obliqueAutoBtn");
    auto* spin = deskewOptions->findChild<QDoubleSpinBox*>("obliqueSpinBox");
    if (!obliqueManual || !obliqueAuto || !spin)
      throw std::runtime_error("oblique controls missing");
    obliqueManual->click();
    waitForIdle(window, 30s, "the geometry check");
    spin->setValue(0.0);
    waitForIdle(window, 30s, "the geometry check");
    auto before = deskew->pageParams(other);
    std::cout << "Oblique Manual at 0: oblique " << before->obliqueAngle() << std::endl;
    obliqueAuto->click();
    waitForIdle(window, 30s, "the geometry check");
    auto after = deskew->pageParams(other);
    std::cout << "Oblique mode Auto: oblique " << after->obliqueAngle()
              << (after->obliqueMode() == MODE_AUTO ? " auto" : " manual") << std::endl;
    if (after->obliqueMode() != MODE_AUTO || after->obliqueAngle() == 0.0)
      throw std::runtime_error("Oblique mode Auto did not measure");
  }
  Access::closeWithoutSaving(window);
  std::cout << "geometry check ok" << std::endl;
}

// A stored automatic oblique is used as it is when pages are visited again.
void HomeScreenChecks::obliqueKept(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  settle();
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  auto deskew = Access::session(window).stages()->deskewFilter();
  waitForIdle(window, 30s, "the oblique kept check");
  for (int stage : {2, 3}) {
    Access::switchStage(window, stage == 2 ? 3 : 4);
    waitForIdle(window, 30s, "the oblique kept check");
    for (int n : {37, 38, 37, 38}) {
      Access::goToPage(window, scenario::pageNumbered(window, n).id());
      waitForIdle(window, 30s, "the oblique kept check");
    }
  }
  for (int n : {37, 38}) {
    auto p = deskew->pageParams(scenario::pageNumbered(window, n).id());
    const double expected = n == 37 ? 0.37 : 0.41;
    std::cout << "page " << n << ": oblique " << p->obliqueAngle()
              << (p->obliqueMode() == MODE_AUTO ? " auto" : " manual") << std::endl;
    if (std::abs(p->obliqueAngle() - expected) > 1e-9)
      throw std::runtime_error("stored automatic oblique was measured again");
  }
  Access::closeWithoutSaving(window);
  std::cout << "oblique kept check ok" << std::endl;
}

void HomeScreenChecks::deskewFrame(MainWindow& window, const QString& path, const QString& savedPath) {
  window.show();
  window.openProject(path);
  settle();
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  waitForIdle(window, 30s, "the frame view check");
  Access::switchStage(window, 3);
  waitForIdle(window, 30s, "the frame view check");
  Access::goToPage(window, scenario::pageNumbered(window, 37).id());
  waitForIdle(window, 30s, "the frame view check");
  auto* frameBtn = window.findChild<QPushButton*>("frameViewBtn");
  auto* gridBtn = window.findChild<QPushButton*>("gridViewBtn");
  if (!frameBtn || !gridBtn)
    throw std::runtime_error("view buttons missing");
  scenario::activate(window);
  QTest::keyClick(&window, Qt::Key_F);
  waitForIdle(window, 30s, "the frame view check");
  if (!frameBtn->isChecked())
    throw std::runtime_error("F did not switch to the frame view");
  auto* view = window.findChild<deskew::ImageView*>();
  if (!view)
    throw std::runtime_error("deskew view missing");
  QWidget* target = view->viewport();
  const QPointF from(view->imageToWidget().map(view->frame()[2]));
  const QPointF to(from + QPointF(20.0, 0.0));
  auto send = [&](QEvent::Type type, const QPointF& pos, Qt::MouseButton button, Qt::MouseButtons buttons) {
    QMouseEvent event(type, pos, target->mapToGlobal(pos), button, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(target, &event);
  };
  send(QEvent::MouseMove, from, Qt::NoButton, Qt::NoButton);
  send(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
  for (int i = 1; i <= 5; ++i)
    send(QEvent::MouseMove, from + (to - from) * (i / 5.0), Qt::NoButton, Qt::LeftButton);
  send(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
  waitForIdle(window, 30s, "the frame view check");
  {
    // Released modifier keys must not leave the frame handles dead.
    view = window.findChild<deskew::ImageView*>();
    target = view->viewport();
    // Key releases as Windows sends them after Ctrl+3 and after a Ctrl tap (e.g. Ctrl+wheel).
    auto key = [&](QEvent::Type t, int k, Qt::KeyboardModifiers m) {
      QKeyEvent e(t, k, m);
      QCoreApplication::sendEvent(view, &e);
    };
    key(QEvent::KeyRelease, Qt::Key_3, Qt::ControlModifier);
    key(QEvent::KeyRelease, Qt::Key_Control, Qt::NoModifier);
    key(QEvent::KeyPress, Qt::Key_Control, Qt::ControlModifier);
    key(QEvent::KeyRelease, Qt::Key_Control, Qt::NoModifier);
    const QPolygonF before(view->frame());
    const QPointF a(view->imageToWidget().map(before[2]));
    const QPointF b(a + QPointF(0.0, 20.0));
    send(QEvent::MouseMove, a, Qt::NoButton, Qt::NoButton);
    send(QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
    for (int i = 1; i <= 5; ++i)
      send(QEvent::MouseMove, a + (b - a) * (i / 5.0), Qt::NoButton, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
    const double moved = QLineF(view->imageToWidget().map(view->frame()[2]), a).length();
    waitForIdle(window, 30s, "the frame view check");
    std::cout << "corner drag after key releases: moved " << moved << " px" << std::endl;
    if (moved < 1.0)
      throw std::runtime_error("Frame handles dead after modifier key releases");
  }
  {
    // Frame view shows the deskewed page: the frame's top edge lies level on screen,
    // bottom corners set only oblique, top corners rotate and the page follows on release.
    auto* angleBox = window.findChild<QDoubleSpinBox*>("angleSpinBox");
    auto* obliqueBox = window.findChild<QDoubleSpinBox*>("obliqueSpinBox");
    if (!angleBox || !obliqueBox)
      throw std::runtime_error("Deskew value boxes missing");
    auto topTilt = [&] {
      auto* v = window.findChild<deskew::ImageView*>();
      const QPolygonF f(v->frame());
      const QPointF l(v->imageToWidget().map(f[0])), r(v->imageToWidget().map(f[1]));
      return std::abs(r.y() - l.y());
    };
    auto drag = [&](int corner, QPointF by) {
      view = window.findChild<deskew::ImageView*>();
      target = view->viewport();
      const QPolygonF f(view->frame());
      const QPointF c(corner == 1 ? f[1] : corner == 2 ? f[1] + f[2] - f[0] : f[2]);
      const QPointF a(view->imageToWidget().map(c));
      const QPointF b(a + by);
      send(QEvent::MouseMove, a, Qt::NoButton, Qt::NoButton);
      send(QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
      for (int i = 1; i <= 5; ++i)
        send(QEvent::MouseMove, a + (b - a) * (i / 5.0), Qt::NoButton, Qt::LeftButton);
      send(QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
      waitForIdle(window, 30s, "the frame view check");
    };
    std::cout << "frame view at rest: top edge tilt " << topTilt() << " px, angle " << angleBox->value() << " oblique "
              << obliqueBox->value() << std::endl;
    if (topTilt() > 0.75)
      throw std::runtime_error("Frame top edge not level in the frame view");
    const double angle0 = window.findChild<QDoubleSpinBox*>("angleSpinBox")->value(),
                 oblique0 = window.findChild<QDoubleSpinBox*>("obliqueSpinBox")->value();
    drag(2, QPointF(-12.0, 0.0));
    const double angle1 = window.findChild<QDoubleSpinBox*>("angleSpinBox")->value(),
                 oblique1 = window.findChild<QDoubleSpinBox*>("obliqueSpinBox")->value();
    std::cout << "bottom-right drag: angle " << angle0 << " -> " << angle1 << ", oblique " << oblique0 << " -> "
              << oblique1 << ", top tilt " << topTilt() << " px" << std::endl;
    if (std::abs(angle1 - angle0) > 1e-9 || std::abs(oblique1 - oblique0) < 0.05)
      throw std::runtime_error("Bottom corner drag did not set only the oblique");
    drag(1, QPointF(0.0, -10.0));
    const double angle2 = window.findChild<QDoubleSpinBox*>("angleSpinBox")->value(),
                 oblique2 = window.findChild<QDoubleSpinBox*>("obliqueSpinBox")->value();
    std::cout << "top-right drag: angle " << angle1 << " -> " << angle2 << ", oblique " << oblique1 << " -> "
              << oblique2 << ", top tilt " << topTilt() << " px" << std::endl;
    if (std::abs(angle2 - angle1) < 0.05 || std::abs(oblique2 - oblique1) > 0.011)
      throw std::runtime_error("Top corner drag did not rotate only");
    if (topTilt() > 0.75)
      throw std::runtime_error("Page not re-rendered at the new rotation after a top corner drag");
    // Typing a rotation re-renders the page too.
    window.findChild<QDoubleSpinBox*>("angleSpinBox")->setValue(angle2 + 0.8);
    waitForIdle(window, 30s, "the frame view check");
    std::cout << "typed angle " << angle2 + 0.8 << ": top tilt " << topTilt() << " px" << std::endl;
    if (topTilt() > 0.75)
      throw std::runtime_error("Page not re-rendered after typing a rotation");
    view = window.findChild<deskew::ImageView*>();
    target = view->viewport();
  }
  const QPolygonF placed(view->frame());
  auto sameFrame = [&](const char* step) {
    auto* v = window.findChild<deskew::ImageView*>();
    if (!v)
      throw std::runtime_error(std::string("deskew view missing after ") + step);
    double worst = 0;
    for (int i = 0; i < 3; ++i)
      worst = std::max(worst, QLineF(v->frame()[i], placed[i]).length());
    std::cout << "frame after " << step << ": max corner shift " << worst << " px" << std::endl;
    if (worst > 1e-3)
      throw std::runtime_error(std::string("frame not kept after ") + step);
  };
  Access::switchStage(window, 4);
  waitForIdle(window, 30s, "the frame view check");
  Access::switchStage(window, 3);
  waitForIdle(window, 30s, "the frame view check");
  if (!frameBtn->isChecked())
    throw std::runtime_error("frame view not kept after Select Content");
  sameFrame("Select Content and back");
  Access::goToPage(window, scenario::pageNumbered(window, 38).id());
  waitForIdle(window, 30s, "the frame view check");
  Access::goToPage(window, scenario::pageNumbered(window, 37).id());
  waitForIdle(window, 30s, "the frame view check");
  sameFrame("another page and back");
  QTest::keyClick(&window, Qt::Key_G);
  waitForIdle(window, 30s, "the frame view check");
  if (!gridBtn->isChecked())
    throw std::runtime_error("G did not switch to the grid view");
  QTest::keyClick(&window, Qt::Key_F);
  waitForIdle(window, 30s, "the frame view check");
  if (!Access::save(window, savedPath))
    throw std::runtime_error("save failed");
  Access::closeWithoutSaving(window);
  settle();
  window.openProject(savedPath);
  waitForIdle(window, 30s, "the frame view check");
  Access::switchStage(window, 3);
  waitForIdle(window, 30s, "the frame view check");
  Access::goToPage(window, scenario::pageNumbered(window, 37).id());
  waitForIdle(window, 30s, "the frame view check");
  sameFrame("save and reopen");
  {
    // Triple-click in a Deskew value box resets it: rotation to the default angle (0 here), oblique to 0.
    auto tripleClick = [&](QDoubleSpinBox* box) {
      auto* edit = box->findChild<QLineEdit*>();
      if (!edit)
        throw std::runtime_error("spin box line edit missing");
      const QPoint at = edit->rect().center();
      QTest::mouseDClick(edit, Qt::LeftButton, Qt::NoModifier, at);
      QTest::mousePress(edit, Qt::LeftButton, Qt::NoModifier, at);
      QTest::mouseRelease(edit, Qt::LeftButton, Qt::NoModifier, at);
    };
    auto* angle = window.findChild<QDoubleSpinBox*>("angleSpinBox");
    auto* oblique = window.findChild<QDoubleSpinBox*>("obliqueSpinBox");
    if (!angle || !oblique)
      throw std::runtime_error("Deskew value boxes missing");
    angle->setValue(1.25);
    oblique->setValue(.75);
    waitForIdle(window, 30s, "the frame view check");
    tripleClick(angle);
    waitForIdle(window, 30s, "the frame view check");
    tripleClick(oblique);
    waitForIdle(window, 30s, "the frame view check");
    angle = window.findChild<QDoubleSpinBox*>("angleSpinBox");
    oblique = window.findChild<QDoubleSpinBox*>("obliqueSpinBox");
    std::cout << "after triple-click: angle " << angle->value() << " oblique " << oblique->value() << std::endl;
    if (std::abs(angle->value()) > 1e-9 || std::abs(oblique->value()) > 1e-9)
      throw std::runtime_error("Triple-click did not reset the Deskew values");
    // A double click alone must not reset.
    angle->setValue(1.25);
    waitForIdle(window, 30s, "the frame view check");
    auto* edit = angle->findChild<QLineEdit*>();
    QTest::mouseDClick(edit, Qt::LeftButton, Qt::NoModifier, edit->rect().center());
    waitForIdle(window, 30s, "the frame view check");
    if (std::abs(window.findChild<QDoubleSpinBox*>("angleSpinBox")->value() - 1.25) > 1e-9)
      throw std::runtime_error("A double click reset the Deskew angle");
  }
  Access::closeWithoutSaving(window);
  std::cout << "deskew frame project check ok" << std::endl;
}

// Timing (1.0.87): stage switches, page visits in Margins and a full thumbnail rebuild, for
// before/after comparisons. Prints the numbers; fails only if the project does not open.
void HomeScreenChecks::perfTimings(MainWindow& window, const QString& path) {
  window.resize(1400, 900);
  window.show();
  window.openProject(path);
  settle();
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  waitForIdle(window, 60s, "the timing run");
  holdFor(500ms, "background work after opening ends before the measurements start");
  auto timed = [&](const std::function<void()>& step) {
    QElapsedTimer t;
    t.start();
    step();
    waitForIdle(window, 60s, "the timed step");
    return t.nsecsElapsed() / 1e6;
  };
  const auto pages = window.allPages();
  Access::goToPage(window, pages.pageAt(20).id());
  waitForIdle(window, 60s, "the timing run");
  std::vector<double> stage;
  for (int round = 0; round < 2; ++round)
    for (Qt::Key k : {Qt::Key_3, Qt::Key_4, Qt::Key_5, Qt::Key_6, Qt::Key_4})
      stage.push_back(timed([&] { QTest::keyClick(&window, k, Qt::ControlModifier); }));
  QTest::keyClick(&window, Qt::Key_5, Qt::ControlModifier);
  waitForIdle(window, 60s, "the timing run");
  std::vector<double> visits;
  for (int n = 21; n <= 30; ++n)
    visits.push_back(timed([&] { Access::goToPage(window, pages.pageAt(n).id()); }));
  std::vector<double> resets;
  for (int i = 0; i < 5; ++i) {
    QElapsedTimer t;
    t.start();
    Access::resetThumbnails(window, Access::pageOrderProvider(window), ThumbnailSequence::KEEP_SELECTION);
    resets.push_back(t.nsecsElapsed() / 1e6);
    holdFor(50ms, "spacing between the thumbnail rebuilds");
  }
  auto line = [](const char* name, const std::vector<double>& v) {
    double sum = 0;
    std::cout << name << ":";
    for (double x : v) {
      std::cout << " " << int(x + 0.5);
      sum += x;
    }
    std::cout << "  (total " << int(sum + 0.5) << " ms)" << std::endl;
  };
  line("stage switches 3,4,5,6,4 x2", stage);
  line("Margins page visits 22-31", visits);
  line("thumbnail rebuild", resets);
  std::vector<double> info, stale;
  for (int i = 0; i < 3; ++i) {
    QElapsedTimer t;
    t.start();
    Access::projectInfo(window);
    info.push_back(t.nsecsElapsed() / 1e6);
    t.restart();
    Access::comicExporter(window).countPagesNotCurrent();
    stale.push_back(t.nsecsElapsed() / 1e6);
  }
  line("project info refresh", info);
  std::vector<double> quick;
  for (int i = 0; i < 3; ++i) {
    QElapsedTimer t;
    t.start();
    Access::projectInfo(window, false);
    quick.push_back(t.nsecsElapsed() / 1e6);
  }
  line("project info quick refresh", quick);
  std::vector<double> ser, cmp;
  for (int i = 0; i < 3; ++i) {
    QElapsedTimer t;
    t.start();
    auto& session = Access::session(window);
    ProjectWriter writer(session.pages(), session.selectedPage(), session.fileNames());
    writer.setCreated(session.created());
    writer.setComicBook(session.comicBook());
    const auto bytes = writer.toBytes(session.projectFile(), session.stages()->filters());
    ser.push_back(t.nsecsElapsed() / 1e6);
    t.restart();
    QFile f(session.projectFile());
    f.open(QIODevice::ReadOnly);
    volatile bool same = f.readAll() == bytes;
    (void) same;
    cmp.push_back(t.nsecsElapsed() / 1e6);
  }
  line("  project serialize", ser);
  line("  read and compare", cmp);
  line("comic not-current count", stale);
  Access::closeWithoutSaving(window);
}

static int panelSteadyMode(const QStringList& args) {
  return scenario::runWithWindow([&](MainWindow& window) {
    HomeScreenChecks::panelSteady(window, args[2], args.size() == 4 ? args[3].toInt() : 20);
  });
}

static int deskewFrameProjectMode(const QStringList& args) {
  return scenario::runWithWindow([&](MainWindow& window) { HomeScreenChecks::deskewFrame(window, args[2], args[3]); });
}

static int autoContentMode(const QStringList& args) {
  return scenario::runWithWindow(
      [&](MainWindow& window) { HomeScreenChecks::autoContent(window, args[2], args.mid(3)); });
}

void scenario::registerStageModes(std::vector<ScenarioMode>& modes) {
  modes.push_back(windowMode("--content-trim-project", &HomeScreenChecks::contentTrim));
  modes.push_back(windowMode("--perf-timings", &HomeScreenChecks::perfTimings));
  modes.push_back({"--panel-steady-project", 1, 2, "<project> [<page index>]", panelSteadyMode});
  modes.push_back(windowMode("--deskew-instant-project", &HomeScreenChecks::deskewPanelInstant));
  modes.push_back(windowMode("--geometry-project", &HomeScreenChecks::geometry));
  modes.push_back(windowMode("--oblique-kept-project", &HomeScreenChecks::obliqueKept));
  modes.push_back({"--deskew-frame-project", 2, 2, "<project> <saved project>", deskewFrameProjectMode});
  modes.push_back({"--auto-content-project", 2, kAnyCount, "<project> <page name>...", autoContentMode});
}
