// SPDX-License-Identifier: GPL-3.0-or-later
// Checks the single "is the stored output still current" decision used by Task and CacheDrivenTask.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QPolygonF>
#include <QTemporaryDir>
#include <iostream>
#include <memory>
#include <stdexcept>

#include "FillColorProperty.h"
#include "ImageTransformation.h"
#include "OutputFreshness.h"
#include "PictureLayerProperty.h"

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

ColorParams colorParams(ColorMode mode, int tone) {
  ColorParams color;
  color.setColorMode(mode);
  ColorCommonOptions common = color.colorCommonOptions();
  PaperRestorationOptions restoration = common.paperRestoration();
  restoration.tone = tone;
  common.setPaperRestoration(restoration);
  color.setColorCommonOptions(common);
  return color;
}

OutputImageParams imageParams(const ColorParams& color, const SplittingOptions& splitting) {
  const QRect rect(0, 0, 300, 400);
  return OutputImageParams(rect.size(), rect, ImageTransformation(QRectF(rect), Dpi(300, 300)), Dpi(300, 300), color,
                           splitting, DewarpingOptions(), dewarping::DistortionModel(), DepthPerception(), 0,
                           PictureShapeOptions(), OutputProcessingParams(), true);
}

ZoneSet pictureZones(PictureLayerProperty::Layer layer) {
  PropertySet props;
  props.locateOrCreate<PictureLayerProperty>()->setLayer(layer);
  ZoneSet zones;
  zones.add(Zone(SerializableSpline(QPolygonF(QRectF(10, 10, 50, 50))), props));
  return zones;
}

ZoneSet fillZones(const QColor& color) {
  PropertySet props;
  props.locateOrCreate<FillColorProperty>()->setColor(color);
  ZoneSet zones;
  zones.add(Zone(SerializableSpline(QPolygonF(QRectF(20, 20, 40, 40))), props));
  return zones;
}

// One page worth of exported files plus the params that were stored when they were written.
class Fixture {
 public:
  explicit Fixture(bool split) : m_split(split), m_dir(), m_files() {
    require(m_dir.isValid(), "cannot create temporary directory");
    SplittingOptions splitting;
    if (split) {
      splitting.setSplitOutput(true);
      splitting.setOriginalBackgroundEnabled(true);
    }
    m_color = colorParams(split ? MIXED : PAPER_GRAYSCALE, 0);
    m_splitting = splitting;
    m_render = RenderParams(m_color, m_splitting);
    require(m_render.splitOutput() == split, "fixture split mode is wrong");
    require(m_render.originalBackground() == split, "fixture original background is wrong");
    m_files.source = create("source.tif", "source");
    m_files.output = create("out.tif", "output");
    m_files.foreground = create("foreground.tif", "foreground");
    m_files.background = create("background.tif", "background");
    m_files.originalBackground = create("original-background.tif", "original background");
    m_automask = create("automask.tif", "automask");
    m_speckles = create("speckles.tif", "speckles");
    m_pictures = pictureZones(PictureLayerProperty::ZONEPAINTER2);
    m_fills = fillZones(Qt::red);
    m_stored.reset(new OutputParams(currentImageParams(), OutputFileParams(m_files.source),
                                    OutputFileParams(m_files.output), OutputFileParams(m_files.foreground),
                                    OutputFileParams(m_files.background), OutputFileParams(m_files.originalBackground),
                                    OutputFileParams(m_automask), OutputFileParams(m_speckles), m_pictures, m_fills));
  }

  OutputImageParams currentImageParams() const { return imageParams(m_color, m_splitting); }

  OutputFreshness check(const OutputImageParams& image,
                        const ZoneSet& pictures,
                        const ZoneSet& fills,
                        bool tolerateTone = false,
                        bool tolerateFills = false,
                        bool withAutomask = false,
                        bool withSpeckles = false) const {
    const OutputFreshnessRequest request{
        image,
        pictures,
        fills,
        m_render,
        m_files,
        tolerateTone,
        tolerateFills,
        withAutomask ? &m_automask : nullptr,
        withSpeckles ? &m_speckles : nullptr,
    };
    return checkOutputFreshness(m_stored.get(), request);
  }

  OutputFreshness checkUnchanged() const { return check(currentImageParams(), m_pictures, m_fills); }

  OutputFreshness checkNothingStored() const {
    const OutputImageParams image = currentImageParams();
    const OutputFreshnessRequest request{image, m_pictures, m_fills, m_render, m_files};
    return checkOutputFreshness(nullptr, request);
  }

  QFileInfo create(const QString& name, const QByteArray& bytes) {
    const QString path = QDir(m_dir.path()).absoluteFilePath(name);
    writeFile(path, bytes);
    return QFileInfo(path);
  }

  // A different size makes OutputFileParams report a change regardless of timestamp resolution.
  void rewrite(QFileInfo& info) {
    writeFile(info.absoluteFilePath(), "rewritten with a different size");
    info.refresh();
  }

  void remove(QFileInfo& info) {
    QFile::remove(info.absoluteFilePath());
    info.refresh();
  }

  QFileInfo& source() { return m_files.source; }
  QFileInfo& output() { return m_files.output; }
  QFileInfo& background() { return m_files.background; }
  QFileInfo& originalBackground() { return m_files.originalBackground; }
  QFileInfo& automask() { return m_automask; }
  QFileInfo& speckles() { return m_speckles; }
  const ZoneSet& pictures() const { return m_pictures; }
  const ZoneSet& fills() const { return m_fills; }
  ColorParams color() const { return m_color; }
  SplittingOptions splitting() const { return m_splitting; }

 private:
  bool m_split;
  QTemporaryDir m_dir;
  OutputFileSet m_files;
  QFileInfo m_automask;
  QFileInfo m_speckles;
  ColorParams m_color;
  SplittingOptions m_splitting;
  RenderParams m_render;
  ZoneSet m_pictures;
  ZoneSet m_fills;
  std::unique_ptr<OutputParams> m_stored;
};

void checkStoredAndImageParams() {
  Fixture page(false);
  const OutputFreshness nothing = page.checkNothingStored();
  require(nothing.reason == OutputStaleReason::NoStoredParams, "no stored params must report NoStoredParams");
  require(!nothing.sourceUnchanged, "sourceUnchanged must be false when nothing is stored");
  require(!nothing.current(), "nothing stored cannot be current");

  const OutputFreshness same = page.checkUnchanged();
  require(same.current() && same.reason == OutputStaleReason::None, "identical params must be current");
  require(same.sourceUnchanged, "identical params must report an unchanged source");

  const OutputImageParams changed = imageParams(colorParams(COLOR_GRAYSCALE, 0), page.splitting());
  require(page.check(changed, page.pictures(), page.fills()).reason == OutputStaleReason::ImageParams,
          "changed image params must report ImageParams");
}

void checkToneTolerance() {
  Fixture page(false);
  const OutputImageParams toned = imageParams(colorParams(PAPER_GRAYSCALE, 3), page.splitting());
  require(!page.currentImageParams().matches(toned), "fixture tone change must break matches()");
  require(page.currentImageParams().matchesExceptGrayscaleTone(toned), "fixture tone change must be tone-only");
  require(page.check(toned, page.pictures(), page.fills()).reason == OutputStaleReason::ImageParams,
          "tone change must be stale without the preview tolerance");
  require(page.check(toned, page.pictures(), page.fills(), true).current(),
          "tone change must be current with the tone preview tolerance");
  // The tolerance covers the tone only, not other image changes.
  const OutputImageParams other = imageParams(colorParams(COLOR_GRAYSCALE, 3), page.splitting());
  require(page.check(other, page.pictures(), page.fills(), true).reason == OutputStaleReason::ImageParams,
          "tone tolerance must not hide other image changes");
}

void checkZones() {
  Fixture page(false);
  const OutputImageParams image = page.currentImageParams();
  const ZoneSet otherPictures = pictureZones(PictureLayerProperty::ZONEERASER1);
  require(page.check(image, otherPictures, page.fills()).reason == OutputStaleReason::PictureZones,
          "changed picture zones must report PictureZones");
  require(page.check(image, otherPictures, page.fills(), true, true).reason == OutputStaleReason::PictureZones,
          "preview tolerances must not hide picture zone changes");

  const ZoneSet otherFills = fillZones(Qt::blue);
  require(page.check(image, page.pictures(), otherFills).reason == OutputStaleReason::FillZones,
          "changed fill zones must report FillZones");
  require(page.check(image, page.pictures(), otherFills, false, true).current(),
          "changed fill zones must be current with the fill preview tolerance");
  require(page.check(image, page.pictures(), ZoneSet(), false, true).current(),
          "removed fill zones must be current with the fill preview tolerance");
}

void checkFiles() {
  {
    Fixture page(false);
    page.rewrite(page.source());
    const OutputFreshness result = page.checkUnchanged();
    require(result.reason == OutputStaleReason::SourceFile, "changed source must report SourceFile");
    require(!result.sourceUnchanged, "changed source must clear sourceUnchanged");
  }
  {
    Fixture page(false);
    page.remove(page.output());
    const OutputFreshness result = page.checkUnchanged();
    require(result.reason == OutputStaleReason::OutputFile, "missing output must report OutputFile");
    require(result.sourceUnchanged, "a missing output must not clear sourceUnchanged");
  }
  {
    Fixture page(false);
    page.rewrite(page.output());
    require(page.checkUnchanged().reason == OutputStaleReason::OutputFile, "rewritten output must report OutputFile");
  }
}

void checkSplitOutput() {
  {
    Fixture page(true);
    require(page.checkUnchanged().current(), "identical split output must be current");
  }
  {
    Fixture page(true);
    page.remove(page.background());
    require(page.checkUnchanged().reason == OutputStaleReason::OutputFile, "missing background must report OutputFile");
  }
  {
    Fixture page(true);
    page.remove(page.originalBackground());
    require(page.checkUnchanged().reason == OutputStaleReason::OutputFile,
            "missing original background must report OutputFile");
  }
  {
    Fixture page(true);
    page.rewrite(page.originalBackground());
    require(page.checkUnchanged().reason == OutputStaleReason::OutputFile,
            "rewritten original background must report OutputFile");
  }
  {
    // The main file is written in split mode too, so it decides freshness there as well.
    Fixture page(true);
    page.remove(page.output());
    require(page.checkUnchanged().reason == OutputStaleReason::OutputFile,
            "missing main output must report OutputFile in split mode");
  }
  {
    Fixture page(true);
    page.rewrite(page.output());
    require(page.checkUnchanged().reason == OutputStaleReason::OutputFile,
            "replaced main output must report OutputFile in split mode");
  }
  {
    // A single-file page does not look at the split files at all.
    Fixture page(false);
    page.remove(page.background());
    page.remove(page.originalBackground());
    require(page.checkUnchanged().current(), "split files must be ignored when output is not split");
  }
}

void checkAutomaskAndSpeckles() {
  Fixture page(false);
  const OutputImageParams image = page.currentImageParams();
  page.remove(page.automask());
  page.rewrite(page.speckles());
  require(page.check(image, page.pictures(), page.fills()).current(),
          "automask and speckles must be ignored when no pointer is set");
  require(
      page.check(image, page.pictures(), page.fills(), false, false, true).reason == OutputStaleReason::AutomaskFile,
      "missing automask must report AutomaskFile when requested");
  require(page.check(image, page.pictures(), page.fills(), false, false, false, true).reason
              == OutputStaleReason::SpecklesFile,
          "rewritten speckles must report SpecklesFile when requested");
}
}  // namespace

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  try {
    checkStoredAndImageParams();
    checkToneTolerance();
    checkZones();
    checkFiles();
    checkSplitOutput();
    checkAutomaskAndSpeckles();
  } catch (const std::exception& error) {
    std::cerr << "output_freshness_checks: " << error.what() << std::endl;
    return 1;
  }
  std::cout << "output_freshness_checks: ok" << std::endl;
  return 0;
}
