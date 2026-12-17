// SPDX-License-Identifier: GPL-3.0-or-later
#include "OptionsWidget.h"
#include "OutputApplyScope.h"
#include "PaperTextureWidget.h"
#include "ApplyColorsDialog.h"
#include "Settings.h"
#include "PageSelectionProvider.h"
#include "DarkColorScheme.h"
#include "ColorSchemeManager.h"
#include <QApplication>
#include <QFontDatabase>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QScopeGuard>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QMessageBox>
#include <QTimer>
#include "FillColorProperty.h"
#include "FillZoneComparator.h"
#include <QVBoxLayout>
#include <QSettings>
#include <QTemporaryDir>
#include <QDir>
#include <iostream>
using namespace output;
struct Selection : PageSelectionProvider {
  PageSequence allPages() const override { return {}; }
  std::set<PageId> selectedPages() const override { return {}; }
  std::vector<PageRange> selectedRanges() const override { return {}; }
};
void require(bool ok, const char* why) {
  if (!ok)
    throw std::runtime_error(why);
}
int main(int argc, char** argv) {
  QApplication app(argc, argv);
  QTemporaryDir tmp;
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, tmp.path());
  QCoreApplication::setOrganizationName("STA-Test");
  QCoreApplication::setApplicationName("output-ui-test");
  int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
  if (font >= 0)
    app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(), 9));
  ColorSchemeManager::instance().setColorScheme(DarkColorScheme());
  try {
    auto settings = std::make_shared<Settings>();
    PageId source(ImageId("source.tif")), dest(ImageId("dest.tif"));
    Params s, d;
    auto color = s.colorParams();
    color.setColorMode(PAPER_GRAYSCALE);
    auto common = color.colorCommonOptions();
    auto paper = common.paperRestoration();
    paper.enabled = true;
    paper.tone = 2;
    paper.whitePoint = 225;
    paper.margins = 2;
    common.setPaperRestoration(paper);
    auto bg = common.paperTexture();
    bg.enabled = true;
    bg.first = "D:/Scans/Backgrounds/background01.psd";
    bg.second = "D:/Scans/Backgrounds/background02.psd";
    bg.twoBackgrounds = true;
    common.setPaperTexture(bg);
    common.setFillMargins(true);
    common.setWienerCoef(.2);
    color.setColorCommonOptions(common);
    auto bw = color.blackWhiteOptions();
    bw.setThresholdAdjustment(30);
    bw.setNormalizeIllumination(true);
    color.setBlackWhiteOptions(bw);
    s.setColorParams(color);
    settings->setParams(source, s);
    auto target = d.colorParams();
    auto tc = target.colorCommonOptions();
    auto tb = tc.paperTexture();
    tb.skip = true;
    tc.setPaperTexture(tb);
    target.setColorCommonOptions(tc);
    d.setColorParams(target);
    settings->setParams(dest, d);
    OptionsWidget panel(settings, PageSelectionAccessor(std::make_shared<Selection>()));
    panel.preUpdateUI(source);
    QScrollArea scroll;
    scroll.setWidgetResizable(true);
    scroll.setWidget(&panel);
    auto detach = qScopeGuard([&] { scroll.takeWidget(); });
    scroll.resize(320, 1000);
    scroll.show();
    app.processEvents();
    require(scroll.horizontalScrollBar()->maximum() == 0, "Output panel requires horizontal scrolling at 320px");
    auto* root = qobject_cast<QVBoxLayout*>(panel.layout());
    require(root->indexOf(panel.findChild<QWidget*>("modePanelSection")) == 0, "Mode not first");
    require(root->indexOf(panel.findChild<QWidget*>("dpiPanelSection")) == root->count() - 2, "DPI not last");
    auto* background = panel.findChild<PaperTextureWidget*>();
    auto* field = background->findChild<QLineEdit*>("paperTextureFirst");
    require(field->text() == "background01.psd" && background->options().first == bg.first,
            "Filename display lost original full path");
    require(field->toolTip().contains("Backgrounds"), "Full path tooltip absent");
    background->setCollapsed(false);
    auto* convert = panel.findChild<QCheckBox*>("paperRestorationCB");
    convert->click();
    require(background->isCollapsed() && background->isHidden(), "Unavailable background body was not collapsed");
    require(!background->parentWidget()->isEnabled(), "Background heading enabled without conversion");
    convert->click();
    require(background->parentWidget()->isEnabled(), "Background remains disabled after conversion");
    for (auto name : {"modePanel", "commonOptions"}) {
      auto* group = panel.findChild<CollapsibleGroupBox*>(name);
      group->setCollapsed(true);
      group->setCollapsed(false);
    }
    panel.findChild<CollapsibleGroupBox*>("commonOptions")->setCollapsed(true);
    panel.preUpdateUI(source);
    app.processEvents();
    auto* filling = panel.findChild<CollapsibleGroupBox*>("fillingOptions");
    filling->setCollapsed(false);
    for (auto name : {"fillOffcutCB", "fillOffcutFromPaperCB", "fillOutsidePageBoxCB", "fillMarginsCB"})
      require(panel.findChild<QCheckBox*>(name)->isVisibleTo(&panel),
              "Moved Filling checkbox hidden by former section");
    require(!panel.findChild<QWidget*>("commonOptionsSection")->isEnabled(),
            "Image Preparation enabled in grayscale conversion mode");
    auto* preparation = panel.findChild<CollapsibleGroupBox*>("commonOptions");
    auto* modeSelector = panel.findChild<QComboBox*>("colorModeSelector");
    modeSelector->setCurrentIndex(modeSelector->findData(COLOR_GRAYSCALE));
    preparation->setCollapsed(false);
    modeSelector->setCurrentIndex(modeSelector->findData(PAPER_GRAYSCALE));
    require(preparation->isCollapsed() && preparation->isHidden(),
            "Unavailable Image Preparation body was not collapsed");
    // A control the mode hides while the section is closed must stay hidden when the section opens.
    const auto checkColorPreparation = [&](const char* why) {
      preparation->setCollapsed(false);
      for (auto name : {"equalizeIlluminationCB", "savitzkyGolaySmoothingCB", "morphologicalSmoothingCB"})
        require(!panel.findChild<QCheckBox*>(name)->isVisibleTo(&panel), why);
      require(panel.findChild<QCheckBox*>("equalizeIlluminationColorCB")->isVisibleTo(&panel), why);
    };
    modeSelector->setCurrentIndex(modeSelector->findData(MIXED));
    preparation->setCollapsed(false);
    modeSelector->setCurrentIndex(modeSelector->findData(PAPER_GRAYSCALE));
    modeSelector->setCurrentIndex(modeSelector->findData(COLOR_GRAYSCALE));
    checkColorPreparation("Black-and-white preparation option shown in Color after Color to Grayscale");
    modeSelector->setCurrentIndex(modeSelector->findData(MIXED));
    preparation->setCollapsed(true);
    modeSelector->setCurrentIndex(modeSelector->findData(COLOR_GRAYSCALE));
    checkColorPreparation("Black-and-white preparation option shown after opening a closed section in Color");
    modeSelector->setCurrentIndex(modeSelector->findData(PAPER_GRAYSCALE));
    auto* dewarp = panel.findChild<QComboBox*>("dewarpingModeSelector");
    auto* post = panel.findChild<QCheckBox*>("postDeskewCheck");
    require(dewarp && post, "Inline Dewarping controls absent");
    for (auto value : {OFF, AUTO, MARGINAL, MANUAL}) {
      dewarp->setCurrentIndex(dewarp->findData(value));
      QMetaObject::invokeMethod(dewarp, "activated", Qt::DirectConnection, Q_ARG(int, dewarp->currentIndex()));
      require(settings->getParams(source).dewarpingOptions().dewarpingMode() == value,
              "Inline Dewarping mode not saved");
    }
    const bool previousPost = post->isChecked();
    post->click();
    require(settings->getParams(source).dewarpingOptions().needPostDeskew() != previousPost, "Post Deskew not saved");
    auto targetOptions = settings->getParams(dest).dewarpingOptions();
    targetOptions.setPostDeskewAngle(1.75);
    settings->setDewarpingOptions(dest, targetOptions);
    // preUpdateUI above re-ran the connection setup; one Apply click must still open exactly one window.
    panel.findChild<QPushButton*>("changeDewarpingButton")->click();
    auto* dewarpDialog = panel.findChild<ApplyColorsDialog*>();
    require(dewarpDialog, "Dewarping Apply must use destination-only requester");
    require(panel.findChildren<QDialog*>().size() == 1, "Dewarping Apply To opened more than one window");
    dewarpDialog->accepted(std::set<PageId>{dest});
    delete dewarpDialog;
    const auto applied = settings->getParams(dest).dewarpingOptions();
    require(applied.dewarpingMode() == MANUAL && applied.needPostDeskew() == post->isChecked()
                && applied.getPostDeskewAngle() == 1.75,
            "Dewarping Apply lost target angle or selected settings");
    auto* dpi = panel.findChild<QComboBox*>("outputDpiSelector");
    require(dpi && dpi->isEditable(), "Editable DPI dropdown missing");
    auto* resolution = panel.findChild<CollapsibleGroupBox*>("dpiPanel");
    resolution->setCollapsed(true);
    resolution->setCollapsed(false);
    app.processEvents();
    require(dpi->isVisibleTo(&panel), "DPI dropdown hidden after expanding resolution section");
    require(dpi->width() <= 100 && dpi->width() >= 50
                && abs(dpi->geometry().center().x() - resolution->rect().center().x()) <= 2,
            "DPI dropdown is not compact and centered");
    dpi->setCurrentText("600");
    QMetaObject::invokeMethod(dpi, "activated", Qt::DirectConnection, Q_ARG(int, dpi->currentIndex()));
    require(settings->getParams(source).outputDpi() == Dpi(600, 600),
            "DPI dropdown did not change current page resolution");
    auto* dpiApply = panel.findChild<QPushButton*>("changeDpiButton");
    dpiApply->click();
    auto* dpiDialog = panel.findChild<ApplyColorsDialog*>();
    require(dpiDialog, "DPI Apply requester absent");
    require(panel.findChildren<QDialog*>().size() == 1, "Output Resolution Apply To opened more than one window");
    dpiDialog->accepted(std::set<PageId>{dest});
    delete dpiDialog;
    require(settings->getParams(dest).outputDpi() == Dpi(600, 600), "DPI Apply failed");
    for (auto item : {std::pair<const char*, ApplyScope>{"modePanelApply", ApplyScope::Mode},
                      {"paperTextureWidgetApply", ApplyScope::Background},
                      {"commonOptionsApply", ApplyScope::Preparation},
                      {"thresholdOptionsApply", ApplyScope::Threshold},
                      {"colorOperationsOptionsApply", ApplyScope::Color},
                      {"pictureShapeOptionsApply", ApplyScope::Picture},
                      {"applyPaperConversionButton", ApplyScope::Paper},
                      {"applyColorsButton", ApplyScope::Filling}}) {
      auto* modeSelector = panel.findChild<QComboBox*>("colorModeSelector");
      modeSelector->setCurrentIndex(
          modeSelector->findData(item.second == ApplyScope::Preparation ? COLOR_GRAYSCALE : PAPER_GRAYSCALE));
      settings->setParams(dest, d);
      auto* button = panel.findChild<QPushButton*>(item.first);
      require(button, "Missing scoped header button");
      // Hidden sections still have a callable scope; test their operation without changing mode.
      button->click();
      auto* dialog = panel.findChild<ApplyColorsDialog*>();
      require(dialog, "Apply requester absent");
      require(panel.findChildren<ApplyColorsDialog*>().size() == 1,
              "One Apply To click opened more than one requester");
      dialog->accepted(std::set<PageId>{dest});
      delete dialog;
      auto result = settings->getParams(dest).colorParams();
      const auto expected = scopedColorParams(d.colorParams(), settings->getParams(source).colorParams(), item.second);
      auto expectedCommon = expected.colorCommonOptions();
      auto expectedBg = expectedCommon.paperTexture();
      expectedBg.first = bg.first;
      expectedBg.second = bg.second;
      expectedBg.twoBackgrounds = bg.twoBackgrounds;
      expectedCommon.setPaperTexture(expectedBg);
      require(result.colorMode() == expected.colorMode() && result.colorCommonOptions() == expectedCommon
                  && result.blackWhiteOptions() == expected.blackWhiteOptions(),
              "Apply scope leaked into unrelated settings");
    }
    // Independent scope sentinels, rather than only comparison with the helper.
    auto fill = scopedColorParams(target, color, ApplyScope::Filling);
    require(fill.colorCommonOptions().paperRestoration() == target.colorCommonOptions().paperRestoration()
                && fill.colorCommonOptions().paperTexture() == target.colorCommonOptions().paperTexture()
                && fill.blackWhiteOptions() == target.blackWhiteOptions() && fill.colorMode() == target.colorMode(),
            "Filling overwrites tone/background/threshold/mode");
    auto mode = scopedColorParams(target, color, ApplyScope::Mode);
    require(mode.colorCommonOptions() == target.colorCommonOptions()
                && mode.blackWhiteOptions() == target.blackWhiteOptions(),
            "Mode copies processing settings");
    auto repl = scopedColorParams(target, color, ApplyScope::Background);
    require(!repl.colorCommonOptions().paperTexture().skip
                && repl.colorCommonOptions().paperTexture().first == target.colorCommonOptions().paperTexture().first
                && repl.colorCommonOptions().paperRestoration() == target.colorCommonOptions().paperRestoration()
                && repl.colorMode() == target.colorMode(),
            "Background overwrites page exceptions or conversion");
    // 1.0.56: a section's Apply to… button shows only while the section is open.
    {
      int tested = 0;
      for (auto* g : panel.findChildren<CollapsibleGroupBox*>()) {
        if (g->objectName().isEmpty())
          continue;
        auto* shell = panel.findChild<QWidget*>(g->objectName() + "Section");
        if (!shell || !shell->isVisibleTo(&panel))
          continue;
        QPushButton* apply = nullptr;
        for (auto* button : shell->findChildren<QPushButton*>())
          if (!g->isAncestorOf(button))
            apply = button;
        if (!apply)
          continue;
        const bool wasCollapsed = g->isCollapsed();
        g->setCollapsed(true);
        app.processEvents();
        require(!apply->isVisibleTo(&panel), "Apply to… shown on a closed section");
        require(shell->height() == apply->parentWidget()->height(),
                "closed section taller than its header (empty space)");
        if (g->isEnabled()) {
          g->setCollapsed(false);
          app.processEvents();
          require(apply->isVisibleTo(&panel), "Apply to… hidden on an open section");
        }
        g->setCollapsed(wasCollapsed);
        app.processEvents();
        ++tested;
      }
      std::cout << "Apply to… follows open/closed on " << tested << " sections" << std::endl;
      require(tested >= 5, "too few sections with Apply to…");
    }
    const QString snapshots = qEnvironmentVariable("STA_OUTPUT_UI_SNAPSHOTS");
    if (!snapshots.isEmpty()) {
      QDir().mkpath(snapshots);
      background->setCollapsed(false);
      for (int n = 0; n < 5; ++n)
        app.processEvents();
      background->parentWidget()->grab().save(snapshots + "/background.png");
      for (auto name :
           {"commonOptions", "colorOperationsOptions", "thresholdOptions", "pictureShapeOptions", "splittingOptions",
            "despecklePanel", "processingOptionsPanel", "dewarpingPanel", "depthPerceptionPanel", "dpiPanel"})
        if (auto* group = panel.findChild<CollapsibleGroupBox*>(name))
          group->setCollapsed(true);
      app.processEvents();
      scroll.grab().save(snapshots + "/grayscale.png");
      for (auto name : {"modePanel", "paperRestorationGroup", "paperTextureWidget", "fillingOptions"})
        if (auto* group = panel.findChild<CollapsibleGroupBox*>(name))
          group->setCollapsed(true);
      panel.findChild<CollapsibleGroupBox*>("dewarpingPanel")->setCollapsed(false);
      resolution->setCollapsed(false);
      app.processEvents();
      for (int n = 0; n < 5; ++n)
        app.processEvents();
      for (auto name : {"modePanel", "paperRestorationGroup", "commonOptions", "fillingOptions"}) {
        auto* g = panel.findChild<CollapsibleGroupBox*>(name);
        require(g->parentWidget()->height() <= 40, "Collapsed section leaves excessive empty space");
      }
      scroll.grab().save(snapshots + "/dewarping-resolution.png");
      auto* selector = panel.findChild<QComboBox*>("colorModeSelector");
      selector->setCurrentIndex(selector->findData(BLACK_AND_WHITE));
      app.processEvents();
      require(panel.findChild<QWidget*>("commonOptionsSection")->isEnabled(),
              "Image Preparation not restored in B/W mode");
      scroll.grab().save(snapshots + "/black-white.png");
    }
    {
      auto* selector = panel.findChild<QComboBox*>("colorModeSelector");
      selector->setCurrentIndex(selector->findData(COLOR_GRAYSCALE));
      PropertySet textured;
      auto texture = textured.locateOrCreate<FillColorProperty>();
      texture->setTextureSource(QPolygonF(QRectF(20, 20, 20, 20)));
      texture->setNamedFillId("saved-texture");
      ZoneSet fills;
      fills.add(Zone(SerializableSpline(QPolygonF(QRectF(100, 100, 30, 30))), textured));
      PropertySet solid;
      solid.locateOrCreate<FillColorProperty>()->setColor(Qt::red);
      fills.add(Zone(SerializableSpline(QPolygonF(QRectF(150, 100, 30, 30))), solid));
      settings->setFillZones(source, fills);
      Settings::NamedFill saved;
      saved.name = "Texture";
      saved.zones = fills;
      settings->setNamedFill(4, saved);
      QTimer::singleShot(0, [] {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
          box->button(QMessageBox::Cancel)->click();
      });
      selector->setCurrentIndex(selector->findData(PAPER_GRAYSCALE));
      require(settings->getParams(source).colorParams().colorMode() == COLOR_GRAYSCALE
                  && selector->currentData().toInt() == COLOR_GRAYSCALE
                  && FillZoneComparator::equal(fills, settings->fillZonesForPage(source)),
              "Cancelled mode switch changed mode or zones");
      auto acceptConversion = [] {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
          for (auto* button : box->buttons())
            if (button->text() == "Convert and continue")
              button->click();
      };
      QTimer::singleShot(0, acceptConversion);
      selector->setCurrentIndex(selector->findData(PAPER_GRAYSCALE));
      require(settings->getParams(source).colorParams().colorMode() == PAPER_GRAYSCALE
                  && !settings->hasTexturedFillZones(source),
              "Mode conversion did not finish");
      auto result = settings->fillZonesForPage(source);
      auto it = result.begin();
      require(it->properties().locateOrDefault<FillColorProperty>()->color() == Qt::white
                  && it->spline().toPolygon() == fills.begin()->spline().toPolygon(),
              "Mode conversion changed shape or missed white");
      ++it;
      require(it->properties().locateOrDefault<FillColorProperty>()->color() == Qt::red,
              "Conversion changed solid fill color");
      require(FillZoneComparator::equal(settings->namedFill(4).zones, fills), "Conversion changed saved preset");
      auto params = settings->getParams(dest);
      auto colors = params.colorParams();
      colors.setColorMode(COLOR_GRAYSCALE);
      params.setColorParams(colors);
      settings->setParams(dest, params);
      settings->setFillZones(dest, fills);
      auto apply = [&] {
        auto* button = panel.findChild<QPushButton*>("modePanelApply");
        require(button, "Mode Apply button missing");
        button->click();
        const auto dialogs = panel.findChildren<ApplyColorsDialog*>();
        require(!dialogs.empty(), "Mode Apply dialog missing");
        auto* dialog = dialogs.last();
        dialog->accepted(std::set<PageId>{dest});
        delete dialog;
      };
      QTimer::singleShot(0, [] {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
          box->button(QMessageBox::Cancel)->click();
      });
      apply();
      require(settings->getParams(dest).colorParams().colorMode() == COLOR_GRAYSCALE
                  && settings->hasTexturedFillZones(dest),
              "Cancelled bulk switch changed destination");
      QTimer::singleShot(0, acceptConversion);
      apply();
      require(settings->getParams(dest).colorParams().colorMode() == PAPER_GRAYSCALE
                  && !settings->hasTexturedFillZones(dest),
              "Bulk switch did not convert destination");
    }
    std::cout << "Header layout, filename paths, conversion dependency, isolated Apply scopes and texture "
                 "conversion/cancel passed\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << std::endl;
    return 1;
  }
}
