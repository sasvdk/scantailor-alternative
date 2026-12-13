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
using scenario::require;
using scenario::settle;
using scenario::waitForIdle;
using scenario::waitUntil;

// Fill Zones with background replacement: the output blends the background over solid fills,
// so a white fill shows background paper. The editor's quick thumbnail (and view) must show the
// same; a white-filled thumbnail stayed in the thumbnail list even after leaving Fill Zones.
void HomeScreenChecks::fillBackground(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the project to open");
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Check blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  auto settings = Access::session(window).stages()->outputFilter()->settings();
  PageInfo page;
  for (const auto& p : window.allPages()) {
    bool solid = false;
    for (const auto& zone : settings->fillZonesForPage(p.id()))
      solid |= !zone.properties().locateOrDefault<output::FillColorProperty>()->textureEnabled();
    if (solid) {
      page = p;
      break;
    }
  }
  require(!page.isNull(), "No page with a solid fill zone");
  Access::switchStage(window, 6);
  waitForIdle(window, 60s, "Output to render the first page");
  Access::goToPage(window, page.id());
  waitForIdle(window, 60s, "the page to open in Output");
  scenario::activate(window);
  QTest::keyClick(&window, Qt::Key_3, Qt::AltModifier);
  waitForIdle(window, 60s, "Fill Zones to open");
  require(Access::session(window).stages()->outputFilter()->fillZoneTabActive(), "Did not enter Fill Zones");
  auto* box = window.findChild<QCheckBox*>("paperTextureEnabled");
  require(box != nullptr, "Background replacement box missing");
  require(box->isChecked(), "The test project should have background replacement on");
  box->click();
  waitForIdle(window, 60s, "the page without background replacement");
  box->click();
  waitForIdle(window, 60s, "the page with background replacement");
  scenario::holdFor(1500ms, "the Output panel's delayed reload after a change, then the thumbnail refresh");
  waitForIdle(window, 60s, "the page with background replacement");
  const QString out = Access::session(window).fileNames().filePathFor(page.id());
  auto compare = [&](const char* when) {
    QPixmap pixmap;
    Access::session(window).thumbnailCache()->loadRequest(ImageId(out), pixmap,
                                                          std::weak_ptr<ThumbnailPixmapCache::CompletionHandler>());
    require(!pixmap.isNull(), std::string(when) + ": no thumbnail in memory");
    const QImage thumb = pixmap.toImage().convertToFormat(QImage::Format_Grayscale8);
    const QImage file = ImageLoader::load(out)
                            .convertToFormat(QImage::Format_Grayscale8)
                            .scaled(thumb.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    // Pixels white in the thumbnail but clearly darker (background paper) in the output.
    int wrong = 0;
    for (int y = 0; y < thumb.height(); ++y)
      for (int x = 0; x < thumb.width(); ++x)
        if (thumb.constScanLine(y)[x] >= 254 && file.constScanLine(y)[x] <= 251)
          ++wrong;
    const double share = 100.0 * wrong / (thumb.width() * thumb.height());
    std::cout << when << ": " << share << "% of the thumbnail is white where the output shows background paper"
              << std::endl;
    require(share < 1.0, std::string(when) + ": the thumbnail shows white fills where the output has background paper");
  };
  compare("Fill zones");
  if (!qEnvironmentVariable("STA_FILL_BACKGROUND_SHOT").isEmpty())
    if (auto* editor = window.findChild<output::FillZoneEditor*>())
      editor->grab().save(qEnvironmentVariable("STA_FILL_BACKGROUND_SHOT"));
  QTest::keyClick(&window, Qt::Key_1, Qt::AltModifier);
  waitForIdle(window, 60s, "the Output tab to open");
  compare("Output tab");
  std::cout << "fill background check ok" << std::endl;
  Access::closeWithoutSaving(window);
}

// Import PDF (1.0.48): a made-up PDF with a colour, a grey and a black-and-white page
// (2 x 3 in, 300 DPI scans) comes back as three TIFF files at 300 DPI with the same pixels,
// and New project opens with them. Nothing is overwritten; a cancel leaves no files.
// Experimental Level presets: the levels math against SFS's Photoshop pages (when the
// examples folder is given), blank pages, the Settings switch and the Output panel on a
// real page: the TIFF written with the panel on equals the page without it, mapped.
void HomeScreenChecks::levelPresetsProject(MainWindow& window, const QString& path, const QString& examples) {
  using namespace output;
  // Math.
  require(levels::lut(0, 185, 1.0)[128] == 176 && levels::lut(0, 215, 1.0)[128] == 152
              && levels::lut(0, 195, 1.0)[200] == 255,
          "Lighten step differs from Photoshop Levels");
  require(std::abs(levels::midtoneGamma(75) - 2.266) < 0.01 && levels::midtoneGamma(0) == 1.0, "Midtone gamma wrong");
  {
    LevelPresetOptions on;
    on.enabled = true;
    on.lighten = 40;
    on.autoContrast = false;
    on.midtones = 50;
    on.darkenInk = 75;
    QDomDocument doc;
    auto root = doc.createElement("c");
    doc.appendChild(root);
    on.appendXml(doc, root);
    const LevelPresetOptions back(root.namedItem("level-presets").toElement());
    require(back == on && back.lighten == 40 && !back.autoContrast && back.midtones == 50 && back.darkenInk == 75,
            "Level presets did not survive XML");
    QDomDocument doc2;
    auto root2 = doc2.createElement("c");
    doc2.appendChild(root2);
    LevelPresetOptions().appendXml(doc2, root2);
    require(!root2.hasChildNodes(), "Level presets off still wrote XML");
    ColorCommonOptions common;
    common.setLevelPresets(on);
    QDomDocument doc3;
    auto el = common.toXml(doc3, "color-common");
    require(ColorCommonOptions(el).levelPresets() == on, "Color options lost the level presets");
    ColorParams target;
    auto scoped = scopedColorParams(
        target,
        [&] {
          ColorParams p;
          p.setColorCommonOptions(common);
          return p;
        }(),
        ApplyScope::Levels);
    require(scoped.colorCommonOptions().levelPresets() == on, "Apply to did not copy level presets");
  }
  {
    // A blank yellowed page: nothing to stretch, so the typical black point is used.
    QImage blank(400, 600, QImage::Format_RGB32);
    for (int y = 0; y < 600; ++y)
      for (int x = 0; x < 400; ++x) {
        const int n = (x * 7 + y * 13) % 9;
        blank.setPixel(x, y, qRgb(214 + n, 200 + n, 160 + n));
      }
    LevelPresetOptions o;
    o.enabled = true;
    levels::AutoRange range;
    levels::pageLut(blank, o, &range);
    require(range.fallback && range.black == levels::fallbackBlack, "Blank page was not given the typical black point");
    // Black and white output is left alone; grayscale keeps its linear palette.
    QImage mono(10, 10, QImage::Format_Mono);
    mono.fill(0);
    require(levels::apply(mono, levels::lut(50, 255, 2)) == mono, "Black and white output was changed");
    QImage gray(16, 1, QImage::Format_Indexed8);
    QVector<QRgb> table;
    for (int i = 0; i < 256; ++i)
      table << qRgb(i, i, i);
    gray.setColorTable(table);
    for (int x = 0; x < 16; ++x)
      gray.scanLine(0)[x] = uchar(x * 16);
    const auto map = levels::lut(0, 200, 1.0);
    const QImage g2 = levels::apply(gray, map);
    require(g2.colorTable() == table && g2.constScanLine(0)[10] == map[160],
            "Grayscale output not mapped through its pixels");
    // Darken ink: paper and light tones unchanged, ink darker with its hue kept, never lighter.
    QImage page(4, 1, QImage::Format_RGB32);
    page.setPixel(0, 0, qRgb(255, 227, 194));
    page.setPixel(1, 0, qRgb(230, 200, 170));
    page.setPixel(2, 0, qRgb(96, 78, 50));
    page.setPixel(3, 0, qRgb(0, 0, 0));
    require(levels::darkenInk(page, 0) == page, "Darken ink 0 changed the page");
    const QImage dark = levels::darkenInk(page, 100);
    require(dark.pixel(0, 0) == page.pixel(0, 0) && dark.pixel(1, 0) == page.pixel(1, 0)
                && dark.pixel(3, 0) == page.pixel(3, 0),
            "Darken ink changed paper or black");
    const QRgb ink = dark.pixel(2, 0);
    std::cout << "darken ink 100: 96 78 50 -> " << qRed(ink) << " " << qGreen(ink) << " " << qBlue(ink) << std::endl;
    require(qGray(ink) <= 60 && qRed(ink) > qGreen(ink) && qGreen(ink) > qBlue(ink),
            "Darken ink did not darken the ink or lost its hue");
    int last = -1;
    for (int v = 0; v < 256; ++v) {
      QImage one(1, 1, QImage::Format_RGB32);
      one.setPixel(0, 0, qRgb(v, v, v));
      const int out = qGray(levels::darkenInk(one, 100).pixel(0, 0));
      require(out <= v && out >= last, "Darken ink curve is not monotonic");
      last = out;
    }
  }
  if (!examples.isEmpty()) {
    struct Set {
      const char* original;
      const char* result;
      int lighten;
    };
    const Set sets[] = {{"Argosy0010- Output.tif", "Argosy0010- Output -Auto Contrast 75.tif", 70},
                        {"Dime Western001 - Output.tif", "Dime Western001 - Output -Auto contrast plus 75.tif", 60},
                        {"The Saint AU0008 -Output.tif", "The Saint AU0008 -Output - Auto Contrast 75.tif", 40}};
    for (const auto& s : sets) {
      const QImage a = ImageLoader::load(examples + "/" + s.original).convertToFormat(QImage::Format_RGB32);
      const QImage ps = ImageLoader::load(examples + "/" + s.result).convertToFormat(QImage::Format_RGB32);
      require(!a.isNull() && !ps.isNull() && a.size() == ps.size(), std::string("Example not readable: ") + s.original);
      LevelPresetOptions o;
      o.enabled = true;
      o.lighten = s.lighten;
      o.autoContrast = true;
      o.midtones = 75;
      levels::AutoRange range;
      const QImage sta = levels::apply(a, levels::pageLut(a, o, &range));
      double sum = 0;
      qint64 close3 = 0;
      for (int y = 0; y < a.height(); ++y) {
        auto* p = reinterpret_cast<const QRgb*>(sta.constScanLine(y));
        auto* q = reinterpret_cast<const QRgb*>(ps.constScanLine(y));
        for (int x = 0; x < a.width(); ++x) {
          const int dr = std::abs(qRed(p[x]) - qRed(q[x])), dg = std::abs(qGreen(p[x]) - qGreen(q[x])),
                    db = std::abs(qBlue(p[x]) - qBlue(q[x]));
          sum += dr + dg + db;
          close3 += std::max({dr, dg, db}) <= 3;
        }
      }
      const double mean = sum / (3.0 * a.width() * a.height()),
                   share = 100.0 * close3 / (double(a.width()) * a.height());
      std::cout << s.original << ": black point " << range.black << ", mean difference " << mean << " levels, " << share
                << "% of pixels within 3 levels of Photoshop" << std::endl;
      require(mean < 0.6 && share > 97.0, std::string("Too far from Photoshop: ") + s.original);
    }
  }
  // Settings > Miscellaneous > Experimental features.
  ApplicationSettings::getInstance().setLevelPresetsEnabled(false);
  {
    SettingsDialog dialog;
    auto* misc = dialog.findChild<QWidget*>("miscellaneousTab");
    auto* box = dialog.findChild<QCheckBox*>("levelPresetsFeature");
    require(misc && box && misc->isAncestorOf(box) && dialog.findChild<QWidget*>("experimentalFeatures"),
            "Level presets switch missing from Miscellaneous");
    require(!box->isChecked(), "Level presets switch not off by default");
    box->setChecked(true);
    QMetaObject::invokeMethod(&dialog, "commitChanges", Qt::DirectConnection);
    if (!qEnvironmentVariable("STA_LEVEL_SHOTS").isEmpty()) {
      QDir().mkpath(qEnvironmentVariable("STA_LEVEL_SHOTS"));
      auto* tabs = dialog.findChild<QTabWidget*>("tabWidget");
      tabs->setCurrentWidget(misc);
      dialog.resize(470, 590);
      dialog.show();
      settle();
      dialog.grab().save(qEnvironmentVariable("STA_LEVEL_SHOTS") + "/settings-misc.png");
    }
  }
  require(ApplicationSettings::getInstance().isLevelPresetsEnabled(), "Level presets switch not saved");
  // The Output panel on a real page.
  window.show();
  window.openProject(path);
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the project to open");
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Check blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  const PageInfo page = window.allPages().pageAt(size_t(0));
  Access::switchStage(window, 6);
  waitForIdle(window, 120s, "Output to render the first page");
  Access::goToPage(window, page.id());
  waitForIdle(window, 120s, "the first page in Output");
  auto* panel = window.findChild<LevelPresetsWidget*>("levelPresetsWidget");
  auto* modes = window.findChild<QComboBox*>("colorModeSelector");
  require(panel && modes, "Level presets panel or mode selector missing");
  // The section (title row and body); a closed section hides only its body.
  auto* section = window.findChild<QWidget*>("levelPresetsWidgetSection");
  require(section != nullptr, "Level presets section missing");
  const QString out = Access::session(window).fileNames().filePathFor(page.id());
  auto readOut = [&] {
    ImageLoader::invalidate(out);
    return ImageLoader::load(out);
  };
  modes->setCurrentIndex(modes->findData(BLACK_AND_WHITE));
  waitForIdle(window, 120s, "the page in Black and white mode");
  require(section->isVisibleTo(&window) && !panel->isEnabled(),
          "Panel should show, unavailable, in Black and white mode");
  modes->setCurrentIndex(modes->findData(COLOR_GRAYSCALE));
  waitForIdle(window, 120s, "the page in Color/Grayscale mode");
  scenario::holdFor(1500ms, "the Output panel's delayed reload after a mode change");
  waitForIdle(window, 120s, "the page after the delayed reload");
  require(panel->isEnabled(), "Panel unavailable in Color/Grayscale mode");
  const QImage plain = readOut();
  require(!plain.isNull() && plain.format() != QImage::Format_Mono, "No colour/grayscale output");
  auto* enable = panel->findChild<QCheckBox*>("levelPresetsEnabled");
  auto* lighten = panel->findChild<QComboBox*>("levelPresetsLighten");
  auto* autoContrast = panel->findChild<QCheckBox*>("levelPresetsAutoContrast");
  auto* midtones = panel->findChild<QComboBox*>("levelPresetsMidtones");
  require(enable && lighten && autoContrast && midtones, "Level presets controls missing");
  enable->click();
  lighten->setCurrentIndex(lighten->findData(60));
  if (!autoContrast->isChecked())
    autoContrast->click();
  midtones->setCurrentIndex(midtones->findData(75));
  if (auto* ink = panel->findChild<QComboBox*>("levelPresetsDarkenInk"))
    ink->setCurrentIndex(ink->findData(75));
  else
    throw std::runtime_error("Darken ink control missing");
  scenario::holdFor(600ms, "the level panel's re-render debounce");
  waitForIdle(window, 120s, "the page with level presets");
  scenario::holdFor(1500ms, "the level panel's re-render debounce, second pass");
  waitForIdle(window, 120s, "the page after the delayed reload");
  const auto saved = Access::session(window)
                         .stages()
                         ->outputFilter()
                         ->settings()
                         ->getParams(page.id())
                         .colorParams()
                         .colorCommonOptions()
                         .levelPresets();
  require(saved.enabled && saved.lighten == 60 && saved.autoContrast && saved.midtones == 75 && saved.darkenInk == 75,
          "Panel choices not stored for the page");
  const QImage lightened = readOut();
  const QImage expected = levels::applyPage(plain, levels::pageLut(plain, saved), saved);
  require(lightened.size() == expected.size(), "Lightened output has another size");
  const QImage x = lightened.convertToFormat(QImage::Format_RGB32), y = expected.convertToFormat(QImage::Format_RGB32);
  qint64 differ = 0;
  for (int r = 0; r < x.height(); ++r) {
    auto* p = reinterpret_cast<const QRgb*>(x.constScanLine(r));
    auto* q = reinterpret_cast<const QRgb*>(y.constScanLine(r));
    for (int c = 0; c < x.width(); ++c)
      differ += (p[c] & 0xffffff) != (q[c] & 0xffffff);
  }
  std::cout << "output with level presets: " << differ << " pixels differ from the mapped plain output" << std::endl;
  require(differ == 0, "Output with level presets is not the plain output mapped");
  if (!qEnvironmentVariable("STA_LEVEL_SHOTS").isEmpty()) {
    panel->setCollapsed(false);
    settle();
    section->grab().save(qEnvironmentVariable("STA_LEVEL_SHOTS") + "/panel.png");
    plain.scaledToWidth(800).save(qEnvironmentVariable("STA_LEVEL_SHOTS") + "/page-before.png");
    lightened.scaledToWidth(800).save(qEnvironmentVariable("STA_LEVEL_SHOTS") + "/page-after.png");
  }
  // Switch off: the page that uses it still shows the panel; another page does not.
  ApplicationSettings::getInstance().setLevelPresetsEnabled(false);
  const PageInfo other = window.allPages().pageAt(size_t(1));
  Access::goToPage(window, other.id());
  waitForIdle(window, 120s, "the second page in Output");
  require(!section->isVisibleTo(&window), "Panel shown with the switch off on a page without level presets");
  Access::goToPage(window, page.id());
  waitForIdle(window, 120s, "the first page in Output");
  require(section->isVisibleTo(&window), "Panel hidden on a page that uses level presets");
  std::cout << "level presets check ok" << std::endl;
  Access::closeWithoutSaving(window);
}

// Moves a file's modification time back, so that a later rewrite is newer without waiting for the
// resolution of the file system's clock.
static void ageFile(const QString& path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadWrite))
    return;
  file.setFileTime(QDateTime::currentDateTime().addSecs(-2), QFileDevice::FileModificationTime);
}

// A background fill export is scheduled or running.
static bool fillExportPending(MainWindow& window) {
  return Access::scheduler(window).singleRunning(PageJobScheduler::SingleJob::FillExport)
         || !Access::fillExportPage(window).isNull();
}

// Deskew frame view in the real window: F switches to the frame view, a dragged
// frame survives a visit to Select Content and a save and reopen of the project.
// Ctrl+1..6 select the stages; in Select Content [ ] and Shift+[ ] resize the content box.
// Fill Zones background export: a texture fill edit in Fill Zones is exported in the
// background once edits pause, so Output then loads the page instead of processing it.
// An edit followed at once by Output drops the pending export and Output processes it.
void HomeScreenChecks::fillExport(MainWindow& window, const QString& path, const QString& pageName) {
  window.show();
  window.openProject(path);
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the project to open");
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  waitForIdle(window, 60s, "the project to open");
  PageInfo page;
  for (const auto& p : window.allPages())
    if (QFileInfo(p.imageId().filePath()).completeBaseName() == pageName)
      page = p;
  if (page.isNull())
    throw std::runtime_error("Page missing");
  Access::switchStage(window, 6);
  waitForIdle(window, 60s, "Output to render the first page");
  Access::goToPage(window, page.id());
  waitForIdle(window, 60s, "the page in Output");
  scenario::activate(window);
  QTest::keyClick(&window, Qt::Key_3, Qt::AltModifier);
  waitForIdle(window, 60s, "Fill Zones to open");
  if (!Access::session(window).stages()->outputFilter()->fillZoneTabActive())
    throw std::runtime_error("Did not enter Fill Zones");
  {  // The Output tab bars share one compact height.
    auto find = [&](const char* name) -> QWidget* {
      for (auto* w : window.findChildren<QWidget*>())
        if (w->objectName() == name && w->isVisible())
          return w;
      return nullptr;
    };
    QWidget* fill = find("namedFillBar");
    if (!fill)
      throw std::runtime_error("Fill Zones bar missing");
    const QString barShots = qEnvironmentVariable("STA_BAR_SHOTS");
    if (!barShots.isEmpty()) {
      QDir().mkpath(barShots);
      fill->grab().save(barShots + "/fill-zones-bar.png");
    }
    const int fillHeight = fill->height(), text = fill->fontMetrics().height(),
              compact = 3 + text + 8 + 3 + text + 2 + 4;
    QTabWidget* tabs = nullptr;
    for (auto* t : window.findChildren<QTabWidget*>())
      if (t->isVisible())
        tabs = t;
    if (!tabs)
      throw std::runtime_error("Output tabs missing");
    int dewarpTab = -1;
    for (int i = 0; i < tabs->count(); ++i)
      if (tabs->tabText(i).contains("Dewarping"))
        dewarpTab = i;
    if (dewarpTab < 0)
      throw std::runtime_error("Dewarping tab missing");
    tabs->setCurrentIndex(dewarpTab);
    waitForIdle(window, 60s, "the Dewarping tab to open");
    QWidget* dewarp = find("dewarpingBar");
    if (!dewarp)
      throw std::runtime_error("Dewarping bar missing");
    const int dewarpHeight = dewarp->height();
    if (!barShots.isEmpty())
      dewarp->grab().save(barShots + "/dewarping-bar.png");
    std::cout << "bars: fill " << fillHeight << " dewarping " << dewarpHeight << " compact " << compact << std::endl;
    QTest::keyClick(&window, Qt::Key_3, Qt::AltModifier);
    waitForIdle(window, 60s, "Fill Zones to open again");
    if (!Access::session(window).stages()->outputFilter()->fillZoneTabActive())
      throw std::runtime_error("Did not return to Fill Zones");
    if (fillHeight != dewarpHeight)
      throw std::runtime_error("Fill Zones and Dewarping bars differ in height");
    if (fillHeight > compact)
      throw std::runtime_error("Output tab bar is taller than the compact height");
  }
  const QString out = Access::session(window).fileNames().filePathFor(page.id());
  auto stamp = [&] {
    QFileInfo info(out);
    return info.exists() ? info.lastModified().toMSecsSinceEpoch() : 0;
  };
  auto editor = [&] {
    for (auto* e : window.findChildren<output::FillZoneEditor*>())
      if (e->isVisible())
        return e;
    throw std::runtime_error("Fill Zone editor missing");
  };
  auto reseed = [&] {
    auto* e = editor();
    bool texture = false;
    for (const auto& zone : e->zones()) {
      auto prop = zone.properties()->locateOrCreate<output::FillColorProperty>();
      if (prop->textureEnabled()) {
        prop->regenerateTexture();
        texture = true;
      }
    }
    if (!texture)
      throw std::runtime_error("Page has no texture fill");
    e->zones().commit();
  };
  QJsonObject report;
  // 1. Edit, then stay in Fill Zones: the export runs in the background.
  ageFile(out);
  const auto before = stamp();
  reseed();
  QPointer<QWidget> viewBefore = Access::imageFrameLayout(window).currentWidget();
  QElapsedTimer t;
  t.start();
  if (Access::fillExportPage(window) != page.id())
    throw std::runtime_error("No background export scheduled after the edit");
  waitUntil([&] { return !fillExportPending(window); }, 60s, "the background export to finish");
  const auto exported = stamp();
  report["background_export_ms"] = double(t.elapsed());
  if (exported == before)
    throw std::runtime_error("Background export did not write the output");
  const QImage background = ImageLoader::load(out);
  // 2. Output now loads the exported page.
  t.restart();
  QTest::keyClick(&window, Qt::Key_1, Qt::AltModifier);
  waitForIdle(window, 60s, "Output to load the exported page");
  report["output_after_background_ms"] = double(t.elapsed());
  // A reload replaces the tabbed view; a bare tab switch would keep showing the page from before the edit.
  if (viewBefore && Access::imageFrameLayout(window).currentWidget() == viewBefore)
    throw std::runtime_error("Output still shows the page from before the edit");
  if (Access::session(window).stages()->outputFilter()->fillZoneTabActive())
    throw std::runtime_error("Did not return to Output");
  if (stamp() != exported)
    throw std::runtime_error("Output processed the page again after the background export");
  // 3. The background result equals a normal Output render of the same zones.
  QFile::remove(out);
  ImageLoader::invalidate(out);
  Access::reload(window);
  waitForIdle(window, 60s, "the Output render");
  const QImage rendered = ImageLoader::load(out);
  if (rendered.isNull())
    throw std::runtime_error("Output render missing");
  if (rendered.convertToFormat(QImage::Format_RGB32) != background.convertToFormat(QImage::Format_RGB32))
    throw std::runtime_error("Background export differs from an Output render");
  // 4. Edit and switch to Output at once: the pending export is dropped, Output renders.
  QTest::keyClick(&window, Qt::Key_3, Qt::AltModifier);
  waitForIdle(window, 60s, "Fill Zones to open again");
  ageFile(out);
  const auto beforeQuick = stamp();
  reseed();
  t.restart();
  QTest::keyClick(&window, Qt::Key_1, Qt::AltModifier);
  waitForIdle(window, 60s, "Output to render the edit");
  report["output_rendering_itself_ms"] = double(t.elapsed());
  if (fillExportPending(window))
    throw std::runtime_error("Pending export not dropped when Output was opened");
  // Negative check: the export timer (800 ms) must not start an export outside Fill Zones.
  scenario::holdFor(1200ms, "the background export timer must not fire outside Fill Zones");
  if (stamp() == beforeQuick)
    throw std::runtime_error("Output did not render the edit");
  if (Access::scheduler(window).singleRunning(PageJobScheduler::SingleJob::FillExport))
    throw std::runtime_error("Background export started outside Fill Zones");
  std::cout << QJsonDocument(report).toJson(QJsonDocument::Compact).toStdString() << std::endl;
  Access::closeWithoutSaving(window);
}

// Preview from the start (1.0.58, Ctrl+Shift+P; Ctrl+P is the full screen Fill zones mode since 1.0.96).
// 1.0.80: a fill zone added in Fill Zones and Ctrl+Shift+P at once: Preview renders the page first
// instead of showing the output saved before the edit.
void HomeScreenChecks::previewAfterFill(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the project to open");
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  PageInfo page;
  for (const auto& p : window.allPages())
    if (QFileInfo(p.imageId().filePath()).completeBaseName() == "page-037")
      page = p;
  if (page.isNull())
    throw std::runtime_error("page-037 missing");
  Access::switchStage(window, 6);
  waitForIdle(window, 60s, "Output to render the first page");
  Access::goToPage(window, page.id());
  waitForIdle(window, 60s, "page-037 to render in Output");  // renders and saves the page
  const QString out = Access::session(window).fileNames().filePathFor(page.id());
  if (!QFileInfo::exists(out))
    throw std::runtime_error("Output was not saved");
  scenario::activate(window);
  QTest::keyClick(&window, Qt::Key_3, Qt::AltModifier);
  waitForIdle(window, 60s, "Fill Zones to open");
  if (!Access::session(window).stages()->outputFilter()->fillZoneTabActive())
    throw std::runtime_error("Did not enter Fill Zones");
  output::FillZoneEditor* editor = nullptr;
  for (auto* e : window.findChildren<output::FillZoneEditor*>())
    if (e->isVisible())
      editor = e;
  if (!editor)
    throw std::runtime_error("Fill Zone editor missing");
  ageFile(out);  // a later save gets a later time
  const qint64 before = QFileInfo(out).lastModified().toMSecsSinceEpoch();
  const QSizeF size = editor->baseImage().size();
  PropertySet props;
  props.locateOrCreate<output::FillColorProperty>()->setColor(Qt::black);
  const QPolygonF box(QRectF(size.width() * .45, size.height() * .45, size.width() * .1, size.height() * .1));
  editor->zones().addZone(std::make_shared<EditableSpline>(SerializableSpline(box)), props);
  editor->zones().commit();
  child<QAction>(window, "actionPreviewFromStart")->trigger();
  // At once, before the background export (800 ms timer) could run.
  if (!Access::preview(window))
    throw std::runtime_error("Ctrl+Shift+P opened no preview");
  const auto renderBusy = [&] {
    return Access::scheduler(window).singleRunning(PageJobScheduler::SingleJob::PreviewRender)
           || !Access::previewPending(window).empty();
  };
  const auto resaved = [&] { return QFileInfo(out).lastModified().toMSecsSinceEpoch() > before; };
  waitUntil([&] { return renderBusy() || resaved(); }, 5s, "the preview render to start");
  waitUntil([&] { return !renderBusy(); }, 60s, "the preview render to finish");
  settle();
  const qint64 after = QFileInfo(out).lastModified().toMSecsSinceEpoch();
  const auto settings = Access::session(window).stages()->outputFilter()->settings();
  const auto stored = settings->getOutputParams(page.id());
  const bool current
      = stored && output::FillZoneComparator::equal(stored->fillZones(), settings->fillZonesForPage(page.id()));
  std::cout << "output saved again: " << (after > before) << ", saved fill zones current: " << current << std::endl;
  if (!(after > before) || !current)
    throw std::runtime_error("Preview showed the page saved before the fill edit");
  const QImage shown = ImageLoader::load(out);
  if (shown.isNull())
    throw std::runtime_error("Output unreadable");
  const QPoint mid(int(size.width() * .5), int(size.height() * .5));
  std::cout << "center pixel gray " << qGray(shown.pixel(mid)) << std::endl;
  if (qGray(shown.pixel(mid)) > 40)
    throw std::runtime_error("Rendered output does not show the new fill zone");
  Access::preview(window)->close();
  settle();
  Access::closeWithoutSaving(window);
}

// Diagnostic: try the Ctrl-click spot rule on every speck near (rx,ry) (fractions of the page).
void HomeScreenChecks::spotAt(MainWindow& window, const QString& path, const QString& pageName, double rx, double ry) {
  window.show();
  window.openProject(path);
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the project to open");
  waitForIdle(window, 60s, "the project to open");
  window.resize(1600, 1100);
  PageId page;
  for (const auto& p : window.allPages())
    if (QFileInfo(p.imageId().filePath()).completeBaseName() == pageName)
      page = p.id();
  if (page.isNull())
    throw std::runtime_error("page not found");
  child<QAction>(window, "actionSwitchFilter6")->trigger();
  waitForIdle(window, 60s, "Output to render the first page");
  Access::goToPage(window, page);
  waitForIdle(window, 60s, "the page in Output");
  QTest::keyClick(&window, Qt::Key_3, Qt::AltModifier);
  waitForIdle(window, 60s, "Fill Zones to open");
  output::FillZoneEditor* editor = nullptr;
  waitUntil([&] { return (editor = window.findChild<output::FillZoneEditor*>()) != nullptr; }, 60s,
            "the Fill Zones editor to open");
  waitUntil([&] { return !editor->baseImage().isNull(); }, 10s, "the Fill Zones base image");
  const QImage base = editor->baseImage();
  const QImage gray = base.convertToFormat(QImage::Format_Grayscale8);
  const double ppm = base.dotsPerMeterX() > 0 ? base.dotsPerMeterX() / 1000. : 300. / 25.4;
  const QPoint c(int(rx * base.width()), int(ry * base.height()));
  std::cout << "base " << base.width() << "x" << base.height() << " format " << int(base.format()) << " ppm " << ppm
            << " around " << c.x() << "," << c.y() << std::endl;
  const QRect area = QRect(c - QPoint(200, 200), QSize(401, 401)).intersected(base.rect());
  std::vector<unsigned char> seen(size_t(area.width()) * area.height());
  for (int y = 0; y < area.height(); ++y)
    for (int x = 0; x < area.width(); ++x) {
      if (seen[size_t(y) * area.width() + x] || qGray(gray.pixel(area.x() + x, area.y() + y)) >= 160)
        continue;
      std::vector<QPoint> group{QPoint(x, y)};
      seen[size_t(y) * area.width() + x] = 1;
      QRect box(x, y, 1, 1);
      for (size_t k = 0; k < group.size() && group.size() < 2000; ++k) {
        auto q = group[k];
        box = box.united(QRect(q, QSize(1, 1)));
        for (int dy = -1; dy <= 1; ++dy)
          for (int dx = -1; dx <= 1; ++dx) {
            int xx = q.x() + dx, yy = q.y() + dy;
            if (xx < 0 || yy < 0 || xx >= area.width() || yy >= area.height())
              continue;
            size_t j = size_t(yy) * area.width() + xx;
            if (!seen[j] && qGray(gray.pixel(area.x() + xx, area.y() + yy)) < 160) {
              seen[j] = 1;
              group.push_back(QPoint(xx, yy));
            }
          }
      }
      if (box.width() > 60 || box.height() > 60)
        continue;
      const QPointF at = QPointF(box.center()) + area.topLeft();
      std::cout << "speck at " << at.x() << "," << at.y() << " size " << box.width() << "x" << box.height() << " px "
                << group.size() << ": ";
      try {
        auto z = output::isolatedSpotZone(base, at, ppm, .9 * ppm);
        std::cout << "OK " << z.boundingRect().width() << "x" << z.boundingRect().height() << std::endl;
      } catch (const std::exception& e) {
        std::cout << "REFUSED " << e.what() << std::endl;
      }
    }
}

void HomeScreenChecks::spotNearZone(MainWindow& window, const QString& path, const QString& pageName) {
  window.show();
  window.openProject(path);
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the project to open");
  waitForIdle(window, 60s, "the project to open");
  window.resize(1600, 1100);
  PageId page;
  for (const auto& p : window.allPages())
    if (QFileInfo(p.imageId().filePath()).completeBaseName() == pageName)
      page = p.id();
  if (page.isNull())
    throw std::runtime_error("page not found");
  child<QAction>(window, "actionSwitchFilter6")->trigger();
  waitForIdle(window, 60s, "Output to render the first page");
  Access::goToPage(window, page);
  waitForIdle(window, 60s, "the page in Output");
  QTest::keyClick(&window, Qt::Key_3, Qt::AltModifier);
  waitForIdle(window, 60s, "Fill Zones to open");
  output::FillZoneEditor* editor = nullptr;
  waitUntil([&] { return (editor = window.findChild<output::FillZoneEditor*>()) != nullptr; }, 60s,
            "the Fill Zones editor to open");
  waitUntil([&] { return !editor->baseImage().isNull(); }, 10s, "the Fill Zones base image");
  auto zoneCount = [&] {
    int n = 0;
    for (const auto& z : editor->zones()) {
      (void) z;
      ++n;
    }
    return n;
  };
  const QImage base = editor->baseImage().convertToFormat(QImage::Format_Grayscale8);
  // The hole: the bounding box of the first zone's points that are not on the page edge.
  QRectF hole;
  for (const auto& zone : editor->zones()) {
    const QPolygonF poly = zone.spline()->toPolygon();
    for (const QPointF& q : poly)
      if (q.x() > 2 && q.y() > 2 && q.x() < base.width() - 3 && q.y() < base.height() - 3) {
        if (hole.isNull())
          hole = QRectF(q, QSizeF(1e-6, 1e-6));
        hole.setLeft(std::min(hole.left(), q.x()));
        hole.setTop(std::min(hole.top(), q.y()));
        hole.setRight(std::max(hole.right(), q.x()));
        hole.setBottom(std::max(hole.bottom(), q.y()));
      }
  }
  std::cout << "page " << base.width() << "x" << base.height() << ", zones " << zoneCount() << ", hole " << hole.x()
            << "," << hole.y() << " " << hole.width() << "x" << hole.height() << std::endl;
  if (hole.isNull())
    throw std::runtime_error("no zone with a hole on this page");
  // Small dark marks near the four corners of the hole.
  int tested = 0, inside = 0, insideOk = 0, outsideRefused = 0;
  for (const QPointF corner : {hole.topLeft(), hole.topRight(), hole.bottomLeft(), hole.bottomRight()}) {
    const QRect area = QRect(corner.toPoint() - QPoint(150, 150), QSize(301, 301)).intersected(base.rect());
    std::vector<unsigned char> seen(size_t(area.width()) * area.height());
    for (int y = 0; y < area.height(); ++y)
      for (int x = 0; x < area.width(); ++x) {
        if (seen[size_t(y) * area.width() + x] || qGray(base.pixel(area.x() + x, area.y() + y)) >= 120)
          continue;
        std::vector<QPoint> group{QPoint(x, y)};
        seen[size_t(y) * area.width() + x] = 1;
        QRect box(x, y, 1, 1);
        for (size_t k = 0; k < group.size() && group.size() < 400; ++k) {
          auto q = group[k];
          box = box.united(QRect(q, QSize(1, 1)));
          for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
              int xx = q.x() + dx, yy = q.y() + dy;
              if (xx < 0 || yy < 0 || xx >= area.width() || yy >= area.height())
                continue;
              size_t j = size_t(yy) * area.width() + xx;
              if (!seen[j] && qGray(base.pixel(area.x() + xx, area.y() + yy)) < 120) {
                seen[j] = 1;
                group.emplace_back(xx, yy);
              }
            }
        }
        if (group.size() < 2 || group.size() >= 60 || box.width() > 12 || box.height() > 12)
          continue;  // specks only
        const QPointF mark = QPointF(box.center()) + area.topLeft();
        // Only marks the detector accepts as specks (as the editor calls it); letters are refused anyway.
        {
          const QImage& image = editor->baseImage();
          const double ppm = image.dotsPerMeterX() > 0 ? image.dotsPerMeterX() / 1000. : 300. / 25.4;
          const auto map = editor->imageToWidget();
          const double scale = std::max(.01, std::hypot(map.m11(), map.m12()));
          try {
            output::isolatedSpotZone(image, mark, ppm, std::max(.9 * ppm, 8. / scale));
          } catch (const std::exception&) {
            continue;
          }
        }
        const bool inHole = hole.contains(mark);
        waitForIdle(window, 60s, "the page before the next mark");
        for (auto* e : window.findChildren<output::FillZoneEditor*>())
          if (e->isVisible())
            editor = e;
        const int before = int(zoneCount());
        const QPointF at = editor->imageToWidget().map(mark + QPointF(.5, .5));
        QMouseEvent press(QEvent::MouseButtonPress, at, editor->viewport()->mapToGlobal(at), Qt::LeftButton,
                          Qt::LeftButton, Qt::ControlModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, at, editor->viewport()->mapToGlobal(at), Qt::LeftButton,
                            Qt::NoButton, Qt::ControlModifier);
        editor->setStatusTip(QString());
        QApplication::sendEvent(editor->viewport(), &press);
        QApplication::sendEvent(editor->viewport(), &release);
        settle();
        const bool added = int(zoneCount()) > before;
        std::cout << "  mark at " << qRound(mark.x()) << "," << qRound(mark.y()) << " (" << group.size() << " px, "
                  << (inHole ? "in the hole" : "outside, already filled")
                  << "): " << (added ? "spot zone added" : "refused: " + editor->statusTip().toStdString())
                  << std::endl;
        ++tested;
        if (inHole) {
          ++inside;
          insideOk += added;
        } else
          outsideRefused += !added;
        if (added) {
          EditableSpline::Ptr last;
          for (const auto& z : editor->zones())
            last = z.spline();
          editor->zones().removeZone(last);
          editor->zones().commit();
        }
      }
  }
  std::cout << tested << " marks: " << insideOk << " of " << inside << " in the hole got a zone, " << outsideRefused
            << " of " << tested - inside << " outside were refused" << std::endl;
  if (inside == 0)
    throw std::runtime_error("no speck found in the hole near its corners");
  if (insideOk != inside || outsideRefused != tested - inside)
    throw std::runtime_error("Ctrl+click near a fill zone is wrong");
  Access::closeWithoutSaving(window);
}

static int spotAtMode(const QStringList& args) {
  return scenario::runWithWindow([&](MainWindow& window) {
    HomeScreenChecks::spotAt(window, args[2], args[3], args[4].toDouble(), args[5].toDouble());
  });
}

static int spotNearZoneMode(const QStringList& args) {
  return scenario::runWithWindow([&](MainWindow& window) { HomeScreenChecks::spotNearZone(window, args[2], args[3]); });
}

static int fillExportMode(const QStringList& args) {
  return scenario::runWithWindow([&](MainWindow& window) { HomeScreenChecks::fillExport(window, args[2], args[3]); });
}

static int levelPresetsMode(const QStringList& args) {
  return scenario::runWithWindow([&](MainWindow& window) {
    HomeScreenChecks::levelPresetsProject(window, args[2], args.size() == 4 ? args[3] : QString());
  });
}

void scenario::registerOutputModes(std::vector<ScenarioMode>& modes) {
  modes.push_back(windowMode("--preview-fill-project", &HomeScreenChecks::previewAfterFill));
  modes.push_back({"--spot-at-project", 4, 4, "<project> <page name> <x fraction> <y fraction>", spotAtMode});
  modes.push_back({"--spot-near-zone-project", 2, 2, "<project> <page name>", spotNearZoneMode});
  modes.push_back({"--fill-export-project", 2, 2, "<project> <page name>", fillExportMode});
  modes.push_back(windowMode("--fill-background-project", &HomeScreenChecks::fillBackground));
  modes.push_back({"--level-presets-project", 1, 2, "<project> [<examples folder>]", levelPresetsMode});
}
