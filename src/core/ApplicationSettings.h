// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_CORE_APPLICATIONSETTINGS_H_
#define SCANTAILOR_CORE_APPLICATIONSETTINGS_H_


#include <foundation/NonCopyable.h>

#include <QByteArray>
#include <QSettings>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <vector>

namespace comic {
struct Settings;
struct Profile;
}  // namespace comic

// The layouts of the thumbnail list, in the order the toolbar button steps through them.
enum class ThumbnailLayout { OneColumn, FacingPages, Grid };

class ApplicationSettings {
  DECLARE_NON_COPYABLE(ApplicationSettings)
 private:
  ApplicationSettings();

 public:
  static ApplicationSettings& getInstance();


  QString getColorScheme() const;

  void setColorScheme(const QString& scheme);

  bool isAutoSaveProjectEnabled() const;

  void setAutoSaveProjectEnabled(bool enabled);

  QString getImageEditor() const;
  void setImageEditor(const QString& path);

  // Settings > Miscellaneous > Experimental features: the Output stage's Level presets panel.
  bool isLevelPresetsEnabled() const;
  void setLevelPresetsEnabled(bool enabled);

  int getTiffBwCompression() const;

  void setTiffBwCompression(int compression);

  int getTiffColorCompression() const;

  void setTiffColorCompression(int compression);

  bool isBlackOnWhiteDetectionEnabled() const;

  void setBlackOnWhiteDetectionEnabled(bool enabled);

  bool isBlackOnWhiteDetectionOutputEnabled() const;

  void setBlackOnWhiteDetectionOutputEnabled(bool enabled);

  bool isHighlightDeviationEnabled() const;

  void setHighlightDeviationEnabled(bool enabled);

  double getDeskewDeviationCoef() const;

  void setDeskewDeviationCoef(double value);

  double getDeskewDeviationThreshold() const;

  void setDeskewDeviationThreshold(double value);

  double getSelectContentDeviationCoef() const;

  void setSelectContentDeviationCoef(double value);

  double getSelectContentDeviationThreshold() const;

  void setSelectContentDeviationThreshold(double value);

  double getMarginsDeviationCoef() const;

  void setMarginsDeviationCoef(double value);

  double getMarginsDeviationThreshold() const;

  void setMarginsDeviationThreshold(double value);

  QSize getThumbnailQuality() const;

  void setThumbnailQuality(const QSize& quality);

  QSizeF getMaxLogicalThumbnailSize() const;

  void setMaxLogicalThumbnailSize(const QSizeF& size);

  // How the thumbnail list lays pages out. The default is the grid. A settings file from before the list
  // had three layouts holds only the old on/off key (single column or grid); that counts until a layout is
  // stored under the new key.
  ThumbnailLayout thumbnailLayout() const;

  void setThumbnailLayout(ThumbnailLayout layout);

  QString getLanguage() const;

  void setLanguage(const QString& language);

  QString getUnits() const;

  void setUnits(const QString& units);

  QString getCurrentProfile() const;

  void setCurrentProfile(const QString& profile);

  bool isCancelingSelectionQuestionEnabled();

  void setCancelingSelectionQuestionEnabled(bool enabled);

  /** Default zone creation mode: 0=polygonal (Z), 1=lasso (X), 2=rectangular (C). Issue #15. */
  int getDefaultZoneCreationMode() const;

  void setDefaultZoneCreationMode(int mode);

  /** Show center guides in Output view. Issue #82. */
  bool isOutputShowGuidesEnabled() const;

  void setOutputShowGuidesEnabled(bool enabled);

  // The keys below are not under "settings/": they are the names earlier builds wrote, kept so that
  // existing settings files keep working.

  // The settings file; the log file lives next to it.
  QString settingsFilePath() const;

  // Main window. A first run has no stored value, which counts as "not normal" (the window starts maximized).
  bool wasMainWindowNormal() const;
  void setMainWindowMaximized(bool maximized);
  QByteArray getMainWindowNonMaximizedGeometry() const;
  void setMainWindowNonMaximizedGeometry(const QByteArray& geometry);
  int getFiltersPanelWidth() const;
  void setFiltersPanelWidth(int width);
  int getThumbnailsPanelWidth() const;
  void setThumbnailsPanelWidth(int width);
  // The widest stage panel seen; panelId names the language and the build ("<locale>/<version>").
  int getStagePanelWidth(const QString& panelId) const;
  void setStagePanelWidth(const QString& panelId, int width);

  // Command that runs when a batch finishes; an empty string means a beep.
  QString getExternalAlarmCommand(const QString& defaultCommand) const;

  // Folders the file dialogs start in.
  QString getLastProjectDir() const;
  void setLastProjectDir(const QString& dir);
  QString getPdfImportDir() const;
  void setPdfImportDir(const QString& dir);
  QString getLastInputDir() const;
  void setLastInputDir(const QString& dir);

  // The thread count of batch processing; no stored value means all processors.
  int getBatchProcessingThreads(int defaultThreads) const;
  void setBatchProcessingThreads(int threads);
  void resetBatchProcessingThreads();

  // Section state of the side panels; the value is null when nothing was stored.
  QVariant getSectionChecked(const QString& sectionName) const;
  void setSectionChecked(const QString& sectionName, bool checked);
  QVariant getSectionCollapsed(const QString& sectionName) const;
  void setSectionCollapsed(const QString& sectionName, bool collapsed);
  void removeSectionState(const QString& sectionName);
  // The Output panel starts two sections collapsed, once.
  bool isOutputSectionsCollapsedByDefaultApplied() const;
  void setOutputSectionsCollapsedByDefaultApplied(bool applied);

  // Margins: whether the left/right and top/bottom fields move together.
  bool isMarginsLeftRightLinked() const;
  void setMarginsLeftRightLinked(bool linked);
  bool isMarginsTopBottomLinked() const;
  void setMarginsTopBottomLinked(bool linked);

  // Fill zones: whether new zones get a texture.
  bool isTexturedNewZonesEnabled() const;
  void setTexturedNewZonesEnabled(bool enabled);

  // Comic book export: the defaults for new projects and the named JPG profiles (stored as an array).
  comic::Settings getComicDefaults() const;
  void setComicDefaults(const comic::Settings& defaults);
  std::vector<comic::Profile> getComicProfiles();
  void setComicProfiles(const std::vector<comic::Profile>& profiles);

  // The recent project list (stored as an array of "path" entries).
  QStringList getRecentProjectPaths();
  void setRecentProjectPaths(const QStringList& paths);

 private:
  static inline QString getKey(const QString& keyName);

  static const QString DEFAULT_COLOR_SCHEME;
  static const bool DEFAULT_AUTO_SAVE_PROJECT;
  static const int DEFAULT_TIFF_BW_COMPRESSION;
  static const int DEFAULT_TIFF_COLOR_COMPRESSION;
  static const bool DEFAULT_BLACK_ON_WHITE_DETECTION;
  static const bool DEFAULT_BLACK_ON_WHITE_DETECTION_OUTPUT;
  static const bool DEFAULT_HIGHLIGHT_DEVIATION;
  static const double DEFAULT_DESKEW_DEVIATION_COEF;
  static const double DEFAULT_DESKEW_DEVIATION_THRESHOLD;
  static const double DEFAULT_SELECT_CONTENT_DEVIATION_COEF;
  static const double DEFAULT_SELECT_CONTENT_DEVIATION_THRESHOLD;
  static const double DEFAULT_MARGINS_DEVIATION_COEF;
  static const double DEFAULT_MARGINS_DEVIATION_THRESHOLD;
  static const QSize DEFAULT_THUMBNAIL_QUALITY;
  static const QSizeF DEFAULT_MAX_LOGICAL_THUMBNAIL_SIZE;
  static const QString DEFAULT_LANGUAGE;
  static const QString DEFAULT_UNITS;
  static const QString DEFAULT_PROFILE;
  static const bool DEFAULT_SHOW_CANCELING_SELECTION_QUESTION;

  static const QString ROOT_KEY;
  static const QString AUTO_SAVE_PROJECT_KEY;
  static const QString COLOR_SCHEME_KEY;
  static const QString TIFF_BW_COMPRESSION_KEY;
  static const QString TIFF_COLOR_COMPRESSION_KEY;
  static const QString BLACK_ON_WHITE_DETECTION_KEY;
  static const QString BLACK_ON_WHITE_DETECTION_OUTPUT_KEY;
  static const QString HIGHLIGHT_DEVIATION_KEY;
  static const QString DESKEW_DEVIATION_COEF_KEY;
  static const QString DESKEW_DEVIATION_THRESHOLD_KEY;
  static const QString SELECT_CONTENT_DEVIATION_COEF_KEY;
  static const QString SELECT_CONTENT_DEVIATION_THRESHOLD_KEY;
  static const QString MARGINS_DEVIATION_COEF_KEY;
  static const QString MARGINS_DEVIATION_THRESHOLD_KEY;
  static const QString THUMBNAIL_QUALITY_KEY;
  static const QString MAX_LOGICAL_THUMBNAIL_SIZE_KEY;
  static const QString THUMBNAIL_LAYOUT_KEY;
  static const QString LEGACY_SINGLE_COLUMN_THUMBNAIL_DISPLAY_KEY;
  static const QString LANGUAGE_KEY;
  static const QString UNITS_KEY;
  static const QString CURRENT_PROFILE_KEY;
  static const QString SHOW_CANCELING_SELECTION_QUESTION_KEY;
  static const QString DEFAULT_ZONE_CREATION_MODE_KEY;
  static const QString OUTPUT_SHOW_GUIDES_KEY;

  static const int DEFAULT_ZONE_CREATION_MODE;  // 0 = polygonal
  static const bool DEFAULT_OUTPUT_SHOW_GUIDES;

  QSettings m_settings;
};


#endif  // SCANTAILOR_CORE_APPLICATIONSETTINGS_H_
