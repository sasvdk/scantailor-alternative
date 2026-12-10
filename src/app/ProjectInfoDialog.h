#ifndef SCANTAILOR_APP_PROJECTINFODIALOG_H_
#define SCANTAILOR_APP_PROJECTINFODIALOG_H_

#include <QDateTime>
#include <QDialog>
#include <QElapsedTimer>
#include <QMap>
#include <QPointer>
#include <QSizeF>
#include <QStringList>
#include <QTimer>
#include <array>
#include <functional>

class QLabel;
class QFrame;
class QProgressBar;
class QPushButton;
class QVBoxLayout;

// Everything the Project info window shows, gathered by MainWindow in one pass.
struct ProjectInfo {
  QString projectFile;            // empty: not saved yet
  QString projectName;
  QDateTime created;              // when the project was begun
  bool createdEstimated = false;  // older project: estimated from its files
  QDateTime lastSaved;
  bool unsaved = false;

  QStringList sourceFolders;  // distinct folders of the scans, most used first
  int scanFiles = 0;
  QMap<QString, int> fileTypes;  // "JPG" -> count
  qint64 scanBytes = 0;
  QMap<int, int> scanDpi;  // dpi -> files
  QStringList missingScans;
  int pages = 0;

  QString outputDir;
  int outputExported = 0;  // pages with an output file
  int outputCurrent = -1;  // pages whose output is up to date; -1 when not known
  QSizeF pageSizeMM;
  QMap<int, int> outputDpi;  // dpi -> pages

  std::array<int, 6> stageDone{};  // pages processed per stage

  QMap<QString, int> modes;  // output mode name -> pages
  int backgroundPages = 0;
  QStringList backgroundFiles;
  QStringList missingBackgrounds;
  int fillZonePages = 0;
  QStringList presets;
  int sizeIncluded = 0;
  int sizeExcluded = 0;
};

/**
 * The Project info window (File > Project info, Ctrl+I): a non-modal window with the project's
 * files, output and progress. Values that change while you work update live (MainWindow calls
 * scheduleRefresh()); folder sizes are measured in the background when the window opens and on
 * Refresh.
 */
class ProjectInfoDialog : public QDialog {
  Q_OBJECT
 public:
  struct Actions {
    std::function<ProjectInfo(bool exact)> collect;  // exact: run the full unsaved-changes test (1.0.90)
    std::function<void()> relink;
    std::function<bool()> clearEditingCache;  // false when it cannot run now
  };

  ProjectInfoDialog(QWidget* parent, Actions actions);

  // Collect the live values again soon (debounced); folder sizes are kept.
  void scheduleRefresh();
  // Collect everything again now, folder sizes included.
  void refreshAll();

  const ProjectInfo& info() const { return m_info; }
  QString summaryText() const;
  bool diskMeasured() const { return m_diskMeasured; }

 protected:
  void showEvent(QShowEvent* event) override;

 private:
  struct DiskInfo {
    qint64 outputBytes = 0, editingCacheBytes = 0, thumbnailBytes = 0, freeBytes = -1;
    QString drive;
  };

  void build();
  void refreshLive(bool exact = true);
  void measureDisk();
  void diskMeasuredResult(quint64 generation, const DiskInfo& disk);
  void updateDiskLabels();
  void updateAgeLabel();
  void pathRow(QVBoxLayout* into, const QString& label, QLabel** value, const QString& what, bool isFile);
  QLabel* valueRow(QVBoxLayout* into, const QString& label, QWidget* trailing = nullptr);
  QLabel* sectionTitle(const QString& text, QVBoxLayout* into);
  QColor accent() const;
  QColor muted() const;

  Actions m_actions;
  ProjectInfo m_info;
  DiskInfo m_disk;
  bool m_diskMeasured = false;
  quint64 m_diskGeneration = 0;
  QElapsedTimer m_diskAge;
  QTimer m_refreshTimer, m_ageTimer;

  QLabel *m_title = nullptr, *m_summary = nullptr, *m_live = nullptr;
  QFrame* m_warnings = nullptr;
  QLabel* m_warningText = nullptr;
  QPushButton* m_relinkButton = nullptr;
  QLabel *m_projectFile = nullptr, *m_begun = nullptr, *m_lastSaved = nullptr;
  QLabel *m_sourceFolder = nullptr, *m_scans = nullptr, *m_pages = nullptr, *m_resolution = nullptr;
  QLabel *m_outputFolder = nullptr, *m_exported = nullptr, *m_pageSize = nullptr, *m_onDisk = nullptr;
  QPushButton* m_clearCache = nullptr;
  std::array<QProgressBar*, 6> m_stageBars{};
  std::array<QLabel*, 6> m_stageCounts{};
  QLabel *m_modes = nullptr, *m_background = nullptr, *m_fillZones = nullptr, *m_sizeFrom = nullptr;
  QLabel* m_age = nullptr;
};

#endif  // SCANTAILOR_APP_PROJECTINFODIALOG_H_
