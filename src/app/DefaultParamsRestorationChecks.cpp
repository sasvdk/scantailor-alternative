// SPDX-License-Identifier: GPL-3.0-or-later
#include "DefaultParamsDialog.h"
#include "Application.h"
#include "filters/output/PaperTextureWidget.h"
#include "DefaultParamsProvider.h"
#include "DefaultParamsProfileManager.h"
#include "filters/output/Utils.h"
#include "filters/output/Params.h"
#include <QTemporaryDir>
#include <QSettings>
#include <QFontDatabase>
#include <QTabWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QDomDocument>
#include <QToolButton>
#include <QMenu>
#include "DarkColorScheme.h"
#include "ColorSchemeManager.h"
#include <QScrollBar>
#include <QScrollArea>
#include <iostream>
#include <stdexcept>

static void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
class DefaultParamsRestorationChecks {
 public:
  static void run(Application& app) {
    QTemporaryDir storage;require(storage.isValid(),"Profile storage temp failed");
    DefaultParamsDialog dialog(nullptr,storage.path());
    for(int i=0;i<dialog.tabWidget->count();++i)require(dialog.tabWidget->widget(i)->isEnabled(),"Built-in defaults are greyed out");
    dialog.tabWidget->setCurrentIndex(dialog.tabWidget->count()-1);
    dialog.show();app.processEvents();
    dialog.resize(770,790);app.processEvents();
    require(dialog.thresholdOptions->height()<300,"Threshold stretches into unused space");
    require(!dialog.findChild<CollapsibleGroupBox*>("paperRestorationGroup"),"Conversion defaults remain collapsible");
    require(!dialog.m_textureWidget->findChild<QToolButton*>("collapseButton")->isVisible(),"Texture defaults show collapse button");
    require(dialog.scrollArea_6->horizontalScrollBar()->maximum()==0,"Default Output needs horizontal scrolling at initial size");
    dialog.loadParams(DefaultParams());
    dialog.colorModeSelector->setCurrentIndex(dialog.colorModeSelector->findData(output::COLOR_GRAYSCALE));
    require(dialog.fillOffcutFromPaperCB->isEnabled(),"Offcut source control unavailable in color defaults");dialog.fillOffcutFromPaperCB->setChecked(true);
    dialog.colorModeSelector->setCurrentIndex(dialog.colorModeSelector->findData(output::PAPER_GRAYSCALE));
    require(dialog.paperRestorationCB->isEnabled(),"Conversion unavailable in color/grayscale defaults");
    if(!dialog.paperRestorationCB->isChecked())dialog.paperRestorationCB->click();
    // Reproduce user activation after the mode-change signal has already run.
    dialog.colorModeSelector->setCurrentIndex(dialog.colorModeSelector->findData(output::COLOR_GRAYSCALE));
    dialog.paperRestorationCB->setChecked(false);
    const int conversionIndex=dialog.colorModeSelector->findData(output::PAPER_GRAYSCALE);
    dialog.colorModeSelector->setCurrentIndex(conversionIndex);
    QMetaObject::invokeMethod(dialog.colorModeSelector,"activated",Qt::DirectConnection,Q_ARG(int,conversionIndex));
    auto* backgroundEnabled=dialog.m_textureWidget->findChild<QCheckBox*>("paperTextureEnabled");
    require(dialog.paperRestorationCB->isChecked()&&backgroundEnabled&&backgroundEnabled->isEnabled(),"Choosing grayscale mode leaves background replacement disabled");
    require(dialog.m_toneSpin->isEnabled()&&dialog.m_whitePointSpin->isEnabled(),"Choosing grayscale mode leaves adjustment controls disabled");
    dialog.paperRestorationCB->click();require(!backgroundEnabled->isEnabled(),"Disabling conversion leaves background enabled");
    dialog.paperRestorationCB->click();require(backgroundEnabled->isEnabled(),"Re-enabling conversion leaves background disabled");
    dialog.paperInteriorCB->setChecked(false);
    dialog.paperMarginCombo->setCurrentIndex(2);
    dialog.paperToleranceSpin->setValue(27);
    dialog.m_whitePointSpin->setValue(225);
    require(!dialog.equalizeIlluminationColorCB->isEnabled()&&!dialog.posterizeCB->isEnabled(),"Conflicting controls still enabled");
    output::PaperTextureOptions texture;texture.enabled=true;texture.twoBackgrounds=true;
    texture.first="odd.psd";texture.second="even.psd";texture.opacity=89;dialog.m_textureWidget->setOptions(texture);
    auto params=dialog.buildParams();
    require(params->getOutputParams().getColorParams().colorCommonOptions().paperTexture()==texture,"Default dialog lost background settings");
    require(params->getOutputParams().getColorParams().colorCommonOptions().fillOffcutFromPaper(),"Defaults lost offcut texture setting");
    auto expected=params->getOutputParams().getColorParams().colorCommonOptions().paperRestoration();
    require(expected.enabled&&!expected.interior&&expected.margins==2&&expected.tolerance==27&&expected.whitePoint==225,"Default dialog did not collect conversion settings");
    QTemporaryDir temporary;require(temporary.isValid(),"Temporary profile directory failed");
    DefaultParamsProfileManager profiles(temporary.path());
    require(profiles.writeProfile(*params,"conversion"),"Cannot save profile");
    DefaultParamsProfileManager::LoadStatus status;
    auto loaded=profiles.readProfile("conversion",&status);
    require(loaded&&status==DefaultParamsProfileManager::SUCCESS,"Cannot reload profile");
    require(loaded->getOutputParams().getColorParams().colorCommonOptions().paperRestoration()==expected,"Saved profile lost conversion settings");
    require(loaded->getOutputParams().getColorParams().colorCommonOptions().fillOffcutFromPaper(),"Profile lost offcut texture setting");
    require(loaded->getOutputParams().getColorParams().colorCommonOptions().paperTexture()==texture,"Profile lost backgrounds");
    dialog.loadParams(*loaded);
    require(dialog.paperRestorationCB->isChecked()&&!dialog.paperInteriorCB->isChecked()&&dialog.paperMarginCombo->currentIndex()==2&&dialog.paperToleranceSpin->value()==27,"Profile controls did not reload");
    dialog.colorModeSelector->setCurrentIndex(dialog.colorModeSelector->findData(output::BLACK_AND_WHITE));
    require(!dialog.paperRestorationGroup->isEnabled(),"Conversion controls active in B&W");
    dialog.colorModeSelector->setCurrentIndex(dialog.colorModeSelector->findData(output::PAPER_GRAYSCALE));
    require(dialog.paperRestorationCB->isChecked()&&dialog.paperToleranceSpin->value()==27,"Mode switch reset conversion settings");
    DefaultParamsProvider::getInstance().setParams(std::move(loaded),"conversion-test");
    const auto inherited=output::Utils::buildDefaultParams();
    require(inherited.colorParams().colorCommonOptions().paperRestoration()==expected,"New output parameters did not inherit conversion defaults");
    QDomDocument doc;auto xml=params->toXml(doc,"default-params");
    auto nodes=xml.elementsByTagName("paper-restoration");
    require(nodes.size()==1,"Unexpected profile conversion node count");
    auto node=nodes.at(0);node.parentNode().removeChild(node);
    DefaultParams oldProfile(xml);
    require(!oldProfile.getOutputParams().getColorParams().colorCommonOptions().paperRestoration().enabled,"Old profile unexpectedly enables conversion");
    dialog.colorModeSelector->setCurrentIndex(dialog.colorModeSelector->findData(output::PAPER_GRAYSCALE));
    dialog.commitChanges();
    DefaultParamsProfileManager savedProfiles(storage.path());
    auto committed=savedProfiles.readProfile(DefaultParamsProvider::getInstance().getProfileName());
    require(committed&&committed->getOutputParams().getColorParams().colorCommonOptions().paperTexture()==texture,"OK did not persist edited builtin background settings");
    DefaultParamsDialog reopened(nullptr,storage.path());
    require(reopened.m_textureWidget->options()==texture,"Reopened defaults lost backgrounds");
    const QString snapshot=qEnvironmentVariable("STA_DEFAULTS_SNAPSHOT");
    if(!snapshot.isEmpty()) {
      for(auto* tabs:dialog.findChildren<QTabWidget*>()) {
        for(int i=0;i<tabs->count();++i)if(tabs->tabText(i).contains("Output"))tabs->setCurrentIndex(i);
      }
      dialog.resize(770,790);dialog.show();app.processEvents();dialog.grab().save(snapshot);
      QMenu menu;
      auto* first=menu.addAction("New project...");menu.addAction("Open project...");menu.addAction("Save project");
      auto* checked=menu.addAction("Example checked option");checked->setCheckable(true);checked->setChecked(true);
      menu.addSeparator();menu.addAction("Exit");menu.ensurePolished();menu.resize(menu.sizeHint());
      menu.grab().save(snapshot+"-menu.png");
      std::cout<<"Menu row height (logical pixels): "<<menu.actionGeometry(first).height()<<'\n';
      require(dialog.thresholdOptions->height()<300,"Threshold stretches after resize");
      dialog.resize(1250,1000);app.processEvents();
      require(dialog.thresholdOptions->height()<300,"Threshold stretches in a larger dialog");
    }
  }
};
int main(int argc,char** argv) {
  Application app(argc,argv);
  QTemporaryDir settings;
  QCoreApplication::setOrganizationName("STA-Test");QCoreApplication::setApplicationName("restoration-defaults-check");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings.path());
  int font=QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
  if(font>=0)app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(),9));
  if(qEnvironmentVariableIsSet("STA_DEFAULTS_DARK")) ColorSchemeManager::instance().setColorScheme(DarkColorScheme());
  try {DefaultParamsRestorationChecks::run(app);std::cout<<"Default controls, profile save/reload, old profiles and new-page inheritance passed\n";return 0;}
  catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
