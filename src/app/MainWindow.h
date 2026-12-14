// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_APP_MAINWINDOW_H_
#define SCANTAILOR_APP_MAINWINDOW_H_

#include <QFrame>
#include <QMainWindow>
#include <QMargins>
#include <functional>

class PdfImportDialog;
#include <QElapsedTimer>
#include <QDateTime>
#include "ProjectInfoDialog.h"
#include "ComicBook.h"
#include <QObjectCleanupHandler>
#include <QPointer>
#include <QRect>
#include <QSizeF>
#include <QString>
#include <QTimer>
#include <boost/function.hpp>
#include <memory>
#include <set>
#include <vector>

#include "AbstractCommand.h"
#include "BackgroundTask.h"
#include "BeforeOrAfter.h"
#include "FilterResult.h"
#include "FilterUiInterface.h"
#include "NonCopyable.h"
#include "OutputFileNameGenerator.h"
#include "PageId.h"
#include "PageRange.h"
#include "PageView.h"
#include "ZoneSet.h"
#include "SelectedPage.h"
#include "StatusBarPanel.h"
#include "ThumbnailSequence.h"
#include "filters/output/ImageViewTab.h"
#include "ui_MainWindow.h"

class ComicBookExporter;
class ThumbnailLayoutControl;
struct ThumbnailListing;
class QLabel;
namespace output {
class FillZoneEditor;
class TabbedImageView;
}  // namespace output
class PagePreviewWindow;
class AbstractFilter;
class AbstractRelinker;
class ThumbnailPixmapCache;
class ProjectPages;
class PageSequence;
class StageSequence;
class PageOrderProvider;
class PageSelectionAccessor;
class FilterOptionsWidget;
class ProcessingIndicationWidget;
class ImageInfo;
class ImageViewBase;
class PageInfo;
class QStackedLayout;
class PageJobScheduler;
class ProjectSession;
class ProjectReader;
class DebugImages;
class ContentBoxPropagator;
class PageOrientationPropagator;
class ProjectCreationContext;
class ProjectOpeningContext;
class CompositeCacheDrivenTask;
class TabbedDebugImages;
class FixDpiDialog;
class OutOfMemoryDialog;
class QLineF;
class QRectF;
class QLayout;

class MainWindow : public QMainWindow, private FilterUiInterface, private Ui::MainWindow {
  DECLARE_NON_COPYABLE(MainWindow)

  Q_OBJECT
 public:
  // Check programs reach private state only through this class. It is defined in
  // MainWindowTestAccess.h, which production code never includes.
  class TestAccess;

  MainWindow();

  ~MainWindow() override;

  PageSequence allPages() const;

  std::set<PageId> selectedPages() const;

  std::vector<PageRange> selectedRanges() const;

 protected:
  bool eventFilter(QObject* obj, QEvent* ev) override;

  // Whether a plain wheel over this widget turns pages (page area or thumbnails).
  bool wheelTurnsPage(QWidget* widget) const;

  void closeEvent(QCloseEvent* event) override;

  void dragEnterEvent(QDragEnterEvent* event) override;

  void dropEvent(QDropEvent* event) override;

  void timerEvent(QTimerEvent* event) override;

  void changeEvent(QEvent* event) override;

 public slots:

  void openProject(const QString& projectFile);

 private:
  enum MainAreaAction { UPDATE_MAIN_AREA, CLEAR_MAIN_AREA };

 private slots:
  void scheduleFillExport(const PageId& page);

  void autoSaveProject();

  void editSelectedSourceImages();

  void goFirstPage();

  void goLastPage();

  void goNextPage();

  void goPrevPage();

  void goNextSelectedPage();

  void goPrevSelectedPage();

  void execGotoPageDialog();

  void goToPage(const PageId& pageId,
                ThumbnailSequence::SelectionAction selectionAction = ThumbnailSequence::RESET_SELECTION);

  void currentPageChanged(const PageInfo& pageInfo, const QRectF& thumbRect, ThumbnailSequence::SelectionFlags flags);

  void pageContextMenuRequested(const PageInfo& pageInfo, const QPoint& screenPos, bool selected);

  void pastLastPageContextMenuRequested(const QPoint& screenPos);

  void toggleTwoPageSpreadReadingOrder();

  void thumbViewFocusToggled(bool checked);

  void thumbViewScrolled();

  void filterSelectionChanged(const QItemSelection& selected);

  void switchFilter1();

  void switchFilter2();

  void switchFilter3();

  void switchFilter4();

  void switchFilter5();

  void switchFilter6();

  void pageOrderingChanged(int idx);

  void reloadRequested();

  void startBatchProcessing();

  void stopBatchProcessing(MainAreaAction mainArea = UPDATE_MAIN_AREA);

  void invalidateThumbnail(const PageId& pageId) override;

  void invalidateThumbnail(const PageInfo& pageInfo);

  void invalidateAllThumbnails() override;

  void showRelinkingDialog();

  void pageJobEnded(bool cancelled);

  void pageResult(const BackgroundTaskPtr& task, const FilterResultPtr& result);

  void renderAheadFinished(const PageId& page, const FilterResultPtr& result);

  void fillExportFinished(const PageId& page, const FilterResultPtr& result);

  void previewRenderFinished(const PageId& page, const FilterResultPtr& result);

  void batchCompleted();

  // A cancelled page task has ended; its page may have changed all the same.
  void droppedTaskEnded(const BackgroundTaskPtr& task);

  void debugToggled(bool enabled);

  void fixDpiDialogRequested();

  void fixedDpiSubmitted();

  void saveProjectTriggered();

  void saveProjectAsTriggered();

  void newProject();

  // File > Import PDF…: the pages become TIFF files, then New project opens with them.
  void importPdf();

  void newProjectCreated(ProjectCreationContext* context);

  void openProject();

  void projectOpened(ProjectOpeningContext* context);

  void closeProject();

  void openSettingsDialog();

  void openDefaultParamsDialog();

  void onSettingsChanged();

  void showAboutDialog();

  void handleOutOfMemorySituation();

  void reloadCurrentPage();

 private:
  class PageSelectionProviderImpl;

  enum SavePromptResult { SAVE, DONT_SAVE, CANCEL };

  using FilterPtr = std::shared_ptr<AbstractFilter>;

  static void removeWidgetsFromLayout(QLayout* layout);

  struct SavedMainAreaViewState {
    double zoom = 1.0;
    bool hasScrollNorm = false;
    double scrollNormX = 0.5;
    double scrollNormY = 0.5;
  };

  static ImageViewBase* findPrimaryImageView(QWidget* root);

  static void applySavedMainAreaViewState(ImageViewBase* view, const SavedMainAreaViewState& state);

  void scheduleSavedMainAreaViewStateRestore(const QPointer<ImageViewBase>& view);

  void setOptionsWidget(FilterOptionsWidget* widget, Ownership ownership) override;

  void setImageWidget(QWidget* widget,
                      Ownership ownership,
                      DebugImages* debugImages = nullptr,
                      bool overlay = false) override;

  std::shared_ptr<AbstractCommand<void>> relinkingDialogRequester() override;

  void switchToNewProject(const std::shared_ptr<ProjectPages>& pages,
                          const QString& outDir,
                          const QString& projectFilePath = QString(),
                          const ProjectReader* projectReader = nullptr);

  void updateThumbViewMinWidth();

  void setupThumbView();

  void showNewOpenProjectPanel();

  SavePromptResult promptProjectSave();

  std::shared_ptr<const PageOrderProvider> currentPageOrderProvider() const;

  void updateSortOptions();

  void resetThumbSequence(const std::shared_ptr<const PageOrderProvider>& pageOrderProvider,
                          ThumbnailSequence::SelectionAction selectionAction = ThumbnailSequence::RESET_SELECTION);

  void removeFilterOptionsWidget();

  void removeImageWidget();

  void updateProjectActions();

  bool isBatchProcessingInProgress() const;

  bool isProjectLoaded() const;

  bool isBelowSelectContent() const;

  bool isBelowSelectContent(int filterIdx) const;

  bool isBelowFixOrientation(int filterIdx) const;

  bool isOutputFilter() const;

  bool isOutputFilter(int filterIdx) const;

  PageView getCurrentView() const;

  void updateMainArea();

  bool checkReadyForOutput(const PageId* ignore = nullptr) const;

  void loadPageInteractive(const PageInfo& page);

  void updateWindowTitle();

  bool closeProjectInteractive();

  void closeProjectWithoutSaving();

  bool saveProjectWithFeedback(const QString& projectFile);

  // Both return true only when the project file was written; the slots above forward to them.
  bool saveProject();

  bool saveProjectAs();

  QString chooseProjectFileToSave(const QString& projectDir);

  void showInsertFileDialog(BeforeOrAfter beforeOrAfter, const ImageId& existing);

  // Inserts image files before or after an existing page, keeping the files in name order.
  void insertFiles(BeforeOrAfter beforeOrAfter, const ImageId& existing, QStringList files);

  void showRemovePagesDialog(const std::set<PageId>& pages);

  void insertImage(const ImageInfo& newImage, BeforeOrAfter beforeOrAfter, ImageId existing);

  void removeFromProject(const std::set<PageId>& pages);

  void createBatchProcessingWidget();

  void performRelinking(const std::shared_ptr<AbstractRelinker>& relinker);

  PageSelectionAccessor newPageSelectionAccessor();

  void setDockWidgetsVisible(bool state);

  // Moves (and if needed shrinks) a restored window so that it fits its screen.
  void keepOnScreen();

  // Project info window (File > Project info).
  void showProjectInfo();
  void openPageAtStage(const PageId& page, int stage, bool fillZones);
  // exact=false reuses a known "unsaved" answer while the project file is unchanged (1.0.90):
  // the full test serializes the whole project, about 85 ms on a 900-page project.
  ProjectInfo collectProjectInfo(bool exact = true);
  bool clearEditingCache();
  void noteProjectInfoChanged();
  QPointer<ProjectInfoDialog> m_projectInfoDialog;
  QAction* m_projectInfoAction = nullptr;

  // Preview from the start (Tools > Preview from the start, Ctrl+Shift+P): the rendered pages
  // and the comic book covers, full screen, read only.
  void openPreview();
  void previewTone(const PageId& page, int direction);
  void startPreviewRender();
  void previewExitRequested(const PagePreviewWindow* preview);  // Esc: show the page behind the preview first
  void finishPreviewExit();
  void previewRenderChanged(const PageId& page);
  PageId m_previewExitPage;  // set while Preview waits for this page to show behind it
  // Preview (Tools > Preview, Ctrl+P): the Fill zones editor alone, full screen. The window
  // itself stays the main window; the menu, the status bar, the side panels, the tabs and the
  // preset bar are hidden, and Esc or Ctrl+P brings everything back as it was.
  struct FillScreenState {
    bool active = false;
    int stage = 0;                                  // the stage before
    output::ImageViewTab tab = output::TAB_OUTPUT;  // Output's tab before
    bool wasFullScreen = false;
    bool wasMaximized = false;
    QRect geometry;
    bool menuBar = true;
    bool statusBar = true;
    bool filterDock = true;
    bool thumbnailsDock = true;
    QFrame::Shape frameShape = QFrame::StyledPanel;
    QMargins margins;
  };
  void toggleFillScreen();
  void enterFillScreen();
  void leaveFillScreen();
  void setFullScreenPageBackground(bool black);
  void applyFillScreenChrome();  // hides or shows the tab bar and the preset bar of the page area
  void showFillScreenMessage(const QString& text);
  bool fillScreenEditorWantsEscape() const;
  output::FillZoneEditor* fillScreenEditor() const;
  output::TabbedImageView* outputTabs() const;
  FillScreenState m_fillScreen;
  QLabel* m_fillScreenMessage = nullptr;
  PageId m_fillScreenVisitPage;  // the page of the current visit; its zones on arrival draw no outlines
  ZoneSet m_fillScreenOldZones;
  QTimer m_fillScreenMessageTimer;
  QAction* m_previewAction = nullptr;
  QAction* m_previewFromStartAction = nullptr;
  QPointer<PagePreviewWindow> m_preview;
  std::vector<PageId> m_previewPending;  // pages whose tone changed, waiting to be rendered
  bool m_previewPageChanged = false;     // a tone change or a speck changed a page's output
  QAction* m_comicBookAction = nullptr;
  QAction* m_importPdfAction = nullptr;

  // The non-interactive part of Import PDF, after the file is chosen. Returns the folder the
  // pages were written to, or an empty string. dialogHook lets checks fill in the dialog.
  QString importPdfFile(const QString& pdfPath, const std::function<bool(PdfImportDialog&)>& dialogHook = nullptr);

  // Side panel widths, kept across sessions.
  void saveDockWidths();
  void restoreDockWidths();
  void applyPendingDockWidths();
  int m_pendingFiltersWidth = 0;
  int m_pendingThumbnailsWidth = 0;
  QElapsedTimer m_dockRestoreClock;

  void scaleThumbnails(int scaleFactor);

  void updateMaxLogicalThumbSize();

  void setupThumbnailLayoutControl();

  ThumbnailListing currentThumbnailListing() const;

  void restoreNaturalOrder();

  PageSequence currentPageSequence();

  void setupIcons();

  QComboBox* m_sizeFilter = nullptr;
  QWidget* m_sizeFilterRow = nullptr;
  QWidget* m_sortOrderRow = nullptr;
  bool updateSizeFilterCounts();
  void refreshPageFilter();
  bool isWhiteOnBlackPage(const PageId& pageId) const;
  bool pageInSizeFilter(const PageId& pageId) const;
  bool pageSizeFilterAvailable() const;
  QSizeF m_maxLogicalThumbSize;
  // Declared before the thumbnail list and the scheduler, so it is destroyed after them.
  std::unique_ptr<ProjectSession> m_session;
  std::unique_ptr<ThumbnailSequence> m_thumbSequence;
  ThumbnailLayoutControl* m_thumbLayout = nullptr;  // a child of the window
  std::unique_ptr<PageJobScheduler> m_scheduler;
  // Tools > Create comic book file: the dialog and the Process pages loop.
  std::unique_ptr<ComicBookExporter> m_comicExporter;
  QStackedLayout* m_imageFrameLayout;
  QStackedLayout* m_optionsFrameLayout;
  QPointer<FilterOptionsWidget> m_optionsWidget;
  QObject* m_widthFollower = nullptr;                  // keeps the side panel as wide as its widest stage (1.0.73)
  class ThumbnailDragDrop* m_thumbDragDrop = nullptr;  // thumbnails drag and drop (1.0.81)
  QPointer<FixDpiDialog> m_fixDpiDialog;
  std::unique_ptr<TabbedDebugImages> m_tabbedDebugImages;
  std::unique_ptr<ContentBoxPropagator> m_contentBoxPropagator;
  std::unique_ptr<PageOrientationPropagator> m_pageOrientationPropagator;
  std::unique_ptr<QWidget> m_batchProcessingWidget;
  std::unique_ptr<ProcessingIndicationWidget> m_processingIndicationWidget;
  boost::function<bool()> m_checkBeepWhenFinished;
  PageId m_lastRequestedPage;
  int m_navigationDirection = 1;
  int m_wheelPageRemainder = 0;
  QElapsedTimer m_wheelPageClock;
  // Fill Zones render-ahead: the next page in the paging direction, processed in the
  // background exactly as a visit would process it. Its result is never displayed.
  void cancelRenderAhead();
  void renderAheadOrPrefetch();
  // Direct connections only: a queued one would let the scheduler continue the batch before the
  // window has handled the result.
  void connectScheduler();
  // Fill Zones background export: after fill edits settle, the current page is processed in
  // the background as a visit would (writing its output), so returning to Output only loads it.
  PageId m_fillExportPage;
  QTimer m_fillExportTimer;
  void connectFillExport();
  void startFillExport();
  void cancelFillExport();
  QObjectCleanupHandler m_optionsWidgetCleanup;
  QObjectCleanupHandler m_imageWidgetCleanup;
  std::unique_ptr<OutOfMemoryDialog> m_outOfMemoryDialog;
  int m_curFilter;
  SavedMainAreaViewState m_savedMainAreaViewState;
  int m_ignoreSelectionChanges;
  // Home/End follow the first/last page of a sorted list (1.0.77).
  void startEdgeFollow(bool last, const PageId& page);
  void continueEdgeFollow();
  bool m_edgeFollowLast = true;
  PageId m_edgeFollowPage;
  int m_edgeFollowLeft = 0;
  int m_ignorePageOrderingChanges;
  bool m_debug;
  bool m_closing;
  bool m_projectDropPending = false;
  // Checks only (MainWindow::TestAccess): replaces the Save As file picker. Empty in the real app.
  std::function<QString(const QString&)> m_projectFileChooser;
  StatusBarPanel* m_statusBarPanel;
  QActionGroup* m_unitsMenuActionGroup;
  QTimer m_maxLogicalThumbSizeUpdater;
  QTimer m_sceneItemsPosUpdater;
  QTimer m_thumbMinWidthUpdater;
};


#endif  // ifndef SCANTAILOR_APP_MAINWINDOW_H_
