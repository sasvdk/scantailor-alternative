// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_MAINWINDOWTESTACCESS_H_
#define SCANTAILOR_APP_MAINWINDOWTESTACCESS_H_

// Included only by check programs (src/app/checks and *Checks.cpp). The one definition of
// MainWindow::TestAccess: every private member of MainWindow that a check needs is reached here.
// Widgets and actions that have an object name are not here: use scenario::child<T>(window, "name").

#include <QPointer>
#include <functional>
#include <memory>
#include <set>
#include <vector>

#include "ComicBookExporter.h"
#include "FilterOptionsWidget.h"
#include "ImageViewBase.h"
#include "MainWindow.h"
#include "PageJobScheduler.h"
#include "PageOrderProvider.h"
#include "PagePreviewWindow.h"
#include "PageSelectionAccessor.h"
#include "PdfImportDialog.h"
#include "ProcessingIndicationWidget.h"
#include "ProjectSession.h"
#include "ThumbnailDragDrop.h"
#include "filters/output/editing/FillZoneEditor.h"
#include "filters/output/editing/TabbedImageView.h"

class MainWindow::TestAccess {
 public:
  // Parts. They return references; a check must not reset or move what they refer to.
  static ProjectSession& session(MainWindow& window) { return *window.m_session; }
  static PageJobScheduler& scheduler(MainWindow& window) { return *window.m_scheduler; }
  static ThumbnailSequence& thumbnails(MainWindow& window) { return *window.m_thumbSequence; }
  static ComicBookExporter& comicExporter(MainWindow& window) { return *window.m_comicExporter; }
  static ThumbnailDragDrop* thumbDragDrop(MainWindow& window) { return window.m_thumbDragDrop; }
  static PagePreviewWindow* preview(MainWindow& window) { return window.m_preview.data(); }
  static ProcessingIndicationWidget& processingIndicator(MainWindow& window) {
    return *window.m_processingIndicationWidget;
  }
  static QStackedLayout& imageFrameLayout(MainWindow& window) { return *window.m_imageFrameLayout; }
  static FilterOptionsWidget* optionsWidget(MainWindow& window) { return window.m_optionsWidget.data(); }
  static StatusBarPanel& statusBarPanel(MainWindow& window) { return *window.m_statusBarPanel; }
  // The "Files to insert" chooser of "Insert here…" past the last page. Modal: returns when it is closed.
  static void showInsertFileDialog(MainWindow& window) { window.showInsertFileDialog(BEFORE, ImageId()); }
  static QWidget* sizeFilterRow(MainWindow& window) { return window.m_sizeFilterRow; }
  static ProjectInfoDialog* projectInfoDialog(MainWindow& window) { return window.m_projectInfoDialog.data(); }

  // Navigation. The stage number of switchStage is 1 to 6 (Ctrl+1 to Ctrl+6); currentStageIndex is the
  // zero-based index of the filter (m_curFilter), so stage 4 gives index 3.
  static void goToPage(MainWindow& window, const PageId& page) { window.goToPage(page); }
  static void goNextPage(MainWindow& window) { window.goNextPage(); }
  static void goPrevPage(MainWindow& window) { window.goPrevPage(); }
  static void goPrevSelectedPage(MainWindow& window) { window.goPrevSelectedPage(); }
  static void switchStage(MainWindow& window, int stage) {
    switch (stage) {
      case 1:
        window.switchFilter1();
        break;
      case 2:
        window.switchFilter2();
        break;
      case 3:
        window.switchFilter3();
        break;
      case 4:
        window.switchFilter4();
        break;
      case 5:
        window.switchFilter5();
        break;
      case 6:
        window.switchFilter6();
        break;
      default:
        break;
    }
  }
  static int currentStageIndex(const MainWindow& window) { return window.m_curFilter; }
  static void setCurrentStageIndex(MainWindow& window, int index) { window.m_curFilter = index; }
  static int navigationDirection(const MainWindow& window) { return window.m_navigationDirection; }
  static PageView currentView(const MainWindow& window) { return window.getCurrentView(); }

  // Project.
  static void closeWithoutSaving(MainWindow& window) { window.closeProjectWithoutSaving(); }
  static bool save(MainWindow& window, const QString& path) { return window.saveProjectWithFeedback(path); }
  static void setProjectFileChooser(MainWindow& window, std::function<QString(const QString&)> chooser) {
    window.m_projectFileChooser = std::move(chooser);
  }
  // File > Close path: true when the project is closed, false when it stays (Cancel, or the save failed).
  static bool closeInteractive(MainWindow& window) { return window.closeProjectInteractive(); }
  static bool isProjectLoaded(const MainWindow& window) { return window.isProjectLoaded(); }
  static void insertFiles(MainWindow& window, BeforeOrAfter where, const ImageId& existing, QStringList files) {
    window.insertFiles(where, existing, std::move(files));
  }
  static void removeFromProject(MainWindow& window, const std::set<PageId>& pages) { window.removeFromProject(pages); }
  static void reload(MainWindow& window) { window.reloadRequested(); }
  static QString importPdf(MainWindow& window,
                           const QString& pdfPath,
                           const std::function<bool(PdfImportDialog&)>& dialogHook) {
    return window.importPdfFile(pdfPath, dialogHook);
  }
  static bool clearEditingCache(MainWindow& window) { return window.clearEditingCache(); }
  static ProjectInfo projectInfo(MainWindow& window, bool exact = true) { return window.collectProjectInfo(exact); }
  static bool projectDropPending(const MainWindow& window) { return window.m_projectDropPending; }
  static PageSelectionAccessor newPageSelectionAccessor(MainWindow& window) {
    return window.newPageSelectionAccessor();
  }

  // Batch.
  static void startBatch(MainWindow& window) { window.startBatchProcessing(); }
  static void stopBatch(MainWindow& window) { window.stopBatchProcessing(); }
  static bool batchInProgress(const MainWindow& window) { return window.isBatchProcessingInProgress(); }

  // Main area. setImageWidget hides the private ownership enum.
  static void setImageWidget(MainWindow& window,
                             QWidget* widget,
                             bool transferOwnership,
                             DebugImages* debugImages = nullptr,
                             bool overlay = false) {
    window.setImageWidget(widget, transferOwnership ? TRANSFER_OWNERSHIP : KEEP_OWNERSHIP, debugImages, overlay);
  }
  static void updateMainArea(MainWindow& window) { window.updateMainArea(); }
  static ImageViewBase* primaryImageView(QWidget* root) { return MainWindow::findPrimaryImageView(root); }
  static output::TabbedImageView* outputTabs(const MainWindow& window) { return window.outputTabs(); }

  // Fill screen (Tools > Preview).
  static bool fillScreenActive(const MainWindow& window) { return window.m_fillScreen.active; }
  static output::FillZoneEditor* fillScreenEditor(const MainWindow& window) { return window.fillScreenEditor(); }
  static QLabel* fillScreenMessage(const MainWindow& window) { return window.m_fillScreenMessage; }
  static const std::vector<PageId>& previewPending(const MainWindow& window) { return window.m_previewPending; }
  static void setPreviewPending(MainWindow& window, std::vector<PageId> pages) {
    window.m_previewPending = std::move(pages);
  }
  static void startPreviewRender(MainWindow& window) { window.startPreviewRender(); }
  static const PageId& fillExportPage(const MainWindow& window) { return window.m_fillExportPage; }

  // Thumbnails.
  static void updateThumbViewMinWidth(MainWindow& window) { window.updateThumbViewMinWidth(); }
  static QSizeF maxLogicalThumbSize(const MainWindow& window) { return window.m_maxLogicalThumbSize; }
  static void invalidateAllThumbnails(MainWindow& window) { window.invalidateAllThumbnails(); }
  static std::shared_ptr<const PageOrderProvider> pageOrderProvider(const MainWindow& window) {
    return window.currentPageOrderProvider();
  }
  static void resetThumbnails(MainWindow& window,
                              const std::shared_ptr<const PageOrderProvider>& provider,
                              ThumbnailSequence::SelectionAction selection = ThumbnailSequence::RESET_SELECTION) {
    window.resetThumbSequence(provider, selection);
  }
  static void pageOrderingChanged(MainWindow& window, int index) { window.pageOrderingChanged(index); }

  // Window.
  static void keepOnScreen(MainWindow& window) { window.keepOnScreen(); }
  static bool wheelTurnsPage(MainWindow& window, QWidget* widget) { return window.wheelTurnsPage(widget); }
  static bool debugEnabled(const MainWindow& window) { return window.m_debug; }
  static void setDebugEnabled(MainWindow& window, bool enabled) { window.m_debug = enabled; }
  static void showAboutDialog(MainWindow& window) { window.showAboutDialog(); }
};

#endif  // SCANTAILOR_APP_MAINWINDOWTESTACCESS_H_
