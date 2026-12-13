// SPDX-License-Identifier: GPL-3.0-or-later
// Checks the plan Task::process builds before it renders: the page's files, the cache decisions and paths,
// the helpers that write cache and export files. The render itself needs real pages and is not covered here.
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QTemporaryDir>
#include <iostream>
#include <memory>
#include <stdexcept>

#include "FileNameDisambiguator.h"
#include "FillColorProperty.h"
#include "FilterData.h"
#include "OutputFileNameGenerator.h"
#include "OutputFileWrites.h"
#include "PictureLayerProperty.h"
#include "ProcessPlan.h"
#include "Settings.h"
#include "Utils.h"
#include "filters/output/render/FillEditingCache.h"
#include "filters/output/restoration/TextureFill.h"

using namespace output;

namespace {
void require(bool condition, const char* why) {
  if (!condition) {
    throw std::runtime_error(why);
  }
}

void writeFile(const QString& path, const QByteArray& bytes) {
  QFile file(path);
  require(file.open(QIODevice::WriteOnly | QIODevice::Truncate), "cannot write fixture file");
  file.write(bytes);
}

QImage scanImage() {
  QImage image(300, 400, QImage::Format_Grayscale8);
  image.fill(255);
  image.setDotsPerMeterX(11811);
  image.setDotsPerMeterY(11811);
  return image;
}

Params paperGrayscaleParams() {
  Params params;
  ColorParams color = params.colorParams();
  color.setColorMode(PAPER_GRAYSCALE);
  ColorCommonOptions common = color.colorCommonOptions();
  PaperRestorationOptions paper = common.paperRestoration();
  paper.enabled = true;
  common.setPaperRestoration(paper);
  color.setColorCommonOptions(common);
  params.setColorParams(color);
  return params;
}

Params withColorMode(Params params, ColorMode mode) {
  ColorParams color = params.colorParams();
  color.setColorMode(mode);
  params.setColorParams(color);
  return params;
}

Params withTone(Params params, int tone, int whitePoint) {
  ColorParams color = params.colorParams();
  ColorCommonOptions common = color.colorCommonOptions();
  PaperRestorationOptions paper = common.paperRestoration();
  paper.tone = tone;
  paper.whitePoint = whitePoint;
  common.setPaperRestoration(paper);
  color.setColorCommonOptions(common);
  params.setColorParams(color);
  return params;
}

Params withPaperTexture(Params params) {
  ColorParams color = params.colorParams();
  ColorCommonOptions common = color.colorCommonOptions();
  PaperTextureOptions texture;
  texture.enabled = true;
  common.setPaperTexture(texture);
  color.setColorCommonOptions(common);
  params.setColorParams(color);
  return params;
}

ZoneSet fillZones(const QColor& color, bool texture) {
  PropertySet props;
  auto fill = props.locateOrCreate<FillColorProperty>();
  fill->setColor(color);
  fill->setTextureEnabled(texture);
  ZoneSet zones;
  zones.add(Zone(SerializableSpline(QPolygonF(QRectF(20, 20, 40, 40))), props));
  return zones;
}

ZoneSet pictureZones() {
  PropertySet props;
  props.locateOrCreate<PictureLayerProperty>()->setLayer(PictureLayerProperty::ZONEPAINTER2);
  ZoneSet zones;
  zones.add(Zone(SerializableSpline(QPolygonF(QRectF(10, 10, 50, 50))), props));
  return zones;
}

// One page in a temporary folder, with the settings the task reads.
class Scene {
 public:
  Scene()
      : m_dir(),
        m_page(ImageId(m_dir.filePath("scan.tif"))),
        m_names(std::make_shared<FileNameDisambiguator>(), m_dir.filePath("out"), Qt::LeftToRight),
        m_data(scanImage()),
        m_content(QRectF(0, 0, 300, 400)) {
    require(m_dir.isValid(), "cannot create temporary directory");
    writeFile(m_dir.filePath("scan.tif"), "source");
  }

  Settings& settings() { return m_settings; }
  const PageId& page() const { return m_page; }
  const OutputFileNameGenerator& names() const { return m_names; }
  QString outputPath() const { return m_names.filePathFor(m_page); }
  QString folder() const { return m_dir.path(); }

  ProcessPlan plan(const Params& params, const TaskMode& mode = TaskMode()) {
    m_settings.setParams(m_page, params);
    return buildProcessPlan(m_settings, m_page, m_names, mode, m_settings.getParams(m_page), m_data, m_content);
  }

 private:
  QTemporaryDir m_dir;
  Settings m_settings;
  PageId m_page;
  OutputFileNameGenerator m_names;
  FilterData m_data;
  QPolygonF m_content;
};

TaskMode visit(ImageViewTab tab, bool debug = false) {
  TaskMode mode;
  mode.batch = false;
  mode.lastTab = tab;
  mode.debug = debug;
  return mode;
}

TaskMode batchMode() {
  TaskMode mode;
  mode.batch = true;
  return mode;
}

void checkPagePaths() {
  const OutputPagePaths paths = OutputPagePaths::forPage("/in/scan.tif", "/out/0001.tif", "/out");
  require(paths.source == "/in/scan.tif" && paths.output == "/out/0001.tif", "source and output are kept");
  require(paths.foreground == "/out/foreground/0001.tif", "foreground file");
  require(paths.background == "/out/background/0001.tif", "background file");
  require(paths.originalBackground == "/out/original_background/0001.tif", "original background file");
  require(paths.automask == "/out/cache/automask/0001.tif", "automask file");
  require(paths.speckles == "/out/cache/speckles/0001.tif", "speckles file");
  require(paths.specklesDir == "/out/cache/speckles" && paths.automaskDir == "/out/cache/automask", "mask folders");
}

void checkReusableBases() {
  Scene scene;
  scene.settings().setFillZones(scene.page(), fillZones(Qt::red, false));
  const Params gray = paperGrayscaleParams();
  const ProcessPlan plain = scene.plan(gray);
  require(plain.reusableSolidBase && plain.reusablePaperBase, "solid fills on Color to grayscale reuse the bases");
  require(plain.toneEligible, "the tone preview is eligible without a texture");
  require(!plain.mode.debug && !plain.mode.batch, "mode is kept");

  const ProcessPlan debugging = scene.plan(gray, visit(TAB_OUTPUT, true));
  require(!debugging.reusableSolidBase && !debugging.reusablePaperBase && !debugging.toneEligible,
          "debug images turn every reuse off");

  Params dewarped = gray;
  dewarped.setDewarpingOptions(DewarpingOptions(AUTO));
  const ProcessPlan dewarping = scene.plan(dewarped);
  require(!dewarping.reusableSolidBase && !dewarping.reusablePaperBase && !dewarping.toneEligible,
          "dewarping turns every reuse off");

  const ProcessPlan textured = scene.plan(withPaperTexture(gray));
  require(!textured.reusableSolidBase && textured.reusablePaperBase, "a paper texture keeps only the paper base");

  scene.settings().setFillZones(scene.page(), fillZones(Qt::red, true));
  const ProcessPlan textureFill = scene.plan(gray);
  require(!textureFill.reusableSolidBase && !textureFill.reusablePaperBase && !textureFill.toneEligible,
          "texture fill zones turn every reuse off");
}

void checkEditorImages() {
  Scene scene;
  Params mixed = withColorMode(paperGrayscaleParams(), MIXED);
  mixed.setDespeckleLevel(1.0);
  require(scene.plan(mixed, visit(TAB_PICTURE_ZONES)).needPictureEditor, "picture zones visit needs the automask");
  require(!scene.plan(mixed, visit(TAB_OUTPUT)).needPictureEditor, "other tabs do not");
  require(!scene.plan(mixed, batchMode()).needPictureEditor, "batch never does");
  require(scene.plan(mixed, visit(TAB_DESPECKLING)).needSpecklesImage, "despeckling visit needs the speckles");
  require(!scene.plan(mixed, visit(TAB_OUTPUT)).needSpecklesImage, "other tabs do not need the speckles");
  mixed.setDespeckleLevel(0.0);
  require(!scene.plan(mixed, visit(TAB_DESPECKLING)).needSpecklesImage, "no despeckle level, no speckles");
  const Params gray = paperGrayscaleParams();
  require(!scene.plan(gray, visit(TAB_PICTURE_ZONES)).needPictureEditor, "only mixed output has an automask");
}

void checkFreshnessAndSideEffects() {
  Scene scene;
  const Params params = paperGrayscaleParams();
  require(scene.plan(params).freshness.reason == OutputStaleReason::NoStoredParams, "nothing stored");

  // Stored with other picture shape options: building the plan resets the automatic picture zones flag.
  Params stored = params;
  PictureShapeOptions shape = stored.pictureShapeOptions();
  shape.setSensitivity(shape.getSensitivity() + 10);
  stored.setPictureShapeOptions(shape);
  const ProcessPlan storedPlan = scene.plan(stored);
  const OutputFileParams none;
  scene.settings().setOutputParams(scene.page(), OutputParams(storedPlan.imageParams, none, none, none, none, none,
                                                              none, none, ZoneSet(), ZoneSet()));
  OutputProcessingParams processing = scene.settings().getOutputProcessingParams(scene.page());
  processing.setAutoZonesFound(true);
  scene.settings().setOutputProcessingParams(scene.page(), processing);
  require(scene.settings().getOutputProcessingParams(scene.page()).isAutoZonesFound(), "fixture flag is set");

  const ProcessPlan plan = scene.plan(params);
  require(!scene.settings().getOutputProcessingParams(scene.page()).isAutoZonesFound(),
          "other picture shape options reset the automatic zones");
  require(plan.freshness.reason != OutputStaleReason::None, "the stored output is not current");
}

void checkPlanIdentity() {
  Scene scene;
  scene.settings().setFillZones(scene.page(), fillZones(Qt::red, true));
  const ProcessPlan plan = scene.plan(paperGrayscaleParams());
  QDomDocument doc;
  const QString signature = plan.imageParams.toXml(doc, "output").attribute("textureSignature");
  require(signature.endsWith(textureFillCacheSignature(plan.fillZones))
              && !textureFillCacheSignature(plan.fillZones).isEmpty(),
          "the texture signature ends with the fill texture signature");
  const QString expectedPrefix
      = QString::fromLatin1(QCryptographicHash::hash(scene.outputPath().toUtf8(), QCryptographicHash::Sha256).toHex());
  require(plan.fillCachePrefix == expectedPrefix, "fill cache prefix is the SHA-256 of the output path");
  require(plan.paths.output == scene.outputPath(), "output path");
  require(plan.exportedFiles.source.absoluteFilePath() == QFileInfo(scene.folder() + "/scan.tif").absoluteFilePath(),
          "source file info");
}

void checkCachePaths() {
  Scene scene;
  const Params gray = paperGrayscaleParams();
  const ProcessPlan solid = scene.plan(gray);
  const ProcessPlan debugging = scene.plan(gray, visit(TAB_OUTPUT, true));
  const Params current = scene.settings().getParams(scene.page());
  const QString prefix = solid.fillCachePrefix + "-";

  const QString solidPath = fillEditingBasePath(solid, current);
  const QString editPath = fillEditingBasePath(debugging, current);
  const QString paperPath = paperBaseCachePath(debugging, current);
  const QString tonePath = neutralToneCachePath(solid, current);
  require(solidPath.contains("/cache/paper-base/"), "solid base is kept with the paper bases");
  require(editPath.contains("/cache/fill-edit/"), "other editing bases go to fill-edit");
  require(paperPath.contains("/cache/paper-base/"), "paper base path");
  require(tonePath.contains("/cache/tone-base-v2/"), "tone base path");
  for (const QString& path : {solidPath, editPath, paperPath, tonePath}) {
    require(QFileInfo(path).fileName().startsWith(prefix), "cache names start with the prefix of the page");
    require(path.endsWith(".tif"), "cache files are TIFF");
  }
}

void checkNeutralToneIdentity() {
  Scene scene;
  scene.settings().setFillZones(scene.page(), fillZones(Qt::red, false));
  const Params gray = paperGrayscaleParams();
  const ProcessPlan base = scene.plan(gray);
  const QString expected = neutralToneCachePath(base, scene.settings().getParams(scene.page()));

  const ProcessPlan toned = scene.plan(withTone(gray, 3, 240));
  require(neutralToneCachePath(toned, scene.settings().getParams(scene.page())) == expected,
          "tone and white point do not change the neutral base");
  const ProcessPlan textured = scene.plan(withPaperTexture(gray));
  require(neutralToneCachePath(textured, scene.settings().getParams(scene.page())) == expected,
          "the paper texture does not change the neutral base");

  scene.settings().setFillZones(scene.page(), fillZones(Qt::blue, false));
  const ProcessPlan refilled = scene.plan(gray);
  require(neutralToneCachePath(refilled, scene.settings().getParams(scene.page())) == expected,
          "fill zones do not change the neutral base");

  scene.settings().setPictureZones(scene.page(), pictureZones());
  const ProcessPlan pictured = scene.plan(gray);
  require(neutralToneCachePath(pictured, scene.settings().getParams(scene.page())) != expected,
          "picture zones change the neutral base");
}

void checkRenderRoutes() {
  Scene scene;
  ProcessPlan plan = scene.plan(paperGrayscaleParams());
  for (bool tone : {false, true}) {
    for (bool paper : {false, true}) {
      for (bool haveBase : {false, true}) {
        plan.toneEligible = tone;
        plan.reusablePaperBase = paper;
        RenderRoute expected = RenderRoute::Full;
        if (tone && haveBase) {
          expected = RenderRoute::FromToneBase;
        } else if (paper) {
          expected = RenderRoute::FromPaperBase;
        }
        require(chooseRenderRoute(plan, haveBase) == expected, "render route");
      }
    }
  }
}

void checkDecisions() {
  Scene scene;
  ProcessPlan plan = scene.plan(paperGrayscaleParams());
  for (bool tone : {false, true}) {
    for (bool needReprocess : {false, true}) {
      for (bool batch : {false, true}) {
        for (ImageViewTab tab : {TAB_OUTPUT, TAB_FILL_ZONES}) {
          plan.toneEligible = tone;
          plan.mode.batch = batch;
          plan.mode.lastTab = tab;
          const bool expected = tone && (needReprocess || (!batch && tab == TAB_OUTPUT));
          require(shouldLoadNeutralToneBase(plan, needReprocess) == expected, "tone base load decision");
        }
      }
    }
  }
  for (bool solid : {false, true}) {
    for (bool haveBase : {false, true}) {
      for (bool batch : {false, true}) {
        for (ImageViewTab tab : {TAB_OUTPUT, TAB_FILL_ZONES}) {
          plan.reusableSolidBase = solid;
          plan.mode.batch = batch;
          plan.mode.lastTab = tab;
          const bool expected = solid && haveBase && !batch && tab == TAB_FILL_ZONES;
          require(mayReuseSolidFillPreview(plan, haveBase) == expected, "solid preview decision");
        }
      }
    }
  }
  const ZoneSet noFills;
  const ZoneSet someFills = fillZones(Qt::red, false);
  for (bool captured : {false, true}) {
    for (bool solid : {false, true}) {
      for (bool batch : {false, true}) {
        for (ImageViewTab tab : {TAB_OUTPUT, TAB_FILL_ZONES}) {
          for (bool withFills : {false, true}) {
            plan.reusableSolidBase = solid;
            plan.mode.batch = batch;
            plan.mode.lastTab = tab;
            plan.fillZones = withFills ? someFills : noFills;
            const bool expected = captured || solid || (!batch && tab == TAB_FILL_ZONES && withFills);
            require(needsFillZoneBase(plan, captured) == expected, "fill zone base decision");
          }
        }
      }
    }
  }
}

void checkExportTargets() {
  Scene scene;
  Params mixed = withColorMode(paperGrayscaleParams(), MIXED);
  mixed.setDespeckleLevel(1.0);
  ExportTargets targets = exportTargets(scene.plan(mixed));
  require(targets.automask && targets.speckles, "mixed output with despeckling writes both masks");
  mixed.setDespeckleLevel(0.0);
  targets = exportTargets(scene.plan(mixed));
  require(targets.automask && !targets.speckles, "mixed output without despeckling writes the automask only");
  targets = exportTargets(scene.plan(paperGrayscaleParams()));
  require(!targets.automask && !targets.speckles, "Color to grayscale writes no masks");
}

void checkExportWrites(const QString& folder) {
  QImage image(32, 32, QImage::Format_Grayscale8);
  image.fill(128);
  ExportWrites writes;
  require(writes.writeTiff(folder + "/ok.tif", image) && QFile::exists(folder + "/ok.tif"), "a write succeeds");
  require(writes.unwrittenFiles.isEmpty() && !writes.invalidateParams, "a good write records nothing");
  require(!writes.writeTiff(folder + "/missing/failed.tif", image), "a write into a missing folder fails");
  require(writes.unwrittenFiles == QStringList{folder + "/missing/failed.tif"}, "the failed file is recorded");
  require(!writes.writeTiff(folder + "/null.tif", QImage()), "a null image is not written");
  require(writes.unwrittenFiles.size() == 1, "a null image is not recorded");
}

void checkCacheFiles(const QString& folder) {
  const QDir dir(folder);
  QImage image(32, 32, QImage::Format_Grayscale8);
  image.fill(64);
  const QString keptPath = dir.filePath("pageA-new.tif");
  const QString oldPath = dir.filePath("pageA-old.tif");
  const QString otherPath = dir.filePath("pageB-old.tif");
  require(writeCacheImage(oldPath, image) && writeCacheImage(keptPath, image) && writeCacheImage(otherPath, image),
          "cache images are written");
  require(QFile::exists(oldPath + ".json") && QFile::exists(keptPath + ".json"), "cache images are stamped");
  require(validateFillEditingCache(keptPath, image.size()), "a written cache image validates");
  require(!writeCacheImage(dir.filePath("no-such-folder/x.tif"), image), "a cache write into a missing folder fails");

  removeOtherCacheVersions(dir, "pageA", keptPath);
  require(!QFile::exists(oldPath) && !QFile::exists(oldPath + ".json"), "the old version and its stamp are removed");
  require(QFile::exists(keptPath) && QFile::exists(keptPath + ".json"), "the kept version stays");
  require(QFile::exists(otherPath) && QFile::exists(otherPath + ".json"), "another page's cache stays");
  require(validateFillEditingCache(keptPath, image.size()), "the kept version still validates");
}

void run() {
  checkPagePaths();
  checkReusableBases();
  checkEditorImages();
  checkFreshnessAndSideEffects();
  checkPlanIdentity();
  checkCachePaths();
  checkNeutralToneIdentity();
  checkRenderRoutes();
  checkDecisions();
  checkExportTargets();
  QTemporaryDir files;
  require(files.isValid(), "cannot create temporary directory");
  checkExportWrites(files.path());
  checkCacheFiles(files.path());
}
}  // namespace

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  try {
    run();
  } catch (const std::exception& error) {
    std::cerr << "output_task_checks failed: " << error.what() << std::endl;
    return 1;
  }
  std::cout << "output_task_checks passed" << std::endl;
  return 0;
}
