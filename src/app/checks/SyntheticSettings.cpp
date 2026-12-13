// SPDX-License-Identifier: GPL-3.0-or-later
// Stored settings of the generated projects. Every value is written through STA's own settings classes, by
// opening the project in a window and saving it, so no XML written here can go stale.
#include "SyntheticSettings.h"
#include <PropertySet.h>
#include <SerializableSpline.h>
#include <Zone.h>
#include <ZoneSet.h>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPainterPath>
#include <chrono>
#include <memory>
#include <random>
#include <stdexcept>
#include "DefaultParams.h"
#include "DefaultParamsProvider.h"
#include "ImageLoader.h"
#include "MainWindow.h"
#include "MainWindowTestAccess.h"
#include "ScenarioHarness.h"
#include "StageSequence.h"
#include "filters/deskew/Filter.h"
#include "filters/deskew/Params.h"
#include "filters/deskew/Settings.h"
#include "filters/output/FillColorProperty.h"
#include "filters/output/Filter.h"
#include "filters/output/Settings.h"

using namespace std::chrono_literals;
using Access = MainWindow::TestAccess;

namespace {

constexpr int kMarginsStage = 5;
constexpr int kOutputStage = 6;
constexpr int kDeskewStage = 3;
constexpr int kFixOrientationStage = 1;
constexpr int kTextureSize = 256;

void setDefaultOutput(const DefaultOutput& defaults) {
  auto params = std::make_unique<DefaultParams>(DefaultParamsProvider::getInstance().getParams());
  DefaultParams::OutputParams outputParams = params->getOutputParams();
  output::ColorParams colorParams = outputParams.getColorParams();
  colorParams.setColorMode(defaults.colorMode);
  output::ColorCommonOptions common = colorParams.colorCommonOptions();
  output::PaperRestorationOptions paper = common.paperRestoration();
  paper.enabled = defaults.paperRestoration && defaults.colorMode == output::PAPER_GRAYSCALE;
  common.setPaperRestoration(paper);
  output::PaperTextureOptions texture = common.paperTexture();
  texture.enabled = !defaults.backgroundTexture.isEmpty();
  texture.first = defaults.backgroundTexture;
  common.setPaperTexture(texture);
  colorParams.setColorCommonOptions(common);
  outputParams.setColorParams(colorParams);
  outputParams.setDpi(Dpi(300, 300));
  params->setOutputParams(outputParams);
  DefaultParamsProvider::getInstance().setParams(std::move(params),
                                                 DefaultParamsProvider::getInstance().getProfileName());
}

void editProject(const QString& projectFile, const std::function<void(MainWindow&)>& edit) {
  MainWindow window;
  window.show();
  window.openProject(projectFile);
  scenario::waitUntil([&] { return Access::isProjectLoaded(window); }, 30s, "the generated project to open");
  scenario::waitForIdle(window, 60s, "the generated project to open");
  edit(window);
  if (!Access::save(window, projectFile))
    throw std::runtime_error("could not save the generated project");
  Access::closeWithoutSaving(window);
  scenario::settle();
}

// A batch starts by storing the default settings of every stage for every page; that is all this does.
void storeDefaultSettings(MainWindow& window) {
  auto& stages = *Access::session(window).stages();
  for (const PageInfo& page : window.allPages()) {
    for (int stage = 0; stage < stages.count(); ++stage)
      stages.filterAt(stage)->loadDefaultSettings(page);
  }
}

// A paper-like texture: a warm gray with fine noise, the same on every run.
void writeTexture(const QString& path) {
  std::mt19937 random(7);
  QImage texture(kTextureSize, kTextureSize, QImage::Format_RGB32);
  for (int y = 0; y < kTextureSize; ++y) {
    for (int x = 0; x < kTextureSize; ++x) {
      const int noise = int(random() % 24);
      texture.setPixel(x, y, qRgb(222 + noise / 2, 214 + noise / 2, 196 + noise / 2));
    }
  }
  texture.setDotsPerMeterX(11811);
  texture.setDotsPerMeterY(11811);
  if (!texture.save(path))
    throw std::runtime_error("could not write the background texture");
}

ZoneSet fillZone(const QPolygonF& polygon, const QPolygonF& textureSource = QPolygonF()) {
  PropertySet properties;
  auto fill = properties.locateOrCreate<output::FillColorProperty>();
  fill->setColor(Qt::white);
  if (!textureSource.isEmpty())
    fill->setTextureSource(textureSource);
  ZoneSet zones;
  zones.add(Zone(SerializableSpline(polygon), properties));
  return zones;
}

QPolygonF rectangle(const double left, const double top, const double right, const double bottom) {
  // Four corners without the closing point: a texture source must have exactly four.
  return QPolygonF({QPointF(left, top), QPointF(right, top), QPointF(right, bottom), QPointF(left, bottom)});
}

void storeFillZones(MainWindow& window, const QString& pageName, const ZoneSet& zones) {
  const PageInfo page = scenario::pageNamed(window, pageName);
  Access::session(window).stages()->outputFilter()->settings()->setFillZones(page.id(), zones);
}

// Everything around a rectangular hole is filled. The outer ring reaches far beyond the page, so only the hole's
// corners lie on the page, as with a zone that follows the page outline. The hole runs the other way round than
// the outer ring, so that a point in it has winding number zero, which is how the editor decides what a zone
// covers (a path subtracted with QPainterPath keeps both rings in one direction).
ZoneSet everythingOutsideHole(const QRectF& hole) {
  constexpr double kFar = 2000;
  const QPointF outerStart(-kFar, -kFar);
  QPolygonF ring;
  ring << outerStart << QPointF(kFar, -kFar) << QPointF(kFar, kFar) << QPointF(-kFar, kFar) << outerStart;
  ring << hole.topLeft() << hole.bottomLeft() << hole.bottomRight() << hole.topRight() << hole.topLeft();
  ring << outerStart;
  return fillZone(ring);
}

// Zone coordinates are those of the deskewed page, which equal the scan's for a page that is not rotated.
// The content box follows the bars, and a mark outside it is cut away, so the specks sit inside the block of bars:
// on page-002 the bars of rows 2, 6 and 10 end at 310 px while the block reaches 339 px, which leaves a free
// stretch at 315-339 px beside the middle of each of those rows (bars are 38 px apart, 70 px from the top).
constexpr double kHoleLeft = 318;
constexpr double kHoleTop = 140;
constexpr double kHoleRight = 336;
constexpr double kHoleBottom = 320;

SyntheticProjectOptions spotPages() {
  SyntheticProjectOptions options = numberedProject(4);
  // Two specks in the hole (beside rows 2 and 6) and one outside it (beside row 10), all within 150 px of a corner.
  options.pages[2].specks = {QPoint(325, 153), QPoint(325, 305), QPoint(325, 457)};
  return options;
}

// The page does not lean: a rotation would turn the specks away from the zone's corners.
void storeUprightPage(MainWindow& window, const QString& pageName) {
  const PageInfo page = scenario::pageNamed(window, pageName);
  auto deskew = Access::session(window).stages()->deskewFilter();
  const std::unique_ptr<deskew::Params> stored = deskew->pageParams(page.id());
  if (!stored)
    throw std::runtime_error("no deskew settings stored for " + pageName.toStdString());
  deskew->settings()->setPageParams(page.id(),
                                    deskew::Params(0.0, 0.0, stored->dependencies(), MODE_MANUAL, MODE_MANUAL));
}

SyntheticRun spotNearZoneRun(const QString& folder, const QStringList& extra) {
  const QString projectFile = writeSyntheticProject(folder, spotPages());
  SyntheticRun run;
  run.arguments << projectFile << (extra.isEmpty() ? QStringList{"page-002"} : extra);
  // Without paper restoration, which cleans marks near the edge of the page before the check can click them.
  DefaultOutput output;
  output.colorMode = output::COLOR_GRAYSCALE;
  run.preparation = standardPreparation(projectFile, output, kDeskewStage);
  run.preparation.push_back(projectEditStep(projectFile, [](MainWindow& window) {
    storeUprightPage(window, "page-002");
    storeFillZones(window, "page-002",
                   everythingOutsideHole(QRectF(QPointF(kHoleLeft, kHoleTop), QPointF(kHoleRight, kHoleBottom))));
    processThrough(window, kMarginsStage);
  }));
  return run;
}

// One white fill zone on the page after page-037, which the preview check turns to.
SyntheticRun previewRun(const QString& folder, const QStringList&) {
  const QString projectFile = writeSyntheticProject(folder, numberedProject(40));
  SyntheticRun run;
  run.arguments << projectFile;
  run.preparation = standardPreparation(projectFile, DefaultOutput(), kMarginsStage);
  run.preparation.push_back(projectEditStep(projectFile, [](MainWindow& window) {
    storeFillZones(window, "page-038", fillZone(rectangle(100, 100, 260, 160)));
  }));
  return run;
}

// A texture fill on page-027: a zone over some of the bars that is filled from a clean piece of paper. Texture
// fills need the color or grayscale mode without paper conversion.
SyntheticRun fillExportRun(const QString& folder, const QStringList& extra) {
  const QString projectFile = writeSyntheticProject(folder, numberedProject(40));
  SyntheticRun run;
  run.arguments << projectFile << (extra.isEmpty() ? QStringList{"page-027"} : extra);
  DefaultOutput output;
  output.colorMode = output::COLOR_GRAYSCALE;
  run.preparation = standardPreparation(projectFile, output, kMarginsStage);
  run.preparation.push_back(projectEditStep(projectFile, [](MainWindow& window) {
    storeFillZones(window, "page-027", fillZone(rectangle(130, 90, 330, 240), rectangle(348, 300, 396, 400)));
  }));
  return run;
}

// A white fill zone on one page of a project whose pages have a replaced paper background.
SyntheticRun fillBackgroundRun(const QString& folder, const QStringList&) {
  const QString projectFile = writeSyntheticProject(folder, plainProject(8));
  const QString texture = folder + "/paper.png";
  writeTexture(texture);
  DefaultOutput output;
  output.backgroundTexture = texture;
  SyntheticRun run;
  run.arguments << projectFile;
  run.preparation = standardPreparation(projectFile, output, kMarginsStage);
  run.preparation.push_back(projectEditStep(projectFile, [](MainWindow& window) {
    storeFillZones(window, "sheet-03", fillZone(rectangle(130, 90, 330, 240)));
  }));
  return run;
}

// Pages 37 and 38 lean, so the automatic oblique finds a nonzero angle on them.
SyntheticRun geometryRun(const QString& folder, const QStringList&) {
  constexpr double kLeanDegrees = 1.5;
  SyntheticProjectOptions options = numberedProject(40);
  options.pages[37].shearDegrees = kLeanDegrees;
  options.pages[38].shearDegrees = kLeanDegrees;
  const QString projectFile = writeSyntheticProject(folder, options);
  SyntheticRun run;
  run.arguments << projectFile;
  run.preparation = standardPreparation(projectFile, DefaultOutput(), kMarginsStage);
  return run;
}

void storeObliqueAngle(MainWindow& window, const QString& pageName, const double angle) {
  const PageInfo page = scenario::pageNamed(window, pageName);
  auto deskew = Access::session(window).stages()->deskewFilter();
  const std::unique_ptr<deskew::Params> stored = deskew->pageParams(page.id());
  if (!stored)
    throw std::runtime_error("no deskew settings stored for " + pageName.toStdString());
  deskew->settings()->setPageParams(
      page.id(), deskew::Params(stored->deskewAngle(), angle, stored->dependencies(), stored->mode(), MODE_AUTO));
}

// An automatic oblique that is stored must be used as it is when the page is visited again.
SyntheticRun obliqueKeptRun(const QString& folder, const QStringList&) {
  const QString projectFile = writeSyntheticProject(folder, numberedProject(40));
  SyntheticRun run;
  run.arguments << projectFile;
  run.preparation = standardPreparation(projectFile, DefaultOutput(), kDeskewStage);
  run.preparation.push_back(projectEditStep(projectFile, [](MainWindow& window) {
    storeObliqueAngle(window, "page-037", 0.37);
    storeObliqueAngle(window, "page-038", 0.41);
  }));
  return run;
}

// The project of an older STA: it has no begun date, which the Project info window reports as estimated.
void removeBeginDate(const QString& projectFile) {
  QFile file(projectFile);
  QDomDocument document;
  if (!file.open(QIODevice::ReadOnly) || !document.setContent(&file))
    throw std::runtime_error("could not read the generated project");
  file.close();
  document.documentElement().removeAttribute("created");
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || file.write(document.toByteArray()) < 0)
    throw std::runtime_error("could not rewrite the generated project");
}

// 126 pages in the color to grayscale mode with background replacement, processed through Fix Orientation.
SyntheticRun projectInfoRun(const QString& folder, const QStringList&) {
  constexpr int kBookPages = 126;
  const QString projectFile = writeSyntheticProject(folder, numberedProject(kBookPages, 3));
  const QString texture = folder + "/paper.png";
  writeTexture(texture);
  DefaultOutput output;
  output.backgroundTexture = texture;
  SyntheticRun run;
  run.arguments << projectFile;
  run.preparation = standardPreparation(projectFile, output, kFixOrientationStage);
  run.preparation.push_back([projectFile] { removeBeginDate(projectFile); });
  return run;
}

// The finished book: 126 pages, page-003 to page-128, in trs.ScanTailor. Needs WinRAR for the CBR part.
SyntheticRun comicRun(const QString& folder, const QStringList&) {
  constexpr int kBookPages = 126;
  const QString rar = "C:/Program Files/WinRAR/Rar.exe";
  SyntheticRun run;
  if (!QFileInfo::exists(rar)) {
    run.skipReason = "the comic book check needs WinRAR (" + rar + ")";
    return run;
  }
  const QString projectFile = writeSyntheticProject(folder, numberedProject(kBookPages, 3));
  run.arguments << projectFile;
  run.preparation = standardPreparation(projectFile, DefaultOutput(), 0);
  return run;
}

}  // namespace

SyntheticStep defaultOutputStep(const DefaultOutput& output) {
  return [output] { setDefaultOutput(output); };
}

SyntheticStep projectEditStep(const QString& projectFile, const std::function<void(MainWindow&)>& edit) {
  return [projectFile, edit] { editProject(projectFile, edit); };
}

void processThrough(MainWindow& window, const int stage) {
  Access::switchStage(window, stage);
  scenario::waitForIdle(window, 60s, "the first stage of the generated project");
  Access::startBatch(window);
  scenario::waitForBatchEnd(window, 300s, "the batch that prepares the generated project");
}

std::vector<SyntheticStep> standardPreparation(const QString& projectFile,
                                               const DefaultOutput& output,
                                               const int stage) {
  std::vector<SyntheticStep> steps;
  steps.push_back(defaultOutputStep(output));
  steps.push_back(projectEditStep(projectFile, [stage, output](MainWindow& window) {
    // The backgrounds belong to the project, not to a page: pages only say whether they use them.
    if (!output.backgroundTexture.isEmpty()) {
      output::PaperTextureOptions backgrounds;
      backgrounds.first = output.backgroundTexture;
      Access::session(window).stages()->outputFilter()->settings()->setProjectBackgrounds(backgrounds);
    }
    if (stage > 0)
      processThrough(window, stage);
    else
      storeDefaultSettings(window);
  }));
  return steps;
}

void addStoredSettingsRecipes(std::map<QString, SyntheticRecipe>& recipes) {
  recipes["--spot-near-zone-project"] = spotNearZoneRun;
  recipes["--preview-project"] = previewRun;
  recipes["--fill-export-project"] = fillExportRun;
  recipes["--fill-background-project"] = fillBackgroundRun;
  recipes["--geometry-project"] = geometryRun;
  recipes["--oblique-kept-project"] = obliqueKeptRun;
  recipes["--project-info-project"] = projectInfoRun;
  recipes["--comic-project"] = comicRun;
}
