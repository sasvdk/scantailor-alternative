// SPDX-License-Identifier: GPL-3.0-or-later
#include "Application.h"
#include "DefaultParams.h"
#include "DefaultParamsProvider.h"
#include "ImageSettings.h"
#include "ImageLoader.h"
#include "FilterData.h"
#include "NullTaskStatus.h"
#include "ProjectReader.h"
#include "filters/deskew/Task.h"
#include "filters/deskew/Settings.h"
#include "filters/deskew/Utils.h"
#include "filters/deskew/OptionsWidget.h"
#include <QCheckBox>
#include <QPushButton>
#include <QDoubleSpinBox>
#include <QFontDatabase>
#include <QTemporaryDir>
#include <QSettings>
#include <QPainter>
#include <QFile>
#include <iostream>
#include <stdexcept>
static void require(bool value, const char* message) {
  if (!value)
    throw std::runtime_error(message);
}
static void checkPage(const QImage& image, const QString& name) {
  auto settings = std::make_shared<deskew::Settings>();
  auto images = std::make_shared<ImageSettings>();
  PageId page{ImageId(name)};
  NullTaskStatus status;
  deskew::Task task(nullptr, settings, images, nullptr, page, true, false);
  task.process(status, FilterData(image));
  auto result = settings->getPageParams(page);
  require(result && result->mode() == MODE_AUTO, "Automatic deskew not used");
  require(result->obliqueAngle() == 0. && !result->autoOblique(), "Default automatic deskew introduced shear");
  std::cout << name.toStdString() << ": rotation=" << result->deskewAngle() << ", oblique=" << result->obliqueAngle()
            << " (automatic oblique disabled)\n";
  for (bool contentBased : {true, false}) {
    settings->setAlgoContentBased(contentBased);
    settings->setPageParams(page, deskew::Utils::buildDefaultParams());  // Normal Filter::loadDefaultSettings path.
    task.process(status, FilterData(image));
    result = settings->getPageParams(page);
    require(result && result->obliqueAngle() == 0. && !result->autoOblique(),
            "Initialized page introduced shear with automatic oblique off");
    std::cout << name.toStdString() << ": initialized defaults, " << (contentBased ? "content" : "top-edge")
              << ", oblique=" << result->obliqueAngle() << "\n";
  }
  settings->setAlgoContentBased(true);
  settings->clearPageParams(page);
  settings->setPendingAutoOblique(page, true);
  task.process(status, FilterData(image));
  result = settings->getPageParams(page);
  require(result && result->autoOblique(), "Explicit auto-oblique choice ignored");
  std::cout << name.toStdString() << ": opt-in oblique=" << result->obliqueAngle() << "\n";
  deskew::OptionsWidget panel(settings, PageSelectionAccessor(nullptr));
  panel.preUpdateUI(page);
  deskew::OptionsWidget::UiData ui;
  ui.setMode(MODE_AUTO);
  ui.setObliqueMode(MODE_AUTO);
  ui.setEffectiveObliqueAngle(result->obliqueAngle());
  panel.postUpdateUI(ui);
  require(panel.findChild<QPushButton*>("autoBtn")->isChecked()
              && panel.findChild<QPushButton*>("obliqueAutoBtn")->isChecked(),
          "Rotation and oblique mode buttons exclude each other");
  PageId target{ImageId("uninitialized-target")};
  std::set<PageId> targets{target};
  require(QMetaObject::invokeMethod(&panel, "appliedTo", Qt::DirectConnection, Q_ARG(std::set<PageId>, targets),
                                    Q_ARG(bool, true), Q_ARG(bool, false)),
          "Cannot apply rotation-only settings");
  require(!settings->getPageParams(target)->autoOblique(), "Rotation-only Apply enabled shear on uninitialized page");
  // A narrow sidebar is as narrow as the panel allows: with a font wider than Segoe UI (Linux, macOS) the panel's own
  // minimum is above 220 px, and a narrower width would not be a sidebar the window can show.
  panel.show();
  QApplication::processEvents();
  const int narrowest = panel.minimumSizeHint().width();
  std::cout << "Deskew panel minimum width " << narrowest << " px\n";
  for (int sidebarWidth : {220, 240, 280}) {
    const int width = std::max(sidebarWidth, narrowest);
    panel.setFixedWidth(width);
    panel.resize(width, 520);
    panel.show();
    QApplication::processEvents();
    for (auto* button : panel.findChildren<QAbstractButton*>()) {
      if (!button->isVisibleTo(&panel))
        continue;
      const QPoint pos = button->mapTo(&panel, QPoint(0, 0));
      require(pos.x() >= 0 && pos.x() + button->width() <= width, "Deskew button extends outside narrow sidebar");
      require(
          button->width() >= button->fontMetrics().horizontalAdvance(button->text()) + 10 || button->text().isEmpty(),
          "Deskew button label clipped");
    }
    for (auto* spin : panel.findChildren<QDoubleSpinBox*>()) {
      const QPoint pos = spin->mapTo(&panel, QPoint(0, 0));
      require(pos.x() >= 0 && pos.x() + spin->width() <= width, "Deskew angle control clipped");
    }
  }
  if (!qEnvironmentVariable("STA_DESKEW_UI").isEmpty())
    panel.grab().save(qEnvironmentVariable("STA_DESKEW_UI"));
  require(!panel.findChild<QCheckBox*>("autoObliqueCheckBox"), "Removed auto-oblique checkbox is back");
  auto* obliqueAuto = panel.findChild<QPushButton*>("obliqueAutoBtn");
  auto* obliqueManual = panel.findChild<QPushButton*>("obliqueManualBtn");
  auto* obliqueSpin = panel.findChild<QDoubleSpinBox*>("obliqueSpinBox");
  require(obliqueAuto && obliqueManual && obliqueSpin && obliqueAuto->isChecked(),
          "Oblique buttons hid saved per-page auto-oblique state");
  obliqueManual->click();
  obliqueSpin->setValue(0.0);
  require(obliqueManual->isChecked(), "Oblique Manual would not turn on");
  task.process(status, FilterData(image));
  result = settings->getPageParams(page);
  require(result && result->obliqueAngle() == 0. && !result->autoOblique(), "Oblique Manual at 0 did not stop shear");
  settings->clearPageParams(page);
  settings->setPendingAutoOblique(page, false);
  task.process(status, FilterData(image));
  result = settings->getPageParams(page);
  require(result && result->obliqueAngle() == 0. && !result->autoOblique(),
          "Returning to rotation-only retained automatic shear");
}
int main(int argc, char** argv) {
  Application app(argc, argv);
  QTemporaryDir temporary;
  QCoreApplication::setOrganizationName("STA-Test");
  QCoreApplication::setApplicationName("deskew-upgrade-checks");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temporary.path());
  int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
  if (font >= 0)
    app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(), 9));
  try {
    auto defaults = std::make_unique<DefaultParams>();
    require(!defaults->getDeskewParams().isAutoOblique(), "Auto-oblique default changed");
    DefaultParamsProvider::getInstance().setParams(std::move(defaults), "Default");
    QImage fixture(600, 800, QImage::Format_RGB32);
    fixture.fill(Qt::white);
    fixture.setDotsPerMeterX(11811);
    fixture.setDotsPerMeterY(11811);
    {
      QPainter p(&fixture);
      p.setPen(QPen(Qt::black, 3));
      for (int y = 80; y < 700; y += 24)
        p.drawLine(60, y, 510, y);
      p.fillRect(420, 180, 100, 370, Qt::black);
    }
    checkPage(fixture, "synthetic-page");
    if (argc > 1) {
      auto actual = ImageLoader::load(QString::fromLocal8Bit(argv[1]));
      require(!actual.isNull(), "Cannot load real deskew example");
      checkPage(actual, "page-114.jpg");
    }
    if (argc > 2) {
      QFile file(QString::fromLocal8Bit(argv[2]));
      require(file.open(QIODevice::ReadOnly), "Cannot read migrated project");
      QDomDocument doc;
      require(bool(doc.setContent(&file)), "Invalid migrated XML");
      ProjectReader reader(doc, file.fileName());
      require(reader.success(), "1.2.1 rejected migrated project");
      require(doc.documentElement().attribute("version") == "4", "Incorrect project schema");
      std::cout << "Migrated project accepted; output=" << reader.outputDirectory().toStdString() << "\n";
    }
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
