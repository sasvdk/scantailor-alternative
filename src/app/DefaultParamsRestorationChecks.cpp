// SPDX-License-Identifier: GPL-3.0-or-later
#include <QCheckBox>
#include <QComboBox>
#include <QDomDocument>
#include <QDoubleSpinBox>
#include <QFontDatabase>
#include <QGroupBox>
#include <QMenu>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSpinBox>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QToolButton>
#include <iostream>
#include <stdexcept>
#include <string>
#include "Application.h"
#include "ColorSchemeManager.h"
#include "DarkColorScheme.h"
#include "DefaultParamsDialog.h"
#include "DefaultParamsDialogTestAccess.h"
#include "DefaultParamsProfileManager.h"
#include "DefaultParamsProvider.h"
#include "filters/output/PaperTextureWidget.h"
#include "filters/output/Params.h"
#include "filters/output/Utils.h"

using DialogAccess = DefaultParamsDialog::TestAccess;

static void require(bool ok, const char* why) {
  if (!ok)
    throw std::runtime_error(why);
}

// The dialog's Ui base class is private, so its widgets are found by the object names uic gave them.
template <class Widget>
static Widget* named(QObject& parent, const char* objectName) {
  Widget* found = parent.findChild<Widget*>(objectName);
  if (!found)
    throw std::runtime_error(std::string("no widget named ") + objectName);
  return found;
}

class DefaultParamsRestorationChecks {
 public:
  static void run(Application& app) {
    QTemporaryDir storage;
    require(storage.isValid(), "Profile storage temp failed");
    DefaultParamsDialog dialog(nullptr, storage.path());
    for (int i = 0; i < named<QTabWidget>(dialog, "tabWidget")->count(); ++i)
      require(named<QTabWidget>(dialog, "tabWidget")->widget(i)->isEnabled(), "Built-in defaults are greyed out");
    named<QTabWidget>(dialog, "tabWidget")->setCurrentIndex(named<QTabWidget>(dialog, "tabWidget")->count() - 1);
    dialog.show();
    app.processEvents();
    dialog.resize(770, 790);
    app.processEvents();
    // The initial width suits Segoe UI. With a wider font (Linux, macOS) the dialog widens itself by what the tab
    // lacks, so what must hold everywhere is that no horizontal scrolling is left; on Windows it must not widen.
    DialogAccess::widenToAvoidHorizontalScrolling(dialog, 4000);
    app.processEvents();
    std::cout << "Default Output tab: dialog " << dialog.width() << " px wide\n";
#ifdef Q_OS_WIN
    require(dialog.width() == 770, "Default parameters dialog needed to widen for Default Output");
#endif
    require(named<QGroupBox>(dialog, "thresholdOptions")->height() < 300, "Threshold stretches into unused space");
    require(!dialog.findChild<CollapsibleGroupBox*>("paperRestorationGroup"), "Conversion defaults remain collapsible");
    require(!DialogAccess::textureWidget(dialog).findChild<QToolButton*>("collapseButton")->isVisible(),
            "Texture defaults show collapse button");
    require(named<QScrollArea>(dialog, "scrollArea_6")->horizontalScrollBar()->maximum() == 0,
            "Default Output needs horizontal scrolling at initial size");
    DialogAccess::loadParams(dialog, DefaultParams());
    named<QComboBox>(dialog, "colorModeSelector")
        ->setCurrentIndex(named<QComboBox>(dialog, "colorModeSelector")->findData(output::COLOR_GRAYSCALE));
    require(named<QCheckBox>(dialog, "fillOffcutFromPaperCB")->isEnabled(),
            "Offcut source control unavailable in color defaults");
    named<QCheckBox>(dialog, "fillOffcutFromPaperCB")->setChecked(true);
    named<QComboBox>(dialog, "colorModeSelector")
        ->setCurrentIndex(named<QComboBox>(dialog, "colorModeSelector")->findData(output::PAPER_GRAYSCALE));
    require(named<QCheckBox>(dialog, "paperRestorationCB")->isEnabled(),
            "Conversion unavailable in color/grayscale defaults");
    if (!named<QCheckBox>(dialog, "paperRestorationCB")->isChecked())
      named<QCheckBox>(dialog, "paperRestorationCB")->click();
    // Reproduce user activation after the mode-change signal has already run.
    named<QComboBox>(dialog, "colorModeSelector")
        ->setCurrentIndex(named<QComboBox>(dialog, "colorModeSelector")->findData(output::COLOR_GRAYSCALE));
    named<QCheckBox>(dialog, "paperRestorationCB")->setChecked(false);
    const int conversionIndex = named<QComboBox>(dialog, "colorModeSelector")->findData(output::PAPER_GRAYSCALE);
    named<QComboBox>(dialog, "colorModeSelector")->setCurrentIndex(conversionIndex);
    QMetaObject::invokeMethod(named<QComboBox>(dialog, "colorModeSelector"), "activated", Qt::DirectConnection,
                              Q_ARG(int, conversionIndex));
    auto* backgroundEnabled = DialogAccess::textureWidget(dialog).findChild<QCheckBox*>("paperTextureEnabled");
    require(named<QCheckBox>(dialog, "paperRestorationCB")->isChecked() && backgroundEnabled
                && backgroundEnabled->isEnabled(),
            "Choosing grayscale mode leaves background replacement disabled");
    require(named<QSpinBox>(dialog, "grayscaleTone")->isEnabled()
                && named<QSpinBox>(dialog, "grayscaleWhitePoint")->isEnabled(),
            "Choosing grayscale mode leaves adjustment controls disabled");
    named<QCheckBox>(dialog, "paperRestorationCB")->click();
    require(!backgroundEnabled->isEnabled(), "Disabling conversion leaves background enabled");
    named<QCheckBox>(dialog, "paperRestorationCB")->click();
    require(backgroundEnabled->isEnabled(), "Re-enabling conversion leaves background disabled");
    named<QCheckBox>(dialog, "paperInteriorCB")->setChecked(false);
    named<QComboBox>(dialog, "paperMarginCombo")->setCurrentIndex(2);
    named<QDoubleSpinBox>(dialog, "paperToleranceSpin")->setValue(27);
    named<QSpinBox>(dialog, "grayscaleWhitePoint")->setValue(225);
    require(!named<QCheckBox>(dialog, "equalizeIlluminationColorCB")->isEnabled()
                && !named<QCheckBox>(dialog, "posterizeCB")->isEnabled(),
            "Conflicting controls still enabled");
    output::PaperTextureOptions texture;
    texture.enabled = true;
    texture.twoBackgrounds = true;
    texture.first = "odd.psd";
    texture.second = "even.psd";
    texture.opacity = 89;
    DialogAccess::textureWidget(dialog).setOptions(texture);
    auto params = DialogAccess::buildParams(dialog);
    require(params->getOutputParams().getColorParams().colorCommonOptions().paperTexture() == texture,
            "Default dialog lost background settings");
    require(params->getOutputParams().getColorParams().colorCommonOptions().fillOffcutFromPaper(),
            "Defaults lost offcut texture setting");
    auto expected = params->getOutputParams().getColorParams().colorCommonOptions().paperRestoration();
    require(expected.enabled && !expected.interior && expected.margins == 2 && expected.tolerance == 27
                && expected.whitePoint == 225,
            "Default dialog did not collect conversion settings");
    QTemporaryDir temporary;
    require(temporary.isValid(), "Temporary profile directory failed");
    DefaultParamsProfileManager profiles(temporary.path());
    require(profiles.writeProfile(*params, "conversion"), "Cannot save profile");
    DefaultParamsProfileManager::LoadStatus status;
    auto loaded = profiles.readProfile("conversion", &status);
    require(loaded && status == DefaultParamsProfileManager::SUCCESS, "Cannot reload profile");
    require(loaded->getOutputParams().getColorParams().colorCommonOptions().paperRestoration() == expected,
            "Saved profile lost conversion settings");
    require(loaded->getOutputParams().getColorParams().colorCommonOptions().fillOffcutFromPaper(),
            "Profile lost offcut texture setting");
    require(loaded->getOutputParams().getColorParams().colorCommonOptions().paperTexture() == texture,
            "Profile lost backgrounds");
    DialogAccess::loadParams(dialog, *loaded);
    require(named<QCheckBox>(dialog, "paperRestorationCB")->isChecked()
                && !named<QCheckBox>(dialog, "paperInteriorCB")->isChecked()
                && named<QComboBox>(dialog, "paperMarginCombo")->currentIndex() == 2
                && named<QDoubleSpinBox>(dialog, "paperToleranceSpin")->value() == 27,
            "Profile controls did not reload");
    named<QComboBox>(dialog, "colorModeSelector")
        ->setCurrentIndex(named<QComboBox>(dialog, "colorModeSelector")->findData(output::BLACK_AND_WHITE));
    require(!named<QGroupBox>(dialog, "paperRestorationGroup")->isEnabled(), "Conversion controls active in B&W");
    named<QComboBox>(dialog, "colorModeSelector")
        ->setCurrentIndex(named<QComboBox>(dialog, "colorModeSelector")->findData(output::PAPER_GRAYSCALE));
    require(named<QCheckBox>(dialog, "paperRestorationCB")->isChecked()
                && named<QDoubleSpinBox>(dialog, "paperToleranceSpin")->value() == 27,
            "Mode switch reset conversion settings");
    DefaultParamsProvider::getInstance().setParams(std::move(loaded), "conversion-test");
    const auto inherited = output::Utils::buildDefaultParams();
    require(inherited.colorParams().colorCommonOptions().paperRestoration() == expected,
            "New output parameters did not inherit conversion defaults");
    QDomDocument doc;
    auto xml = params->toXml(doc, "default-params");
    auto nodes = xml.elementsByTagName("paper-restoration");
    require(nodes.size() == 1, "Unexpected profile conversion node count");
    auto node = nodes.at(0);
    node.parentNode().removeChild(node);
    DefaultParams oldProfile(xml);
    require(!oldProfile.getOutputParams().getColorParams().colorCommonOptions().paperRestoration().enabled,
            "Old profile unexpectedly enables conversion");
    named<QComboBox>(dialog, "colorModeSelector")
        ->setCurrentIndex(named<QComboBox>(dialog, "colorModeSelector")->findData(output::PAPER_GRAYSCALE));
    DialogAccess::commitChanges(dialog);
    DefaultParamsProfileManager savedProfiles(storage.path());
    auto committed = savedProfiles.readProfile(DefaultParamsProvider::getInstance().getProfileName());
    require(committed && committed->getOutputParams().getColorParams().colorCommonOptions().paperTexture() == texture,
            "OK did not persist edited builtin background settings");
    DefaultParamsDialog reopened(nullptr, storage.path());
    require(DialogAccess::textureWidget(reopened).options() == texture, "Reopened defaults lost backgrounds");
    const QString snapshot = qEnvironmentVariable("STA_DEFAULTS_SNAPSHOT");
    if (!snapshot.isEmpty()) {
      for (auto* tabs : dialog.findChildren<QTabWidget*>()) {
        for (int i = 0; i < tabs->count(); ++i)
          if (tabs->tabText(i).contains("Output"))
            tabs->setCurrentIndex(i);
      }
      dialog.resize(770, 790);
      dialog.show();
      app.processEvents();
      dialog.grab().save(snapshot);
      QMenu menu;
      auto* first = menu.addAction("New project...");
      menu.addAction("Open project...");
      menu.addAction("Save project");
      auto* checked = menu.addAction("Example checked option");
      checked->setCheckable(true);
      checked->setChecked(true);
      menu.addSeparator();
      menu.addAction("Exit");
      menu.ensurePolished();
      menu.resize(menu.sizeHint());
      menu.grab().save(snapshot + "-menu.png");
      std::cout << "Menu row height (logical pixels): " << menu.actionGeometry(first).height() << '\n';
      require(named<QGroupBox>(dialog, "thresholdOptions")->height() < 300, "Threshold stretches after resize");
      dialog.resize(1250, 1000);
      app.processEvents();
      require(named<QGroupBox>(dialog, "thresholdOptions")->height() < 300, "Threshold stretches in a larger dialog");
    }
  }
};
int main(int argc, char** argv) {
  Application app(argc, argv);
  QTemporaryDir settings;
  QCoreApplication::setOrganizationName("STA-Test");
  QCoreApplication::setApplicationName("restoration-defaults-check");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
  int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
  if (font >= 0)
    app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(), 9));
  if (qEnvironmentVariableIsSet("STA_DEFAULTS_DARK"))
    ColorSchemeManager::instance().setColorScheme(DarkColorScheme());
  try {
    DefaultParamsRestorationChecks::run(app);
    std::cout << "Default controls, profile save/reload, old profiles and new-page inheritance passed\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
