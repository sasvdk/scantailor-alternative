// SPDX-License-Identifier: GPL-3.0-or-later
//
// Every Output option stored in DefaultParams::OutputParams must be settable in the Default Params dialog, or be
// listed in kKnownExceptions with a reason. The check loads fixtures whose output options are all non-default into
// the dialog, reads them back with buildParams() and compares the two XML trees attribute by attribute. The
// exception table is checked in both directions, so it cannot go stale.
#include <QDomDocument>
#include <QDomElement>
#include <QDomNamedNodeMap>
#include <QSettings>
#include <QString>
#include <QTemporaryDir>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include "Application.h"
#include "DefaultParams.h"
#include "DefaultParamsDialog.h"
#include "DefaultParamsDialogTestAccess.h"

using namespace output;

namespace {
using FlatXml = std::map<QString, QString>;

struct KnownException {
  const char* key;
  const char* reason;
};

// Each entry is an Output option that the Default Params dialog cannot set today. Remove the entry when a control is
// added; the check fails while an entry survives the round trip.
const KnownException kKnownExceptions[] = {
    {"output/colorParams/color-or-grayscale/level-presets/@enabled",
     "Level presets have no Default Params control by design: the right values depend on each scan"},
    {"output/colorParams/color-or-grayscale/level-presets/@lighten",
     "Level presets have no Default Params control by design: the right values depend on each scan"},
    {"output/colorParams/color-or-grayscale/level-presets/@autoContrast",
     "Level presets have no Default Params control by design: the right values depend on each scan"},
    {"output/colorParams/color-or-grayscale/level-presets/@midtones",
     "Level presets have no Default Params control by design: the right values depend on each scan"},
    {"output/colorParams/color-or-grayscale/level-presets/@darkenInk",
     "Level presets have no Default Params control by design: the right values depend on each scan"},
    {"output/colorParams/color-or-grayscale/@fillOutsidePageBox",
     "No control; buildParams() leaves the built-in default (false)"},
    {"output/colorParams/color-or-grayscale/@wienerCoef", "No control; buildParams() leaves the built-in default"},
    {"output/colorParams/color-or-grayscale/@wienerWinSize", "No control; buildParams() leaves the built-in default"},
    {"output/colorParams/color-or-grayscale/paper-texture/@skip",
     "Per-page flag; PaperTextureWidget::options() always writes 0 and setOptions() folds it into 'enabled'"},
    {"output/dewarpingOptions/@postDeskewAngle", "Computed per page; no control and buildParams() never sets it"},
};

void require(bool ok, const std::string& why) {
  if (!ok) {
    throw std::runtime_error(why);
  }
}

const QString kMissing = QStringLiteral("<missing>");

void flatten(const QDomElement& element, const QString& path, FlatXml& out) {
  const QDomNamedNodeMap attributes = element.attributes();
  for (int i = 0; i < attributes.count(); ++i) {
    const QDomAttr attribute = attributes.item(i).toAttr();
    out[path + "/@" + attribute.name()] = attribute.value();
  }
  for (QDomElement child = element.firstChildElement(); !child.isNull(); child = child.nextSiblingElement()) {
    flatten(child, path + "/" + child.tagName(), out);
  }
}

FlatXml flattenOutputParams(const DefaultParams::OutputParams& params) {
  QDomDocument doc;
  FlatXml flat;
  flatten(params.toXml(doc, "output"), "output", flat);
  return flat;
}

QString valueOf(const FlatXml& flat, const QString& key) {
  const auto found = flat.find(key);
  return found == flat.end() ? kMissing : found->second;
}

// Format version markers never change; they cannot be set to a non-default value.
bool isFormatMarker(const QString& key) {
  return key.endsWith("/@version") || key.endsWith("/@modeVersion");
}

struct Fixture {
  const char* name;
  DefaultParams::OutputParams params;
};

BlackWhiteOptions::ColorSegmenterOptions makeSegmenter() {
  BlackWhiteOptions::ColorSegmenterOptions segmenter;
  segmenter.setEnabled(true);
  segmenter.setNoiseReduction(12);
  segmenter.setRedThresholdAdjustment(5);
  segmenter.setGreenThresholdAdjustment(-7);
  segmenter.setBlueThresholdAdjustment(9);
  return segmenter;
}

BlackWhiteOptions makeBlackWhite(BinarizationMethod method, int windowSize) {
  BlackWhiteOptions options;
  options.setBinarizationMethod(method);
  options.setThresholdAdjustment(7);
  options.setSavitzkyGolaySmoothingEnabled(false);
  options.setMorphologicalSmoothingEnabled(false);
  options.setNormalizeIllumination(false);
  options.setWindowSize(windowSize);
  options.setSauvolaCoef(0.5);
  options.setWolfLowerBound(10);
  options.setWolfUpperBound(240);
  options.setWolfCoef(0.45);
  options.setColorSegmenterOptions(makeSegmenter());
  return options;
}

LevelPresetOptions makeLevelPresets() {
  LevelPresetOptions presets;
  presets.enabled = true;
  presets.lighten = 40;
  presets.autoContrast = false;
  presets.midtones = 50;
  presets.darkenInk = 20;
  return presets;
}

ColorCommonOptions::PosterizationOptions makePosterization() {
  ColorCommonOptions::PosterizationOptions posterization;
  posterization.setEnabled(true);
  posterization.setLevel(8);
  posterization.setNormalizationEnabled(true);
  posterization.setForceBlackAndWhite(false);
  return posterization;
}

// Everything that does not depend on the paper conversion mode, set away from the built-in default.
ColorCommonOptions makeColorCommon(bool normalizeIllumination) {
  ColorCommonOptions options;
  options.setFillingColor(FILL_BLACK);
  options.setFillMargins(false);
  options.setFillOffcut(false);
  options.setFillOffcutFromPaper(true);
  options.setFillOutsidePageBox(true);
  options.setNormalizeIllumination(normalizeIllumination);
  options.setWienerCoef(0.5);
  options.setWienerWindowSize(9);
  options.setLevelPresets(makeLevelPresets());
  options.setPosterizationOptions(makePosterization());
  return options;
}

SplittingOptions makeSplitting() {
  SplittingOptions splitting;
  splitting.setSplitOutput(true);
  splitting.setSplittingMode(COLOR_FOREGROUND);
  splitting.setOriginalBackgroundEnabled(true);
  return splitting;
}

PictureShapeOptions makePictureShape() {
  PictureShapeOptions shape;
  shape.setPictureShape(RECTANGULAR_SHAPE);
  shape.setSensitivity(60);
  shape.setHigherSearchSensitivity(true);
  return shape;
}

// Mixed mode: black-and-white options, splitting, picture shape, custom DPI, Sauvola window.
// Illumination equalization stays at the default for color because Mixed ties it to the black-and-white one.
Fixture makeMixedFixture() {
  ColorParams colorParams;
  colorParams.setColorMode(MIXED);
  colorParams.setColorCommonOptions(makeColorCommon(false));
  colorParams.setBlackWhiteOptions(makeBlackWhite(T_SAUVOLA, 301));
  DewarpingOptions dewarping(MARGINAL, false);
  dewarping.setPostDeskewAngle(1.5);
  return {"mixed", DefaultParams::OutputParams(Dpi(450, 450), colorParams, makeSplitting(), makePictureShape(),
                                               DepthPerception(2.5), dewarping, 2.0)};
}

// Color mode: color illumination, Wolf window, listed DPI, despeckle off, skipped background replacement.
Fixture makeColorFixture() {
  ColorParams colorParams;
  colorParams.setColorMode(COLOR_GRAYSCALE);
  ColorCommonOptions common = makeColorCommon(true);
  PaperTextureOptions texture;
  texture.skip = true;
  common.setPaperTexture(texture);
  colorParams.setColorCommonOptions(common);
  BlackWhiteOptions blackWhite = makeBlackWhite(T_WOLF, 150);
  blackWhite.setNormalizeIllumination(true);
  colorParams.setBlackWhiteOptions(blackWhite);
  return {"color", DefaultParams::OutputParams(Dpi(1200, 1200), colorParams, SplittingOptions(), PictureShapeOptions(),
                                               DepthPerception(), DewarpingOptions(AUTO, true), 0.0)};
}

// Color to grayscale mode: paper restoration and background replacement.
Fixture makePaperFixture() {
  ColorParams colorParams;
  colorParams.setColorMode(PAPER_GRAYSCALE);
  ColorCommonOptions common;
  PaperRestorationOptions paper;
  paper.enabled = true;
  paper.interior = false;
  paper.margins = 2;
  paper.tolerance = 27;
  paper.tone = 3;
  paper.whitePoint = 225;
  common.setPaperRestoration(paper);
  PaperTextureOptions texture;
  texture.enabled = true;
  texture.twoBackgrounds = true;
  texture.first = "odd.psd";
  texture.second = "even.psd";
  texture.opacity = 60;
  common.setPaperTexture(texture);
  colorParams.setColorCommonOptions(common);
  return {"paper", DefaultParams::OutputParams(Dpi(600, 600), colorParams, SplittingOptions(), PictureShapeOptions(),
                                               DepthPerception(), DewarpingOptions(), 1.0)};
}

struct KeyVerdict {
  bool setNonDefault = false;
  bool lost = false;
  QString fixture;
  QString input;
  QString output;
};
}  // namespace

// The private loadParams and buildParams are reached through the dialog's TestAccess class.
static FlatXml roundTrip(DefaultParamsDialog& dialog, const DefaultParams::OutputParams& params) {
  DefaultParams defaults;
  defaults.setOutputParams(params);
  DefaultParamsDialog::TestAccess::loadParams(dialog, defaults);
  const auto rebuilt = DefaultParamsDialog::TestAccess::buildParams(dialog);
  return flattenOutputParams(rebuilt->getOutputParams());
}

namespace {
std::set<QString> collectKeys(const std::vector<FlatXml>& trees) {
  std::set<QString> keys;
  for (const FlatXml& tree : trees) {
    for (const auto& entry : tree) {
      keys.insert(entry.first);
    }
  }
  return keys;
}

void compareFixture(const Fixture& fixture,
                    const FlatXml& defaults,
                    const FlatXml& output,
                    std::map<QString, KeyVerdict>& verdicts,
                    std::vector<std::string>& failures) {
  const FlatXml input = flattenOutputParams(fixture.params);
  for (const QString& key : collectKeys({input, output, defaults})) {
    if (isFormatMarker(key)) {
      continue;
    }
    const QString inputValue = valueOf(input, key);
    const QString outputValue = valueOf(output, key);
    const bool nonDefault = inputValue != valueOf(defaults, key);
    KeyVerdict& verdict = verdicts[key];
    if (!nonDefault && outputValue != inputValue) {
      failures.push_back(std::string("Dialog changed a default value in fixture ") + fixture.name + ": "
                         + key.toStdString() + " " + inputValue.toStdString() + " -> " + outputValue.toStdString());
      continue;
    }
    verdict.setNonDefault = verdict.setNonDefault || nonDefault;
    if (nonDefault && outputValue != inputValue && !verdict.lost) {
      verdict.lost = true;
      verdict.fixture = fixture.name;
      verdict.input = inputValue;
      verdict.output = outputValue;
    }
  }
}

void checkAgainstExceptions(const std::map<QString, KeyVerdict>& verdicts, std::vector<std::string>& failures) {
  std::set<QString> excepted;
  for (const KnownException& known : kKnownExceptions) {
    excepted.insert(known.key);
  }
  int covered = 0;
  for (const auto& entry : verdicts) {
    const QString& key = entry.first;
    const KeyVerdict& verdict = entry.second;
    const bool isExcepted = excepted.count(key) > 0;
    const std::string name = key.toStdString();
    if (!verdict.setNonDefault) {
      failures.push_back("No fixture sets a non-default value for " + name + " (extend the fixtures)");
    } else if (verdict.lost && !isExcepted) {
      failures.push_back("Output option without a Default Params control: " + name + " (fixture "
                         + verdict.fixture.toStdString() + ": " + verdict.input.toStdString() + " -> "
                         + verdict.output.toStdString() + ")");
    } else if (!verdict.lost && isExcepted) {
      failures.push_back("Listed exception now survives the dialog, remove it from the table: " + name);
    } else if (!verdict.lost) {
      ++covered;
    }
  }
  for (const QString& key : excepted) {
    if (verdicts.find(key) == verdicts.end()) {
      failures.push_back("Exception names an attribute that does not exist: " + key.toStdString());
    }
  }
  std::cout << covered << " Output attributes survive the dialog, " << excepted.size() << " known exceptions\n";
}

void run() {
  QTemporaryDir storage;
  require(storage.isValid(), "Profile storage temp failed");
  DefaultParamsDialog dialog(nullptr, storage.path());
  const FlatXml defaults = flattenOutputParams(DefaultParams::OutputParams());
  std::map<QString, KeyVerdict> verdicts;
  std::vector<std::string> failures;
  for (const Fixture& fixture : {makeMixedFixture(), makeColorFixture(), makePaperFixture()}) {
    const FlatXml output = roundTrip(dialog, fixture.params);
    compareFixture(fixture, defaults, output, verdicts, failures);
  }
  checkAgainstExceptions(verdicts, failures);
  for (const std::string& failure : failures) {
    std::cerr << failure << '\n';
  }
  require(failures.empty(), "Default Params coverage check failed");
}
}  // namespace

int main(int argc, char** argv) {
  Application app(argc, argv);
  QTemporaryDir settings;
  QCoreApplication::setOrganizationName("STA-Test");
  QCoreApplication::setApplicationName("default-params-coverage-check");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
  try {
    run();
    std::cout << "Default Params coverage check passed\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
