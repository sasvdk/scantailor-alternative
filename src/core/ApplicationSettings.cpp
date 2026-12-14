// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "ApplicationSettings.h"

#include <tiff.h>

#include <QDir>
#include <QLocale>
#include <QtCore/QSettings>
#include <algorithm>

#include "ComicBook.h"

const QString ApplicationSettings::DEFAULT_COLOR_SCHEME = "dark";
const bool ApplicationSettings::DEFAULT_AUTO_SAVE_PROJECT = false;
const int ApplicationSettings::DEFAULT_TIFF_BW_COMPRESSION = COMPRESSION_CCITTFAX4;
const int ApplicationSettings::DEFAULT_TIFF_COLOR_COMPRESSION = COMPRESSION_LZW;
const bool ApplicationSettings::DEFAULT_BLACK_ON_WHITE_DETECTION = true;
const bool ApplicationSettings::DEFAULT_BLACK_ON_WHITE_DETECTION_OUTPUT = true;
const bool ApplicationSettings::DEFAULT_HIGHLIGHT_DEVIATION = true;
const double ApplicationSettings::DEFAULT_DESKEW_DEVIATION_COEF = 1.5;
const double ApplicationSettings::DEFAULT_DESKEW_DEVIATION_THRESHOLD = 1.0;
const double ApplicationSettings::DEFAULT_SELECT_CONTENT_DEVIATION_COEF = 0.35;
const double ApplicationSettings::DEFAULT_SELECT_CONTENT_DEVIATION_THRESHOLD = 1.0;
const double ApplicationSettings::DEFAULT_MARGINS_DEVIATION_COEF = 0.35;
const double ApplicationSettings::DEFAULT_MARGINS_DEVIATION_THRESHOLD = 1.0;
const QSize ApplicationSettings::DEFAULT_THUMBNAIL_QUALITY = QSize(200, 200);
const QSizeF ApplicationSettings::DEFAULT_MAX_LOGICAL_THUMBNAIL_SIZE = QSizeF(250, 160);
const QString ApplicationSettings::DEFAULT_LANGUAGE = QLocale::system().name();
const QString ApplicationSettings::DEFAULT_UNITS = "mm";
const QString ApplicationSettings::DEFAULT_PROFILE = "Default";
const bool ApplicationSettings::DEFAULT_SHOW_CANCELING_SELECTION_QUESTION = true;

const QString ApplicationSettings::ROOT_KEY = "settings";
const QString ApplicationSettings::AUTO_SAVE_PROJECT_KEY = "auto_save_project";
const QString ApplicationSettings::COLOR_SCHEME_KEY = "color_scheme";
const QString ApplicationSettings::TIFF_BW_COMPRESSION_KEY = "bw_compression";
const QString ApplicationSettings::TIFF_COLOR_COMPRESSION_KEY = "color_compression";
const QString ApplicationSettings::BLACK_ON_WHITE_DETECTION_KEY = "black_on_white_detection";
const QString ApplicationSettings::BLACK_ON_WHITE_DETECTION_OUTPUT_KEY = "black_on_white_detection_at_output";
const QString ApplicationSettings::HIGHLIGHT_DEVIATION_KEY = "highlight_deviation";
const QString ApplicationSettings::DESKEW_DEVIATION_COEF_KEY = "deskew_deviation_coef";
const QString ApplicationSettings::DESKEW_DEVIATION_THRESHOLD_KEY = "deskew_deviation_threshold";
const QString ApplicationSettings::SELECT_CONTENT_DEVIATION_COEF_KEY = "select_content_deviation_coef";
const QString ApplicationSettings::SELECT_CONTENT_DEVIATION_THRESHOLD_KEY = "select_content_deviation_threshold";
const QString ApplicationSettings::MARGINS_DEVIATION_COEF_KEY = "margins_deviation_coef";
const QString ApplicationSettings::MARGINS_DEVIATION_THRESHOLD_KEY = "margins_deviation_threshold";
const QString ApplicationSettings::THUMBNAIL_QUALITY_KEY = "thumbnail_quality";
const QString ApplicationSettings::MAX_LOGICAL_THUMBNAIL_SIZE_KEY = "max_logical_thumb_size";
const QString ApplicationSettings::THUMBNAIL_LAYOUT_KEY = "thumbnail_layout";
const QString ApplicationSettings::LEGACY_SINGLE_COLUMN_THUMBNAIL_DISPLAY_KEY = "single_column_thumbnail_display";
const QString ApplicationSettings::LANGUAGE_KEY = "language";
const QString ApplicationSettings::UNITS_KEY = "units";
const QString ApplicationSettings::CURRENT_PROFILE_KEY = "current_profile";
const QString ApplicationSettings::SHOW_CANCELING_SELECTION_QUESTION_KEY = "selection_canceling_question";
const QString ApplicationSettings::DEFAULT_ZONE_CREATION_MODE_KEY = "default_zone_creation_mode";
const QString ApplicationSettings::OUTPUT_SHOW_GUIDES_KEY = "output_show_guides";
const int ApplicationSettings::DEFAULT_ZONE_CREATION_MODE = 0;  // POLYGONAL
const bool ApplicationSettings::DEFAULT_OUTPUT_SHOW_GUIDES = false;

QString ApplicationSettings::getKey(const QString& keyName) {
  return ApplicationSettings::ROOT_KEY + '/' + keyName;
}

ApplicationSettings::ApplicationSettings() = default;

ApplicationSettings& ApplicationSettings::getInstance() {
  static ApplicationSettings instance;
  return instance;
}


QString ApplicationSettings::getColorScheme() const {
  return m_settings.value(getKey(COLOR_SCHEME_KEY), DEFAULT_COLOR_SCHEME).toString();
}

void ApplicationSettings::setColorScheme(const QString& scheme) {
  m_settings.setValue(getKey(COLOR_SCHEME_KEY), scheme);
}

bool ApplicationSettings::isAutoSaveProjectEnabled() const {
  return m_settings.value(getKey(AUTO_SAVE_PROJECT_KEY), DEFAULT_AUTO_SAVE_PROJECT).toBool();
}

void ApplicationSettings::setAutoSaveProjectEnabled(bool enabled) {
  m_settings.setValue(getKey(AUTO_SAVE_PROJECT_KEY), enabled);
}

int ApplicationSettings::getTiffBwCompression() const {
  return m_settings.value(getKey(TIFF_BW_COMPRESSION_KEY), DEFAULT_TIFF_BW_COMPRESSION).toInt();
}

void ApplicationSettings::setTiffBwCompression(int compression) {
  m_settings.setValue(getKey(TIFF_BW_COMPRESSION_KEY), compression);
}

int ApplicationSettings::getTiffColorCompression() const {
  return m_settings.value(getKey(TIFF_COLOR_COMPRESSION_KEY), DEFAULT_TIFF_COLOR_COMPRESSION).toInt();
}

void ApplicationSettings::setTiffColorCompression(int compression) {
  m_settings.setValue(getKey(TIFF_COLOR_COMPRESSION_KEY), compression);
}

bool ApplicationSettings::isBlackOnWhiteDetectionEnabled() const {
  return m_settings.value(getKey(BLACK_ON_WHITE_DETECTION_KEY), DEFAULT_BLACK_ON_WHITE_DETECTION).toBool();
}

void ApplicationSettings::setBlackOnWhiteDetectionEnabled(bool enabled) {
  m_settings.setValue(getKey(BLACK_ON_WHITE_DETECTION_KEY), enabled);
}

bool ApplicationSettings::isBlackOnWhiteDetectionOutputEnabled() const {
  return m_settings.value(getKey(BLACK_ON_WHITE_DETECTION_OUTPUT_KEY), DEFAULT_BLACK_ON_WHITE_DETECTION_OUTPUT)
      .toBool();
}

void ApplicationSettings::setBlackOnWhiteDetectionOutputEnabled(bool enabled) {
  m_settings.setValue(getKey(BLACK_ON_WHITE_DETECTION_OUTPUT_KEY), enabled);
}

bool ApplicationSettings::isHighlightDeviationEnabled() const {
  return m_settings.value(getKey(HIGHLIGHT_DEVIATION_KEY), DEFAULT_HIGHLIGHT_DEVIATION).toBool();
}

void ApplicationSettings::setHighlightDeviationEnabled(bool enabled) {
  m_settings.setValue(getKey(HIGHLIGHT_DEVIATION_KEY), enabled);
}

double ApplicationSettings::getDeskewDeviationCoef() const {
  return m_settings.value(getKey(DESKEW_DEVIATION_COEF_KEY), DEFAULT_DESKEW_DEVIATION_COEF).toDouble();
}

void ApplicationSettings::setDeskewDeviationCoef(double value) {
  m_settings.setValue(getKey(DESKEW_DEVIATION_COEF_KEY), value);
}

double ApplicationSettings::getDeskewDeviationThreshold() const {
  return m_settings.value(getKey(DESKEW_DEVIATION_THRESHOLD_KEY), DEFAULT_DESKEW_DEVIATION_THRESHOLD).toDouble();
}

void ApplicationSettings::setDeskewDeviationThreshold(double value) {
  m_settings.setValue(getKey(DESKEW_DEVIATION_THRESHOLD_KEY), value);
}

double ApplicationSettings::getSelectContentDeviationCoef() const {
  return m_settings.value(getKey(SELECT_CONTENT_DEVIATION_COEF_KEY), DEFAULT_SELECT_CONTENT_DEVIATION_COEF).toDouble();
}

void ApplicationSettings::setSelectContentDeviationCoef(double value) {
  m_settings.setValue(getKey(SELECT_CONTENT_DEVIATION_COEF_KEY), value);
}

double ApplicationSettings::getSelectContentDeviationThreshold() const {
  return m_settings.value(getKey(SELECT_CONTENT_DEVIATION_THRESHOLD_KEY), DEFAULT_SELECT_CONTENT_DEVIATION_THRESHOLD)
      .toDouble();
}

void ApplicationSettings::setSelectContentDeviationThreshold(double value) {
  m_settings.setValue(getKey(SELECT_CONTENT_DEVIATION_THRESHOLD_KEY), value);
}

double ApplicationSettings::getMarginsDeviationCoef() const {
  return m_settings.value(getKey(MARGINS_DEVIATION_COEF_KEY), DEFAULT_MARGINS_DEVIATION_COEF).toDouble();
}

void ApplicationSettings::setMarginsDeviationCoef(double value) {
  m_settings.setValue(getKey(MARGINS_DEVIATION_COEF_KEY), value);
}

double ApplicationSettings::getMarginsDeviationThreshold() const {
  return m_settings.value(getKey(MARGINS_DEVIATION_THRESHOLD_KEY), DEFAULT_MARGINS_DEVIATION_THRESHOLD).toDouble();
}

void ApplicationSettings::setMarginsDeviationThreshold(double value) {
  m_settings.setValue(getKey(MARGINS_DEVIATION_THRESHOLD_KEY), value);
}

QSize ApplicationSettings::getThumbnailQuality() const {
  return m_settings.value(getKey(THUMBNAIL_QUALITY_KEY), DEFAULT_THUMBNAIL_QUALITY).toSize();
}

void ApplicationSettings::setThumbnailQuality(const QSize& quality) {
  m_settings.setValue(getKey(THUMBNAIL_QUALITY_KEY), quality);
}

QSizeF ApplicationSettings::getMaxLogicalThumbnailSize() const {
  return m_settings.value(getKey(MAX_LOGICAL_THUMBNAIL_SIZE_KEY), DEFAULT_MAX_LOGICAL_THUMBNAIL_SIZE).toSizeF();
}

void ApplicationSettings::setMaxLogicalThumbnailSize(const QSizeF& size) {
  m_settings.setValue(getKey(MAX_LOGICAL_THUMBNAIL_SIZE_KEY), size);
}

namespace {
const char* const kOneColumnName = "one_column";
const char* const kFacingPagesName = "facing_pages";
const char* const kGridName = "grid";

const char* thumbnailLayoutName(const ThumbnailLayout layout) {
  switch (layout) {
    case ThumbnailLayout::OneColumn:
      return kOneColumnName;
    case ThumbnailLayout::FacingPages:
      return kFacingPagesName;
    case ThumbnailLayout::Grid:
      break;
  }
  return kGridName;
}
}  // namespace

ThumbnailLayout ApplicationSettings::thumbnailLayout() const {
  const QString key = getKey(THUMBNAIL_LAYOUT_KEY);
  if (m_settings.contains(key)) {
    const QString name = m_settings.value(key).toString();
    if (name == kOneColumnName) {
      return ThumbnailLayout::OneColumn;
    }
    return name == kFacingPagesName ? ThumbnailLayout::FacingPages : ThumbnailLayout::Grid;
  }
  const QString legacyKey = getKey(LEGACY_SINGLE_COLUMN_THUMBNAIL_DISPLAY_KEY);
  if (!m_settings.contains(legacyKey)) {
    return ThumbnailLayout::Grid;
  }
  // Until the user picks a layout, the old choice counts. The old key stays, so an older build still finds it.
  return m_settings.value(legacyKey).toBool() ? ThumbnailLayout::OneColumn : ThumbnailLayout::Grid;
}

void ApplicationSettings::setThumbnailLayout(const ThumbnailLayout layout) {
  m_settings.setValue(getKey(THUMBNAIL_LAYOUT_KEY), thumbnailLayoutName(layout));
}

QString ApplicationSettings::getLanguage() const {
  return m_settings.value(getKey(LANGUAGE_KEY), DEFAULT_LANGUAGE).toString();
}

void ApplicationSettings::setLanguage(const QString& language) {
  m_settings.setValue(getKey(LANGUAGE_KEY), language);
}

QString ApplicationSettings::getUnits() const {
  return m_settings.value(getKey(UNITS_KEY), DEFAULT_UNITS).toString();
}

void ApplicationSettings::setUnits(const QString& units) {
  m_settings.setValue(getKey(UNITS_KEY), units);
}

QString ApplicationSettings::getCurrentProfile() const {
  return m_settings.value(getKey(CURRENT_PROFILE_KEY), DEFAULT_PROFILE).toString();
}

void ApplicationSettings::setCurrentProfile(const QString& profile) {
  m_settings.setValue(getKey(CURRENT_PROFILE_KEY), profile);
}

bool ApplicationSettings::isCancelingSelectionQuestionEnabled() {
  return m_settings.value(getKey(SHOW_CANCELING_SELECTION_QUESTION_KEY), DEFAULT_SHOW_CANCELING_SELECTION_QUESTION)
      .toBool();
}

void ApplicationSettings::setCancelingSelectionQuestionEnabled(bool enabled) {
  m_settings.setValue(getKey(SHOW_CANCELING_SELECTION_QUESTION_KEY), enabled);
}

int ApplicationSettings::getDefaultZoneCreationMode() const {
  const int v = m_settings.value(getKey(DEFAULT_ZONE_CREATION_MODE_KEY), DEFAULT_ZONE_CREATION_MODE).toInt();
  return (v >= 0 && v <= 2) ? v : DEFAULT_ZONE_CREATION_MODE;
}

void ApplicationSettings::setDefaultZoneCreationMode(const int mode) {
  if (mode >= 0 && mode <= 2) {
    m_settings.setValue(getKey(DEFAULT_ZONE_CREATION_MODE_KEY), mode);
  }
}

bool ApplicationSettings::isOutputShowGuidesEnabled() const {
  return m_settings.value(getKey(OUTPUT_SHOW_GUIDES_KEY), DEFAULT_OUTPUT_SHOW_GUIDES).toBool();
}

void ApplicationSettings::setOutputShowGuidesEnabled(bool enabled) {
  m_settings.setValue(getKey(OUTPUT_SHOW_GUIDES_KEY), enabled);
}

QString ApplicationSettings::getImageEditor() const {
  return m_settings.value("settings/image_editor").toString();
}
void ApplicationSettings::setImageEditor(const QString& path) {
  m_settings.setValue("settings/image_editor", path.trimmed());
}
bool ApplicationSettings::isLevelPresetsEnabled() const {
  return m_settings.value("settings/experimental_level_presets", false).toBool();
}
void ApplicationSettings::setLevelPresetsEnabled(bool enabled) {
  m_settings.setValue("settings/experimental_level_presets", enabled);
}

QString ApplicationSettings::settingsFilePath() const {
  return m_settings.fileName();
}

bool ApplicationSettings::wasMainWindowNormal() const {
  return m_settings.value("mainWindow/maximized") == false;
}

void ApplicationSettings::setMainWindowMaximized(bool maximized) {
  m_settings.setValue("mainWindow/maximized", maximized);
}

QByteArray ApplicationSettings::getMainWindowNonMaximizedGeometry() const {
  return m_settings.value("mainWindow/nonMaximizedGeometry").toByteArray();
}

void ApplicationSettings::setMainWindowNonMaximizedGeometry(const QByteArray& geometry) {
  m_settings.setValue("mainWindow/nonMaximizedGeometry", geometry);
}

int ApplicationSettings::getFiltersPanelWidth() const {
  return m_settings.value("mainWindow/filtersPanelWidth", 0).toInt();
}

void ApplicationSettings::setFiltersPanelWidth(int width) {
  m_settings.setValue("mainWindow/filtersPanelWidth", width);
}

int ApplicationSettings::getThumbnailsPanelWidth() const {
  return m_settings.value("mainWindow/thumbnailsPanelWidth", 0).toInt();
}

void ApplicationSettings::setThumbnailsPanelWidth(int width) {
  m_settings.setValue("mainWindow/thumbnailsPanelWidth", width);
}

int ApplicationSettings::getStagePanelWidth(const QString& panelId) const {
  return m_settings.value("mainWindow/stagePanelWidth/" + panelId, 0).toInt();
}

void ApplicationSettings::setStagePanelWidth(const QString& panelId, int width) {
  m_settings.setValue("mainWindow/stagePanelWidth/" + panelId, width);
}

QString ApplicationSettings::getExternalAlarmCommand(const QString& defaultCommand) const {
  return m_settings.value("main_window/external_alarm_cmd", defaultCommand).toString();
}

QString ApplicationSettings::getLastProjectDir() const {
  return m_settings.value("project/lastDir").toString();
}

void ApplicationSettings::setLastProjectDir(const QString& dir) {
  m_settings.setValue("project/lastDir", dir);
}

QString ApplicationSettings::getPdfImportDir() const {
  return m_settings.value("pdfImport/lastDir", QDir::homePath()).toString();
}

void ApplicationSettings::setPdfImportDir(const QString& dir) {
  m_settings.setValue("pdfImport/lastDir", dir);
}

QString ApplicationSettings::getLastInputDir() const {
  return m_settings.value("lastInputDir").toString();
}

void ApplicationSettings::setLastInputDir(const QString& dir) {
  m_settings.setValue("lastInputDir", dir);
}

int ApplicationSettings::getBatchProcessingThreads(int defaultThreads) const {
  return m_settings.value("settings/batch_processing_threads", defaultThreads).toInt();
}

void ApplicationSettings::setBatchProcessingThreads(int threads) {
  m_settings.setValue("settings/batch_processing_threads", threads);
}

void ApplicationSettings::resetBatchProcessingThreads() {
  m_settings.remove("settings/batch_processing_threads");
}

QVariant ApplicationSettings::getSectionChecked(const QString& sectionName) const {
  return m_settings.value("CollapsibleGroupBox/" + sectionName + "/checked");
}

void ApplicationSettings::setSectionChecked(const QString& sectionName, bool checked) {
  m_settings.setValue("CollapsibleGroupBox/" + sectionName + "/checked", checked);
}

QVariant ApplicationSettings::getSectionCollapsed(const QString& sectionName) const {
  return m_settings.value("CollapsibleGroupBox/" + sectionName + "/collapsed");
}

void ApplicationSettings::setSectionCollapsed(const QString& sectionName, bool collapsed) {
  m_settings.setValue("CollapsibleGroupBox/" + sectionName + "/collapsed", collapsed);
}

void ApplicationSettings::removeSectionState(const QString& sectionName) {
  m_settings.remove("CollapsibleGroupBox/" + sectionName);
}

bool ApplicationSettings::isOutputSectionsCollapsedByDefaultApplied() const {
  return m_settings.value("outputSections/collapsedByDefault1", false).toBool();
}

void ApplicationSettings::setOutputSectionsCollapsedByDefaultApplied(bool applied) {
  m_settings.setValue("outputSections/collapsedByDefault1", applied);
}

bool ApplicationSettings::isMarginsLeftRightLinked() const {
  return m_settings.value("margins/leftRightLinked", true).toBool();
}

void ApplicationSettings::setMarginsLeftRightLinked(bool linked) {
  m_settings.setValue("margins/leftRightLinked", linked);
}

bool ApplicationSettings::isMarginsTopBottomLinked() const {
  return m_settings.value("margins/topBottomLinked", true).toBool();
}

void ApplicationSettings::setMarginsTopBottomLinked(bool linked) {
  m_settings.setValue("margins/topBottomLinked", linked);
}

bool ApplicationSettings::isTexturedNewZonesEnabled() const {
  return m_settings.value("fillZones/texturedNewZones", true).toBool();
}

void ApplicationSettings::setTexturedNewZonesEnabled(bool enabled) {
  m_settings.setValue("fillZones/texturedNewZones", enabled);
}

comic::Settings ApplicationSettings::getComicDefaults() const {
  const QString group = QStringLiteral("comicBook/defaults/");
  comic::Settings defaults;
  if (!m_settings.value(group + "saved", false).toBool()) {
    return defaults;
  }
  defaults.pattern = m_settings.value(group + "pattern", defaults.pattern).toString();
  defaults.filePattern = m_settings.value(group + "filePattern", defaults.filePattern).toString();
  const QStringList labels = m_settings.value(group + "labels").toStringList();
  if (labels.size() == comic::kSlots) {
    for (int i = 0; i < comic::kSlots; ++i) {
      defaults.labels[size_t(i)] = labels[i];
    }
  }
  defaults.digits = std::clamp(m_settings.value(group + "digits", defaults.digits).toInt(), 1, 6);
  defaults.spaces = std::clamp(m_settings.value(group + "spaces", defaults.spaces).toInt(), 0, 3);
  defaults.jpeg.toProjectDpi = m_settings.value(group + "projectDpi", defaults.jpeg.toProjectDpi).toBool();
  defaults.cbz = m_settings.value(group + "cbz", defaults.cbz).toBool();
  defaults.profile = m_settings.value(group + "profile", defaults.profile).toString();
  defaults.jpeg.quality = m_settings.value(group + "quality", defaults.jpeg.quality).toInt();
  defaults.jpeg.noSubsampling = m_settings.value(group + "noSubsampling", defaults.jpeg.noSubsampling).toBool();
  defaults.jpeg.progressive = m_settings.value(group + "progressive", defaults.jpeg.progressive).toBool();
  defaults.jpeg.grayscaleAsGray = m_settings.value(group + "grayscale", defaults.jpeg.grayscaleAsGray).toBool();
  defaults.jpeg.keepDpi = m_settings.value(group + "dpi", defaults.jpeg.keepDpi).toBool();
  defaults.jpeg.maxHeight = m_settings.value(group + "maxHeight", defaults.jpeg.maxHeight).toInt();
  defaults.keepJpg = m_settings.value(group + "keepJpg", defaults.keepJpg).toBool();
  defaults.comicInfo = m_settings.value(group + "comicInfo", defaults.comicInfo).toBool();
  defaults.publisher = m_settings.value(group + "publisher").toString();
  return defaults;
}

void ApplicationSettings::setComicDefaults(const comic::Settings& defaults) {
  const QString group = QStringLiteral("comicBook/defaults/");
  m_settings.setValue(group + "saved", true);
  m_settings.setValue(group + "pattern", defaults.pattern);
  m_settings.setValue(group + "filePattern", defaults.filePattern);
  m_settings.setValue(group + "labels", QStringList(defaults.labels.begin(), defaults.labels.end()));
  m_settings.setValue(group + "digits", defaults.digits);
  m_settings.setValue(group + "spaces", defaults.spaces);
  m_settings.setValue(group + "projectDpi", defaults.jpeg.toProjectDpi);
  m_settings.setValue(group + "cbz", defaults.cbz);
  m_settings.setValue(group + "profile", defaults.profile);
  m_settings.setValue(group + "quality", defaults.jpeg.quality);
  m_settings.setValue(group + "noSubsampling", defaults.jpeg.noSubsampling);
  m_settings.setValue(group + "progressive", defaults.jpeg.progressive);
  m_settings.setValue(group + "grayscale", defaults.jpeg.grayscaleAsGray);
  m_settings.setValue(group + "dpi", defaults.jpeg.keepDpi);
  m_settings.setValue(group + "maxHeight", defaults.jpeg.maxHeight);
  m_settings.setValue(group + "keepJpg", defaults.keepJpg);
  m_settings.setValue(group + "comicInfo", defaults.comicInfo);
  m_settings.setValue(group + "publisher", defaults.publisher);
}

std::vector<comic::Profile> ApplicationSettings::getComicProfiles() {
  std::vector<comic::Profile> profiles;
  const int count = m_settings.beginReadArray("comicBook/jpegProfiles");
  for (int i = 0; i < count; ++i) {
    m_settings.setArrayIndex(i);
    comic::Profile profile;
    profile.name = m_settings.value("name").toString();
    profile.options.quality = m_settings.value("quality", 80).toInt();
    profile.options.noSubsampling = m_settings.value("noSubsampling", false).toBool();
    profile.options.progressive = m_settings.value("progressive", false).toBool();
    profile.options.grayscaleAsGray = m_settings.value("grayscale", true).toBool();
    profile.options.keepDpi = m_settings.value("dpi", true).toBool();
    profile.options.maxHeight = m_settings.value("maxHeight", 0).toInt();
    profile.options.toProjectDpi = m_settings.value("projectDpi", false).toBool();
    if (!profile.name.isEmpty()) {
      profiles.push_back(profile);
    }
  }
  m_settings.endArray();
  return profiles;
}

void ApplicationSettings::setComicProfiles(const std::vector<comic::Profile>& profiles) {
  m_settings.remove("comicBook/jpegProfiles");
  m_settings.beginWriteArray("comicBook/jpegProfiles");
  for (int i = 0; i < int(profiles.size()); ++i) {
    m_settings.setArrayIndex(i);
    const comic::Profile& profile = profiles[size_t(i)];
    m_settings.setValue("name", profile.name);
    m_settings.setValue("quality", profile.options.quality);
    m_settings.setValue("noSubsampling", profile.options.noSubsampling);
    m_settings.setValue("progressive", profile.options.progressive);
    m_settings.setValue("grayscale", profile.options.grayscaleAsGray);
    m_settings.setValue("dpi", profile.options.keepDpi);
    m_settings.setValue("maxHeight", profile.options.maxHeight);
    m_settings.setValue("projectDpi", profile.options.toProjectDpi);
  }
  m_settings.endArray();
}

QStringList ApplicationSettings::getRecentProjectPaths() {
  QStringList paths;
  const int count = m_settings.beginReadArray("project/recent");
  for (int i = 0; i < count; ++i) {
    m_settings.setArrayIndex(i);
    paths.push_back(m_settings.value("path").toString());
  }
  m_settings.endArray();
  return paths;
}

void ApplicationSettings::setRecentProjectPaths(const QStringList& paths) {
  // Drop the old entries first, so a shorter list leaves none behind.
  m_settings.remove("project/recent");
  m_settings.beginWriteArray("project/recent");
  for (int i = 0; i < paths.size(); ++i) {
    m_settings.setArrayIndex(i);
    m_settings.setValue("path", paths[i]);
  }
  m_settings.endArray();
}
