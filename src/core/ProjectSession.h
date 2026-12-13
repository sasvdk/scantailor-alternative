// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_PROJECTSESSION_H_
#define SCANTAILOR_CORE_PROJECTSESSION_H_

#include <QDateTime>
#include <QObject>
#include <QString>
#include <QTimer>
#include <Qt>
#include <memory>
#include <set>
#include <vector>

#include "BackgroundTask.h"
#include "BeforeOrAfter.h"
#include "ComicBook.h"
#include "ImageId.h"
#include "NonCopyable.h"
#include "OutputFileNameGenerator.h"
#include "PageId.h"
#include "PageInfo.h"
#include "PageProblems.h"
#include "PageSelectionAccessor.h"
#include "PageView.h"
#include "PartialProjectGuard.h"
#include "RelinkablePath.h"
#include "SelectedPage.h"

class AbstractRelinker;
class CompositeCacheDrivenTask;
class ImageInfo;
class PageSequence;
class ProjectPages;
class ProjectReader;
class ProjectWriter;
class StageSequence;
class ThumbnailPixmapCache;

// The open project: its pages, stages, output file names, thumbnail cache, project file and the
// values saved with it, and the operations that change several of them together.
class ProjectSession : public QObject {
  Q_OBJECT
  DECLARE_NON_COPYABLE(ProjectSession)

 public:
  enum class CloseCheck { Unchanged, Changed, BackupFailed };

  explicit ProjectSession(const PageSelectionAccessor& pageSelectionAccessor, QObject* parent = nullptr);
  ~ProjectSession() override;

  // Replaces the open project. An empty outDir: no project. reader: null for a new project.
  void replace(const std::shared_ptr<ProjectPages>& pages,
               const QString& outDir,
               const QString& projectFile,
               const ProjectReader* reader);

  bool isLoaded() const;
  const std::shared_ptr<ProjectPages>& pages() const;
  const std::shared_ptr<StageSequence>& stages() const;
  const OutputFileNameGenerator& fileNames() const;
  const std::shared_ptr<ThumbnailPixmapCache>& thumbnailCache() const;
  const QString& projectFile() const;
  void setProjectFile(const QString& projectFile);
  const SelectedPage& selectedPage() const;
  void setSelectedPage(const PageId& page, PageView view);
  const QDateTime& created() const;
  void setCreated(const QDateTime& created);
  const comic::Settings& comicBook() const;
  // Backgrounds, cover files and the comic folder: what the Relink window lists besides scans and the output folder.
  std::vector<RelinkablePath> otherRelinkablePaths() const;

  // Set when the project was opened with records left out (see ProjectReader::skippedRecords); the file stays
  // untouched by autosave and the first Save to it asks first.
  PartialProjectGuard& saveGuard() { return m_saveGuard; }
  const PartialProjectGuard& saveGuard() const { return m_saveGuard; }
  void setComicBook(const comic::Settings& settings);

  // The page task chain up to stage lastFilterIdx (was MainWindow::createCompositeTask).
  BackgroundTaskPtr createPageTask(const PageInfo& page, int lastFilterIdx, bool batch, bool debug) const;
  // The read-only chain that reports readiness (was createCompositeCacheDrivenTask).
  std::shared_ptr<CompositeCacheDrivenTask> createReadinessCheck(int lastFilterIdx) const;

  // The page failures of this session (not saved in the project). Every result of a page job goes through
  // noteResult, the one place that decides what a result means for them. lastStage: the stage a result
  // without a filter is blamed on.
  PageProblems& problems() { return m_problems; }
  const PageProblems& problems() const { return m_problems; }
  void noteResult(const PageId& page, const FilterResultPtr& result, int lastStage);
  void noteTaskResult(const BackgroundTask& task, const FilterResultPtr& result);

  // Writes the project file through ProjectWriter. False: not written (logged).
  bool save(const QString& projectFile) const;
  // Whether saving would change the project file. exact=false reuses the last answer while the
  // project file is unchanged (1.0.90).
  bool hasUnsavedChanges(bool exact);
  // Closing a saved project: writes "Backup.<name>" next to it and compares. Unchanged and
  // BackupFailed remove the backup; Changed keeps it for replaceProjectFileWithBackup.
  CloseCheck checkBeforeClose();
  bool replaceProjectFileWithBackup() const;
  void discardBackup() const;
  // Byte comparison of two files (was MainWindow::compareFiles); false when one cannot be read.
  static bool sameFileContents(const QString& path1, const QString& path2);

  // Edits that keep pages and output names in step. The pages come back in the order
  // ProjectPages::insertImage returns them.
  std::vector<PageInfo> insertImage(const ImageInfo& image,
                                    BeforeOrAfter beforeOrAfter,
                                    const ImageId& existing,
                                    PageView view);
  void setLayoutDirection(Qt::LayoutDirection direction);
  void relink(const AbstractRelinker& relinker);
  // Deletes the output files STA wrote for these pages; files changed since stay (1.0.100).
  void eraseOutputFiles(const std::set<PageId>& pages) const;
  // Deletes STA's editing cache folders; anything else there stays and is logged.
  void clearEditingCache() const;

  // Starts the 60-second autosave timer unless it runs.
  void scheduleAutoSave();

  // Check programs reach private state only through this class (ProjectSessionTestAccess.h).
  class TestAccess;

 signals:
  // The autosave timer ran out, the project has a file and autosave is on.
  void autoSaveDue();

 private:
  std::unique_ptr<ProjectWriter> newWriter() const;
  QString backupFilePath() const;
  void registerFiles(const PageSequence& pages);  // was updateDisambiguationRecords
  void autoSaveTimedOut();
  void guardPartialProject(const QString& projectFile, const ProjectReader* reader);

  PageSelectionAccessor m_pageSelectionAccessor;
  std::shared_ptr<ProjectPages> m_pages;
  std::shared_ptr<StageSequence> m_stages;
  OutputFileNameGenerator m_fileNames;
  std::shared_ptr<ThumbnailPixmapCache> m_thumbnailCache;
  QString m_projectFile;
  SelectedPage m_selectedPage;
  QDateTime m_created;  // when the project was begun, if known
  comic::Settings m_comicBook;
  PageProblems m_problems;
  bool m_knownUnsaved = false;  // the last full test found unsaved changes (1.0.90)
  QString m_knownUnsavedFile;
  QDateTime m_knownUnsavedStamp;
  PartialProjectGuard m_saveGuard;
  QTimer m_autoSaveTimer;
};

#endif  // SCANTAILOR_CORE_PROJECTSESSION_H_
