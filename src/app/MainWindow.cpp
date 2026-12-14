#include <QScopeGuard>
#include "filters/output/CacheDrivenTask.h"
#include "ImageLoader.h"
#include "SourceImageOpener.h"
#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "MainWindow.h"
#include "ThumbnailDragDrop.h"
#include <QLabel>
#include <QStylePainter>
#include <QStyleOptionComboBox>
#include <QLineEdit>
#include <QAbstractSpinBox>
#include <QAbstractSlider>
#include <QComboBox>
#include <QWheelEvent>
#include <QScreen>
#include <algorithm>
#include <vector>
#include <QGraphicsScene>
#include <QGuiApplication>
#include <QTextEdit>

#include <core/ApplicationSettings.h>
#include <core/ImageSettings.h>
#include <core/IconProvider.h>

#include <QActionGroup>
#include <QDir>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QMenu>
#include <QMessageBox>
#include <QResource>
#include <QScrollArea>
#include <QScrollBar>
#include <QSortFilterProxyModel>
#include <QStackedLayout>
#include <QStatusBar>
#include <QTabBar>
#include <QMenuBar>
#include <QKeyEvent>
#include <QResizeEvent>
#include <QtWidgets/QInputDialog>
#include <boost/lambda/lambda.hpp>
#include <memory>

#include <QProgressDialog>
#include "AbstractRelinker.h"
#include "AppLog.h"
#include "Application.h"
#include "AutoRemovingFile.h"
#include "BasicImageView.h"
#include "BatchEndAlarm.h"
#include "ComicBookExporter.h"
#include "ContentBoxPropagator.h"
#include "DebugImageView.h"
#include "DebugImages.h"
#include "DefaultParamsDialog.h"
#include "ErrorWidget.h"
#include "FileChooserIcons.h"
#include "FilterOptionsWidget.h"
#include "FixDpiDialog.h"
#include "ImageFileTypes.h"
#include "ImageInfo.h"
#include "ImageMetadataLoader.h"
#include "ImageViewBase.h"
#include "LoadFileTask.h"
#include "LoadFilesStatusDialog.h"
#include "NewOpenProjectPanel.h"
#include "OutOfMemoryDialog.h"
#include "OutOfMemoryHandler.h"
#include "OutputSectionHeader.h"
#include "PageJobScheduler.h"
#include "PageOrientationPropagator.h"
#include "PagePreviewWindow.h"
#include "PageSelectionAccessor.h"
#include "PageSequence.h"
#include "PartialProjectPrompt.h"
#include "PdfImport.h"
#include "PdfImportDialog.h"
#include "ProcessingIndicationWidget.h"
#include "ProjectCreationContext.h"
#include "ProjectOpeningContext.h"
#include "ProjectPages.h"
#include "ProjectReader.h"
#include "ProjectSession.h"
#include "RecentProjects.h"
#include "RelinkingDialog.h"
#include "ScopedIncDec.h"
#include "SettingsDialog.h"
#include "SidePanelWidths.h"
#include "SkinnedButton.h"
#include "SmartFilenameOrdering.h"
#include "StageSequence.h"
#include "SystemLoadWidget.h"
#include "TabbedDebugImages.h"
#include "ThumbnailFactory.h"
#include "ThumbnailLayoutControl.h"
#include "UnitsProvider.h"
#include "Utils.h"
#include "WrappedToolTips.h"
#include "config.h"
#include "filters/deskew/CacheDrivenTask.h"
#include "filters/deskew/Params.h"
#include "filters/deskew/Settings.h"
#include "filters/deskew/Task.h"
#include "filters/fix_orientation/CacheDrivenTask.h"
#include "filters/fix_orientation/Task.h"
#include "filters/output/BatchMemoryEstimate.h"
#include "filters/output/CacheDrivenTask.h"
#include "filters/output/FillZoneComparator.h"
#include "filters/output/OutputCleanup.h"
#include "filters/output/OutputParams.h"
#include "filters/output/Params.h"
#include "filters/output/Settings.h"
#include "filters/output/Task.h"
#include "filters/output/editing/FillZoneEditor.h"
#include "filters/output/editing/TabbedImageView.h"
#include "filters/page_layout/CacheDrivenTask.h"
#include "filters/page_layout/Params.h"
#include "filters/page_layout/Settings.h"
#include "filters/page_layout/Task.h"
#include "filters/page_split/CacheDrivenTask.h"
#include "filters/page_split/Params.h"
#include "filters/page_split/Settings.h"
#include "filters/page_split/Task.h"
#include "filters/select_content/CacheDrivenTask.h"
#include "filters/select_content/Params.h"
#include "filters/select_content/Settings.h"
#include "filters/select_content/Task.h"
#include "ui_AboutDialog.h"
#include "ui_BatchProcessingLowerPanel.h"
#include "ui_RemovePagesDialog.h"
#include "version.h"

using namespace core;
namespace {
// The widest side panel seen, per language and build (1.0.73): a build with other texts measures again.
QString stagePanelWidthId() {
  return QStringLiteral("%1/%2").arg(static_cast<Application*>(qApp)->getCurrentLocale(), QString::fromUtf8(VERSION));
}

// Keeps a scroll area (horizontal scrolling off) at least as wide as its content, so the side
// panel cannot be made so narrow that controls such as "Apply to…" are cut off (1.0.40).
class ContentWidthFollower final : public QObject {
 public:
  explicit ContentWidthFollower(QScrollArea* area) : QObject(area), m_area(area) {
    if (area->widget())
      area->widget()->installEventFilter(this);
    schedule();
  }

  // 1.0.73: the content width the panel must not go below, whatever stage is shown: the widest of
  // the six stage panels, so the panel keeps one width when you switch stages. 0 = no floor.
  // remember() is told each new widest width, so the next start can begin with it.
  void setFloor(std::function<int()> floor, std::function<void(int)> remember) {
    m_floor = std::move(floor);
    m_remember = std::move(remember);
    m_widest = 0;
    schedule();
  }

  void schedule() {
    if (m_pending)
      return;
    m_pending = true;
    QTimer::singleShot(0, this, [this] {
      m_pending = false;
      QWidget* content = m_area->widget();
      if (!content || !content->layout())
        return;
      int contentWidth = content->layout()->totalMinimumSize().width();
      if (m_floor) {
        // Never narrower than any stage needs, nor than this panel was before (a page with a
        // longer text): the width only grows, so switching stages never makes it jump.
        const int floor = m_floor();
        if (floor > 0) {  // a stage panel is shown
          const int widest = std::max({m_widest, contentWidth, floor});
          if (widest > m_widest && m_remember)
            m_remember(widest);
          m_widest = widest;
        }
        contentWidth = std::max(contentWidth, m_widest);
      }
      const int need = contentWidth + m_area->verticalScrollBar()->sizeHint().width() + 2 * m_area->frameWidth();
      if (m_area->minimumWidth() != need)
        m_area->setMinimumWidth(need);
    });
  }

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override {
    if (event->type() == QEvent::LayoutRequest || event->type() == QEvent::Show)
      schedule();
    return QObject::eventFilter(watched, event);
  }

 private:
  QScrollArea* m_area;
  bool m_pending = false;
  std::function<int()> m_floor;
  std::function<void(int)> m_remember;
  int m_widest = 0;
};

QString droppedProjectPath(const QMimeData* mime) {
  if (!mime || !mime->hasUrls())
    return {};
  const auto urls = mime->urls();
  if (urls.size() != 1 || !urls.first().isLocalFile())
    return {};
  const QFileInfo file(urls.first().toLocalFile());
  if (file.suffix().compare(QStringLiteral("ScanTailor"), Qt::CaseInsensitive) != 0 || !file.isFile()
      || !file.isReadable())
    return {};
  return file.absoluteFilePath();
}

class PageSizeFilterCombo final : public QComboBox {
 public:
  using QComboBox::QComboBox;

 protected:
  void paintEvent(QPaintEvent*) override {
    QStyleOptionComboBox option;
    initStyleOption(&option);
    QStylePainter painter(this);
    const auto area = style()->subControlRect(QStyle::CC_ComboBox, &option, QStyle::SC_ComboBoxEditField, this);
    option.currentText = fontMetrics().elidedText(option.currentText, Qt::ElideMiddle, area.width());
    painter.drawComplexControl(QStyle::CC_ComboBox, option);
    painter.drawControl(QStyle::CE_ComboBoxLabel, option);
  }
};

// What to do before a write to projectFile: Overwrite also when nothing needs asking. A project opened with
// records left out asks once; the answer Overwrite lifts the protection.
PartialProjectPrompt::Choice choiceBeforeWriting(QWidget* parent, ProjectSession& session, const QString& projectFile) {
  PartialProjectGuard& guard = session.saveGuard();
  if (!guard.needsOverwriteConfirmation(projectFile)) {
    return PartialProjectPrompt::Choice::Overwrite;
  }
  const PartialProjectPrompt::Choice choice = PartialProjectPrompt::ask(parent, guard.skippedRecords());
  if (choice == PartialProjectPrompt::Choice::Overwrite) {
    guard.release();
  }
  return choice;
}
}  // namespace


class MainWindow::PageSelectionProviderImpl : public PageSelectionProvider {
 public:
  explicit PageSelectionProviderImpl(MainWindow* wnd) : m_wnd(wnd) {}

  PageSequence projectPages() const override {
    return m_wnd ? m_wnd->m_session->pages()->toPageSequence(PAGE_VIEW) : PageSequence();
  }

  PageSequence allPages() const override { return m_wnd ? m_wnd->allPages() : PageSequence(); }

  std::set<PageId> selectedPages() const override { return m_wnd ? m_wnd->selectedPages() : std::set<PageId>(); }

  std::vector<PageRange> selectedRanges() const override {
    return m_wnd ? m_wnd->selectedRanges() : std::vector<PageRange>();
  }

 private:
  QPointer<MainWindow> m_wnd;
};


MainWindow::MainWindow()
    : m_session(std::make_unique<ProjectSession>(newPageSelectionAccessor())),
      m_scheduler(std::make_unique<PageJobScheduler>()),
      m_outOfMemoryDialog(std::make_unique<OutOfMemoryDialog>()),
      m_curFilter(0),
      m_savedMainAreaViewState(),
      m_ignoreSelectionChanges(0),
      m_ignorePageOrderingChanges(0),
      m_debug(false),
      m_closing(false) {
  wrapped_tooltips::install();  // long tooltips wrap into short lines (1.0.66)
  ApplicationSettings& settings = ApplicationSettings::getInstance();

  m_maxLogicalThumbSize = settings.getMaxLogicalThumbnailSize();
  m_thumbSequence = std::make_unique<ThumbnailSequence>(m_maxLogicalThumbSize, viewModeOf(settings.thumbnailLayout()));

  connect(m_session.get(), &ProjectSession::autoSaveDue, this, &MainWindow::autoSaveProject);

  setupUi(this);
  m_widthFollower = new ContentWidthFollower(scrollArea);
  scrollArea->setFocusPolicy(Qt::NoFocus);  // (1.0.93) the scroll area around the options was an empty Tab stop; its
                                            // widgets scroll into view when focused
  setAcceptDrops(true);
  setupIcons();
  auto* fitAction = new QAction(tr("Fit page to window"), this);
  fitAction->setObjectName("actionFitPage");
  fitAction->setShortcut(QKeySequence("Ctrl+0"));
  addAction(fitAction);
  connect(fitAction, &QAction::triggered, this, [this] {
    if (auto* view = findPrimaryImageView(m_imageFrameLayout->currentWidget())) {
      view->resetView();
      m_savedMainAreaViewState.zoom = 1.;
      m_savedMainAreaViewState.hasScrollNorm = false;
    }
  });
  // Ctrl+1 .. Ctrl+6 go to the six stages, next to their single-letter keys.
  {
    QAction* const stageActions[] = {actionSwitchFilter1, actionSwitchFilter2, actionSwitchFilter3,
                                     actionSwitchFilter4, actionSwitchFilter5, actionSwitchFilter6};
    for (int i = 0; i < 6; ++i) {
      QList<QKeySequence> keys = stageActions[i]->shortcuts();
      keys.append(QKeySequence(QString("Ctrl+%1").arg(i + 1)));
      stageActions[i]->setShortcuts(keys);
    }
  }
  // Select Content: the content box's size changes by this many scan pixels per key press.
  static constexpr int kContentBoxStep = 10;
  auto visibleView = [this](const char* className) -> QWidget* {
    QWidget* frame = m_imageFrameLayout->currentWidget();
    if (!frame)
      return nullptr;
    if (QString::fromLatin1(frame->metaObject()->className()) == className && frame->isVisible())
      return frame;
    for (auto* w : frame->findChildren<QWidget*>())
      if (QString::fromLatin1(w->metaObject()->className()) == className && w->isVisible())
        return w;
    return nullptr;
  };
  auto disableWhileEditing = [](QAction* action) {
    connect(qApp, &QApplication::focusChanged, action, [action](QWidget*, QWidget* focus) {
      bool editing = false;
      for (auto* w = focus; w; w = w->parentWidget())
        if (qobject_cast<QLineEdit*>(w) || qobject_cast<QAbstractSpinBox*>(w) || qobject_cast<QTextEdit*>(w))
          editing = true;
      action->setEnabled(!editing);
    });
  };
  // Ctrl+A selects every thumbnail that is shown: in a filtered view only the pages the
  // filter lets through.  Text fields keep Ctrl+A for selecting their text.
  {
    auto* selectAllAction = new QAction(tr("Select all shown pages"), this);
    selectAllAction->setObjectName("actionSelectAllThumbnails");
    selectAllAction->setShortcut(QKeySequence::SelectAll);
    selectAllAction->setShortcutContext(Qt::WindowShortcut);
    addAction(selectAllAction);
    disableWhileEditing(selectAllAction);
    connect(selectAllAction, &QAction::triggered, this, [this] {
      if (isBatchProcessingInProgress() || !m_thumbSequence) {
        return;
      }
      m_thumbSequence->selectAll();
    });
  }
  // Shift+[ and Shift+] make the content box lower and higher.  Layouts report Shift+[
  // as Shift+[ or as { (with or without Shift), so all of them are bound.
  for (int direction : {-1, 1}) {
    auto* heightAction
        = new QAction(direction > 0 ? tr("Make content box higher") : tr("Make content box lower"), this);
    heightAction->setObjectName(direction > 0 ? "actionContentBoxHigher" : "actionContentBoxLower");
    const Qt::Key bracket = direction > 0 ? Qt::Key_BracketRight : Qt::Key_BracketLeft;
    const Qt::Key brace = direction > 0 ? Qt::Key_BraceRight : Qt::Key_BraceLeft;
    heightAction->setShortcuts(
        {QKeySequence(Qt::SHIFT | bracket), QKeySequence(Qt::SHIFT | brace), QKeySequence(brace)});
    addAction(heightAction);
    disableWhileEditing(heightAction);
    connect(heightAction, &QAction::triggered, this, [this, direction, visibleView] {
      if (isBatchProcessingInProgress())
        return;
      if (auto* view = visibleView("select_content::ImageView"))
        QMetaObject::invokeMethod(view, "adjustContentBoxSize", Qt::DirectConnection, Q_ARG(int, 0),
                                  Q_ARG(int, direction* kContentBoxStep));
    });
  }
  for (int direction : {-1, 1}) {
    auto* toneAction = new QAction(direction > 0 ? tr("Darken grayscale page / wider content box")
                                                 : tr("Lighten grayscale page / narrower content box"),
                                   this);
    toneAction->setShortcut(QKeySequence(direction > 0 ? Qt::Key_BracketRight : Qt::Key_BracketLeft));
    addAction(toneAction);
    connect(qApp, &QApplication::focusChanged, toneAction, [toneAction](QWidget*, QWidget* focus) {
      bool editing = false;
      for (auto* w = focus; w; w = w->parentWidget())
        if (qobject_cast<QLineEdit*>(w) || qobject_cast<QAbstractSpinBox*>(w) || qobject_cast<QTextEdit*>(w))
          editing = true;
      toneAction->setEnabled(!editing);
    });
    toneAction->setObjectName(direction > 0 ? "actionBracketRight" : "actionBracketLeft");
    connect(toneAction, &QAction::triggered, this, [this, direction, visibleView] {
      if (isBatchProcessingInProgress())
        return;
      // In Select Content, [ and ] make the content box narrower and wider.
      if (auto* view = visibleView("select_content::ImageView")) {
        QMetaObject::invokeMethod(view, "adjustContentBoxSize", Qt::DirectConnection,
                                  Q_ARG(int, direction* kContentBoxStep), Q_ARG(int, 0));
        return;
      }
      for (auto* panel : filterOptions->findChildren<FilterOptionsWidget*>())
        if ((panel->isVisible() || m_fillScreen.active)
            && QString::fromLatin1(panel->metaObject()->className()) == "output::OptionsWidget")
          QMetaObject::invokeMethod(panel, "adjustGrayscaleTone", Qt::DirectConnection, Q_ARG(int, direction));
    });
  }
  editSourceImagesBtn->setEnabled(false);
  connect(editSourceImagesBtn, &QToolButton::clicked, this, &MainWindow::editSelectedSourceImages);

  auto* controlsParent = sortOptions->parentWidget();
  const int controlsAt = verticalLayout->indexOf(sortOptions);
  verticalLayout->removeWidget(sortOptions);
  auto makeRow = [&](const QString& title, QWidget* control) {
    auto* row = new QWidget(controlsParent);
    auto* horizontal = new QHBoxLayout(row);
    horizontal->setContentsMargins(0, 1, 0, 1);
    horizontal->setSpacing(5);
    auto* label = new QLabel(title, row);
    label->setFixedWidth(fontMetrics().horizontalAdvance(tr("Sort order:")) + 4);
    horizontal->addWidget(label);
    control->setParent(row);
    horizontal->addWidget(control, 1);
    return row;
  };
  m_sizeFilter = new PageSizeFilterCombo(controlsParent);
  m_sizeFilter->setObjectName("sizeReferenceFilter");
  m_sizeFilter->addItems({tr("All pages"), tr("Included in size calculation"), tr("Excluded from size calculation")});
  m_sizeFilter->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  m_sizeFilter->setMinimumContentsLength(12);
  m_sizeFilter->setMinimumWidth(0);
  m_sizeFilterRow = makeRow(tr("Filter:"), m_sizeFilter);
  m_sortOrderRow = makeRow(tr("Sort order:"), sortOptions);
  verticalLayout->insertWidget(controlsAt, m_sizeFilterRow);
  verticalLayout->insertWidget(controlsAt + 1, m_sortOrderRow);
  m_sizeFilterRow->hide();
  m_sortOrderRow->hide();
  connect(m_sizeFilter, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
    if (m_session->stages()) {
      resetThumbSequence(currentPageOrderProvider(), ThumbnailSequence::RESET_SELECTION);
      updateMainArea();
    }
  });
  sortOptions->setVisible(false);

  createBatchProcessingWidget();
  m_processingIndicationWidget = std::make_unique<ProcessingIndicationWidget>();

  filterList->setStages(m_session->stages());
  filterList->selectRow(0);

  setupThumbView();  // Expects m_thumbSequence to be initialized.
  m_tabbedDebugImages = std::make_unique<TabbedDebugImages>();

  m_debug = actionDebug->isChecked();

  m_imageFrameLayout = new QStackedLayout(imageViewFrame);
  m_imageFrameLayout->setStackingMode(QStackedLayout::StackAll);

  m_optionsFrameLayout = new QStackedLayout(filterOptions);

  m_statusBarPanel = new StatusBarPanel;
  QMainWindow::statusBar()->addPermanentWidget(m_statusBarPanel);
  m_fillExportTimer.setSingleShot(true);
  m_fillExportTimer.setInterval(800);
  connect(&m_fillExportTimer, &QTimer::timeout, this, &MainWindow::startFillExport);
  // Full screen Fill zones: the status bar is hidden, so its messages (refusals, hints) show over the page.
  connectFillExport();
  connect(m_thumbSequence.get(), &ThumbnailSequence::newSelectionLeader, [this](const PageInfo& pageInfo) {
    editSourceImagesBtn->setEnabled(!isBatchProcessingInProgress() && !selectedPages().empty());
    PageSequence pageSequence = m_thumbSequence->toPageSequence();
    if (pageSequence.numPages() > 0) {
      m_statusBarPanel->updatePage(pageSequence.pageNo(pageInfo.id()) + 1, pageSequence.numPages(), pageInfo.id());
    } else {
      m_statusBarPanel->clear();
    }
  });

  m_unitsMenuActionGroup = new QActionGroup(this);
  for (QAction* action : menuUnits->actions()) {
    m_unitsMenuActionGroup->addAction(action);
  }
  switch (unitsFromString(settings.getUnits())) {
    case PIXELS:
      actionPixels->setChecked(true);
      break;
    case MILLIMETRES:
      actionMilimeters->setChecked(true);
      break;
    case CENTIMETRES:
      actionCentimetres->setChecked(true);
      break;
    case INCHES:
      actionInches->setChecked(true);
      break;
  }
  connect(actionPixels, &QAction::toggled, [this, &settings](bool checked) {
    if (checked) {
      UnitsProvider::getInstance().setUnits(PIXELS);
      settings.setUnits(unitsToString(PIXELS));
    }
  });
  connect(actionMilimeters, &QAction::toggled, [this, &settings](bool checked) {
    if (checked) {
      UnitsProvider::getInstance().setUnits(MILLIMETRES);
      settings.setUnits(unitsToString(MILLIMETRES));
    }
  });
  connect(actionCentimetres, &QAction::toggled, [this, &settings](bool checked) {
    if (checked) {
      UnitsProvider::getInstance().setUnits(CENTIMETRES);
      settings.setUnits(unitsToString(CENTIMETRES));
    }
  });
  connect(actionInches, &QAction::toggled, [this, &settings](bool checked) {
    if (checked) {
      UnitsProvider::getInstance().setUnits(INCHES);
      settings.setUnits(unitsToString(INCHES));
    }
  });

  setupThumbnailLayoutControl();
  deviationHighlightingBtn->setChecked(settings.isHighlightDeviationEnabled());

  addAction(actionFirstPage);
  addAction(actionLastPage);
  addAction(actionNextPage);
  addAction(actionPrevPage);
  addAction(actionPrevPageQ);
  addAction(actionNextPageW);
  addAction(actionNextSelectedPage);
  addAction(actionPrevSelectedPage);
  addAction(actionNextSelectedPageW);
  addAction(actionPrevSelectedPageQ);
  addAction(actionGotoPage);
  addAction(actionMagnifyThumbnails);
  addAction(actionDiminishThumbnails);
  addAction(actionReloadPage);

  addAction(actionSwitchFilter1);
  addAction(actionSwitchFilter2);
  addAction(actionSwitchFilter3);
  addAction(actionSwitchFilter4);
  addAction(actionSwitchFilter5);
  addAction(actionSwitchFilter6);
  // Should be enough to save a project.
  OutOfMemoryHandler::instance().allocateEmergencyMemory(3 * 1024 * 1024);

  connect(actionFirstPage, SIGNAL(triggered(bool)), SLOT(goFirstPage()));
  connect(actionLastPage, SIGNAL(triggered(bool)), SLOT(goLastPage()));
  connect(actionPrevPage, SIGNAL(triggered(bool)), SLOT(goPrevPage()));
  connect(actionNextPage, SIGNAL(triggered(bool)), SLOT(goNextPage()));
  connect(actionPrevPageQ, SIGNAL(triggered(bool)), this, SLOT(goPrevPage()));
  connect(actionNextPageW, SIGNAL(triggered(bool)), this, SLOT(goNextPage()));
  connect(actionPrevSelectedPage, SIGNAL(triggered(bool)), SLOT(goPrevSelectedPage()));
  connect(actionNextSelectedPage, SIGNAL(triggered(bool)), SLOT(goNextSelectedPage()));
  connect(actionPrevSelectedPageQ, SIGNAL(triggered(bool)), this, SLOT(goPrevSelectedPage()));
  connect(actionNextSelectedPageW, SIGNAL(triggered(bool)), this, SLOT(goNextSelectedPage()));
  connect(actionGotoPage, SIGNAL(triggered(bool)), this, SLOT(execGotoPageDialog()));
  connect(actionAbout, SIGNAL(triggered(bool)), this, SLOT(showAboutDialog()));
  connect(&OutOfMemoryHandler::instance(), SIGNAL(outOfMemory()), SLOT(handleOutOfMemorySituation()));
  connect(prevPageBtn, &QToolButton::clicked, this, [this]() {
    if (filterSelectedBtn->isChecked()) {
      goPrevSelectedPage();
    } else {
      goPrevPage();
    }
  });
  connect(nextPageBtn, &QToolButton::clicked, this, [this]() {
    if (filterSelectedBtn->isChecked()) {
      goNextSelectedPage();
    } else {
      goNextPage();
    }
  });
  connect(gotoPageBtn, SIGNAL(clicked()), this, SLOT(execGotoPageDialog()));

  auto magnifyThumbnails = [this]() { scaleThumbnails(1); };
  auto diminishThumbnails = [this]() { scaleThumbnails(-1); };
  connect(magnifyThumbnailsBtn, &QPushButton::clicked, magnifyThumbnails);
  connect(diminishThumbnailsBtn, &QPushButton::clicked, diminishThumbnails);
  connect(actionMagnifyThumbnails, &QAction::triggered, magnifyThumbnails);
  connect(actionDiminishThumbnails, &QAction::triggered, diminishThumbnails);
  connect(actionReloadPage, SIGNAL(triggered(bool)), SLOT(reloadCurrentPage()));

  connect(actionSwitchFilter1, SIGNAL(triggered(bool)), SLOT(switchFilter1()));
  connect(actionSwitchFilter2, SIGNAL(triggered(bool)), SLOT(switchFilter2()));
  connect(actionSwitchFilter3, SIGNAL(triggered(bool)), SLOT(switchFilter3()));
  connect(actionSwitchFilter4, SIGNAL(triggered(bool)), SLOT(switchFilter4()));
  connect(actionSwitchFilter5, SIGNAL(triggered(bool)), SLOT(switchFilter5()));
  connect(actionSwitchFilter6, SIGNAL(triggered(bool)), SLOT(switchFilter6()));

  connect(filterList->selectionModel(), SIGNAL(selectionChanged(const QItemSelection&, const QItemSelection&)), this,
          SLOT(filterSelectionChanged(const QItemSelection&)));
  connect(filterList, SIGNAL(launchBatchProcessing()), this, SLOT(startBatchProcessing()));

  connectScheduler();

  connect(m_thumbSequence.get(),
          SIGNAL(newSelectionLeader(const PageInfo&, const QRectF&, ThumbnailSequence::SelectionFlags)), this,
          SLOT(currentPageChanged(const PageInfo&, const QRectF&, ThumbnailSequence::SelectionFlags)));
  connect(m_thumbSequence.get(), SIGNAL(pageContextMenuRequested(const PageInfo&, const QPoint&, bool)), this,
          SLOT(pageContextMenuRequested(const PageInfo&, const QPoint&, bool)));
  connect(m_thumbSequence.get(), SIGNAL(pastLastPageContextMenuRequested(const QPoint&)),
          SLOT(pastLastPageContextMenuRequested(const QPoint&)));
  connect(selectionModeBtn, SIGNAL(clicked(bool)), m_thumbSequence.get(), SLOT(setSelectionModeEnabled(bool)));

  connect(thumbView->verticalScrollBar(), SIGNAL(sliderMoved(int)), this, SLOT(thumbViewScrolled()));
  connect(thumbView->verticalScrollBar(), SIGNAL(valueChanged(int)), this, SLOT(thumbViewScrolled()));
  connect(focusButton, SIGNAL(clicked(bool)), this, SLOT(thumbViewFocusToggled(bool)));
  connect(sortOptions, SIGNAL(currentIndexChanged(int)), this, SLOT(pageOrderingChanged(int)));
  connect(sortingOrderBtn, &QToolButton::clicked, this,
          [this](bool) { pageOrderingChanged(m_session->stages()->filterAt(m_curFilter)->selectedPageOrder()); });
  connect(pauseSortingBtn, &QToolButton::toggled, this, [this](bool) {
    if (!isProjectLoaded()) {
      return;
    }
    resetThumbSequence(currentPageOrderProvider(), ThumbnailSequence::KEEP_SELECTION);
  });
  connect(deviationHighlightingBtn, &QToolButton::clicked, this, [this, &settings](bool checked) {
    settings.setHighlightDeviationEnabled(checked);
    m_thumbSequence->invalidateAllThumbnails();
  });

  connect(actionFixDpi, SIGNAL(triggered(bool)), SLOT(fixDpiDialogRequested()));
  connect(actionReverseTwoPageOrder, SIGNAL(triggered(bool)), SLOT(toggleTwoPageSpreadReadingOrder()));
  connect(actionRelinking, SIGNAL(triggered(bool)), SLOT(showRelinkingDialog()));
#ifdef ENABLE_DEBUG_FEATURES
  connect(actionDebug, SIGNAL(toggled(bool)), SLOT(debugToggled(bool)));
#else
  actionDebug->setVisible(false);
#endif

  connect(actionSettings, SIGNAL(triggered(bool)), this, SLOT(openSettingsDialog()));
  connect(actionDefaults, SIGNAL(triggered(bool)), this, SLOT(openDefaultParamsDialog()));

  connect(actionNewProject, SIGNAL(triggered(bool)), this, SLOT(newProject()));
  m_importPdfAction = new QAction(tr("Import PDF…"), this);
  m_importPdfAction->setObjectName(QStringLiteral("actionImportPdf"));
  m_importPdfAction->setStatusTip(tr("Turn the pages of a PDF into TIFF files and start a new project with them"));
  menuFile->insertAction(actionOpenProject, m_importPdfAction);
  connect(m_importPdfAction, &QAction::triggered, this, &MainWindow::importPdf);
  m_projectInfoAction = new QAction(tr("Project info…"), this);
  m_projectInfoAction->setObjectName(QStringLiteral("actionProjectInfo"));
  m_projectInfoAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+I")));
  m_projectInfoAction->setStatusTip(tr("Files, output, progress and settings of this project"));
  menuFile->insertAction(actionCloseProject, m_projectInfoAction);
  menuFile->insertSeparator(actionCloseProject);
  connect(m_projectInfoAction, &QAction::triggered, this, &MainWindow::showProjectInfo);
  ComicBookExporter::Hooks comicHooks;
  comicHooks.invalidateThumbnail = [this](const PageId& page) { invalidateThumbnail(page); };
  comicHooks.projectInfoChanged = [this] { noteProjectInfoChanged(); };
  comicHooks.removePage = [this](const PageId& page) { removeFromProject({page}); };
  m_comicExporter = std::make_unique<ComicBookExporter>(*m_session, *m_scheduler, this, comicHooks);
  m_comicBookAction = new QAction(tr("Create comic book file…"), this);
  m_comicBookAction->setObjectName(QStringLiteral("actionComicBook"));
  m_comicBookAction->setStatusTip(tr("Pack the finished pages and the covers into a CBR or CBZ file"));
  m_comicBookAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+B")));  // B for book (1.0.44)
  {
    // Tools: after the page tools (Fix DPI, Relinking, Reverse two-page order), in a group of its own.
    const QList<QAction*> tools = menuDebug->actions();
    const qsizetype at = tools.indexOf(actionReverseTwoPageOrder);
    QAction* before = (at >= 0 && at + 1 < tools.size()) ? tools[at + 1] : actionSettings;
    menuDebug->insertSeparator(before);
    menuDebug->insertAction(before, m_comicBookAction);
  }
  connect(m_comicBookAction, &QAction::triggered, m_comicExporter.get(), &ComicBookExporter::showDialog);
  {
    // Preview: the Fill zones editor alone, full screen (Ctrl+P), and the rendered pages one at a
    // time like a comic book reader (Ctrl+Shift+P).
    m_previewAction = new QAction(tr("Preview"), this);
    m_previewAction->setObjectName(QStringLiteral("actionPreview"));
    m_previewAction->setStatusTip(
        tr("Edit fill zones full screen, without the rest of the window (Esc or Ctrl+P leaves)"));
    m_previewAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+P")));
    m_previewFromStartAction = new QAction(tr("Preview from the start"), this);
    m_previewFromStartAction->setObjectName(QStringLiteral("actionPreviewFromStart"));
    m_previewFromStartAction->setStatusTip(
        tr("Show the rendered pages full screen from the first page, with the comic book covers"));
    m_previewFromStartAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+P")));
    const QList<QAction*> tools = menuDebug->actions();
    const qsizetype at = tools.indexOf(m_comicBookAction);
    QAction* before = (at >= 0 && at + 1 < tools.size()) ? tools[at + 1] : actionSettings;
    menuDebug->insertAction(before, m_previewAction);
    menuDebug->insertAction(before, m_previewFromStartAction);
    connect(m_previewAction, &QAction::triggered, this, &MainWindow::toggleFillScreen);
    connect(m_previewFromStartAction, &QAction::triggered, this, &MainWindow::openPreview);
    // With the menu bar hidden (full screen Fill zones) the shortcuts of menu items stop working:
    // the ones that are needed there belong to the window as well.
    addAction(m_previewAction);
    addAction(actionSaveProject);
  }
  connect(actionOpenProject, SIGNAL(triggered(bool)), this, SLOT(openProject()));
  connect(actionSaveProject, SIGNAL(triggered(bool)), this, SLOT(saveProjectTriggered()));
  connect(actionSaveProjectAs, SIGNAL(triggered(bool)), this, SLOT(saveProjectAsTriggered()));
  connect(actionCloseProject, SIGNAL(triggered(bool)), this, SLOT(closeProject()));
  connect(actionQuit, SIGNAL(triggered(bool)), this, SLOT(close()));

  updateProjectActions();
  updateWindowTitle();
  updateMainArea();

  const ApplicationSettings& appSettings = ApplicationSettings::getInstance();
  if (appSettings.wasMainWindowNormal()) {
    if (!restoreGeometry(appSettings.getMainWindowNonMaximizedGeometry())) {
      resize(1014, 689);  // A sensible value.
    }
  }
  QTimer::singleShot(0, this, &MainWindow::keepOnScreen);

  m_maxLogicalThumbSizeUpdater.setSingleShot(true);
  connect(&m_maxLogicalThumbSizeUpdater, &QTimer::timeout, this, &MainWindow::updateMaxLogicalThumbSize);

  m_sceneItemsPosUpdater.setSingleShot(true);
  connect(&m_sceneItemsPosUpdater, &QTimer::timeout, m_thumbSequence.get(), &ThumbnailSequence::updateSceneItemsPos);
  // Child views and text fields may accept drops themselves. Intercept only
  // project-file drags within this main window; leave other windows untouched.
  qApp->installEventFilter(this);
}

MainWindow::~MainWindow() {
  qApp->removeEventFilter(this);
  // Detach the thumbnail view before m_thumbSequence (which owns the scene) is
  // destroyed. ~QGraphicsScene deletes the thumbnails and then resets the view's
  // scroll range; the resulting valueChanged would call thumbViewScrolled() on
  // already-deleted items (pure virtual call / abort on close).
  disconnect(thumbView->verticalScrollBar(), nullptr, this, nullptr);
  thumbView->setScene(nullptr);
  m_scheduler->shutdown();

  removeWidgetsFromLayout(m_imageFrameLayout);
  removeWidgetsFromLayout(m_optionsFrameLayout);
  m_tabbedDebugImages->clear();
}

bool MainWindow::pageSizeFilterAvailable() const {
  return m_session->stages()
         && (m_curFilter == m_session->stages()->selectContentFilterIdx()
             || m_curFilter == m_session->stages()->pageLayoutFilterIdx()
             || m_curFilter == m_session->stages()->outputFilterIdx());
}

PageSequence MainWindow::allPages() const {
  if (pageSizeFilterAvailable() && m_sizeFilter->currentIndex() != 0)
    return m_session->pages()->toPageSequence(getCurrentView());
  return m_thumbSequence->toPageSequence();
}

std::set<PageId> MainWindow::selectedPages() const {
  return m_thumbSequence->selectedItems();
}

std::vector<PageRange> MainWindow::selectedRanges() const {
  return m_thumbSequence->selectedRanges();
}

void MainWindow::switchToNewProject(const std::shared_ptr<ProjectPages>& pages,
                                    const QString& outDir,
                                    const QString& projectFilePath,
                                    const ProjectReader* projectReader) {
  leaveFillScreen();
  {
    QSignalBlocker block(m_sizeFilter);
    m_sizeFilter->setCurrentIndex(0);
  }
  m_lastRequestedPage = PageId();
  m_navigationDirection = 1;
  ImageLoader::cancelPrefetch();
  cancelRenderAhead();
  cancelFillExport();
  // Pages of the old project must not be rendered through the new project's stages.
  m_previewPending.clear();
  m_scheduler->cancelSingle(PageJobScheduler::SingleJob::PreviewRender);
  stopBatchProcessing(CLEAR_MAIN_AREA);
  m_scheduler->cancelInteractive();
  // Before the switch: closing the comic dialog may commit an edited field, which belongs to the
  // project being closed, and its page queue must not reach the new project's stages.
  m_comicExporter->projectReplaced();

  m_session->replace(pages, outDir, projectFilePath, projectReader);

  connectFillExport();
  // 1.0.73: the side panel keeps the width of the widest stage panel, so it does not change
  // width when you switch stages. Measured once, when it is first needed.
  if (m_widthFollower) {
    auto measured = std::make_shared<int>(-1);
    static_cast<ContentWidthFollower*>(m_widthFollower)
        ->setFloor(
            [this, measured, stages = std::weak_ptr<StageSequence>(m_session->stages())]() -> int {
              const auto seq = stages.lock();
              if (!seq || seq != m_session->stages() || !m_optionsWidget || !scrollArea->widget()
                  || !scrollArea->widget()->layout())
                return 0;
              std::vector<QWidget*> panels;
              for (const auto& filter : seq->filters())
                panels.push_back(filter->optionsPanel());
              if (std::find(panels.begin(), panels.end(), m_optionsWidget.data()) == panels.end())
                return 0;
              if (*measured < 0) {
                int widest = 0;
                for (QWidget* panel : panels) {
                  if (!panel)
                    continue;
                  panel->ensurePolished();
                  if (panel->layout())
                    panel->layout()->activate();
                  widest = std::max(widest, panel->minimumSizeHint().width());
                }
                *measured = widest;
              }
              // The panel plus what the scroll area adds around it (margins).
              const int around = scrollArea->widget()->layout()->totalMinimumSize().width()
                                 - m_optionsWidget->minimumSizeHint().width();
              // A panel can need more once a page is shown in it (Output); the widest width seen before
              // in this language is remembered, so that happens at most once.
              const int remembered = ApplicationSettings::getInstance().getStagePanelWidth(stagePanelWidthId());
              return std::max(*measured + std::max(0, around), remembered);
            },
            [](int width) { ApplicationSettings::getInstance().setStagePanelWidth(stagePanelWidthId(), width); });
  }


  // Connect the filter list model to the view and select
  // the first item.
  {
    ScopedIncDec<int> guard(m_ignoreSelectionChanges);
    filterList->setStages(m_session->stages());
    filterList->selectRow(0);
    m_curFilter = 0;
    // Setting a data model also implicitly sets a new
    // selection model, so we have to reconnect to it.
    connect(filterList->selectionModel(), SIGNAL(selectionChanged(const QItemSelection&, const QItemSelection&)), this,
            SLOT(filterSelectionChanged(const QItemSelection&)));
  }

  updateSortOptions();

  m_contentBoxPropagator = std::make_unique<ContentBoxPropagator>(
      m_session->stages()->pageLayoutFilter(),
      m_session->createReadinessCheck(m_session->stages()->selectContentFilterIdx()));

  m_pageOrientationPropagator = std::make_unique<PageOrientationPropagator>(
      m_session->stages()->pageSplitFilter(),
      m_session->createReadinessCheck(m_session->stages()->fixOrientationFilterIdx()));

  resetThumbSequence(currentPageOrderProvider());

  removeFilterOptionsWidget();
  updateProjectActions();
  updateWindowTitle();
  updateMainArea();
  if (m_projectInfoDialog) {
    if (!isProjectLoaded()) {
      m_projectInfoDialog->close();
    } else if (m_projectInfoDialog->isVisible()) {
      m_projectInfoDialog->refreshAll();
    }
  }

  if (!QDir(outDir).exists()) {
    showRelinkingDialog();
  }
}  // MainWindow::switchToNewProject

void MainWindow::showNewOpenProjectPanel() {
  auto outerWidget = std::make_unique<QWidget>();
  auto* layout = new QGridLayout(outerWidget.get());
  outerWidget->setLayout(layout);

  auto* nop = new NewOpenProjectPanel(outerWidget.get());
  // We use asynchronous connections because otherwise we
  // would be deleting a widget from its event handler, which
  // Qt doesn't like.
  connect(nop, SIGNAL(newProject()), this, SLOT(newProject()), Qt::QueuedConnection);
  connect(nop, SIGNAL(openProject()), this, SLOT(openProject()), Qt::QueuedConnection);
  connect(nop, SIGNAL(importPdf()), this, SLOT(importPdf()), Qt::QueuedConnection);
  connect(nop, SIGNAL(openRecentProject(const QString&)), this, SLOT(openProject(const QString&)),
          Qt::QueuedConnection);

  // The home screen fills the whole area (sidebar plus main part).
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(nop, 0, 0);
  setImageWidget(outerWidget.release(), TRANSFER_OWNERSHIP);

  filterList->setBatchProcessingPossible(false);
}  // MainWindow::showNewOpenProjectPanel

void MainWindow::createBatchProcessingWidget() {
  m_batchProcessingWidget = std::make_unique<QWidget>();
  auto* layout = new QGridLayout(m_batchProcessingWidget.get());
  m_batchProcessingWidget->setLayout(layout);

  const auto& iconProvider = IconProvider::getInstance();
  auto* stopBtn = new SkinnedButton(iconProvider.getIcon("stop"), iconProvider.getIcon("stop-hovered"),
                                    iconProvider.getIcon("stop-pressed"), m_batchProcessingWidget.get());
  stopBtn->setIconSize({128, 128});
  stopBtn->setStatusTip(tr("Stop batch processing"));

  class LowerPanel : public QWidget {
   public:
    explicit LowerPanel(QWidget* parent = 0) : QWidget(parent) { ui.setupUi(this); }

    Ui::BatchProcessingLowerPanel ui;
  };


  auto* lowerPanel = new LowerPanel(m_batchProcessingWidget.get());
  m_checkBeepWhenFinished = [lowerPanel]() { return lowerPanel->ui.beepWhenFinished->isChecked(); };

  int row = 0;  // Row 0 is reserved.
  layout->addWidget(stopBtn, ++row, 1, Qt::AlignCenter);
  layout->addWidget(lowerPanel, ++row, 0, 1, 3, Qt::AlignHCenter | Qt::AlignTop);
  layout->setColumnStretch(0, 1);
  layout->setColumnStretch(2, 1);
  layout->setRowStretch(0, 1);
  layout->setRowStretch(row, 1);

  connect(stopBtn, SIGNAL(clicked()), SLOT(stopBatchProcessing()));
}  // MainWindow::createBatchProcessingWidget

void MainWindow::updateThumbViewMinWidth() {
  // The style sheet can draw a wider scroll bar than the style's metric says; use the wider.
  const int sb = std::max(thumbView->style()->pixelMetric(QStyle::PM_ScrollBarExtent),
                          thumbView->verticalScrollBar()->sizeHint().width());
  int innerWidth = thumbView->maximumViewportSize().width() - sb;
  if (thumbView->style()->styleHint(QStyle::SH_ScrollView_FrameOnlyAroundContents, nullptr, thumbView)) {
    innerWidth -= thumbView->frameWidth() * 2;
  }
  const int deltaX = thumbView->size().width() - innerWidth;
  // The thumbnail size setting is the largest box a thumbnail may fill; portrait pages fill only
  // part of its width. The panel only has to fit the widest thumbnail actually shown, so it can be
  // made narrower and leave more room for the page.
  double width = m_maxLogicalThumbSize.width();
  const double widest = m_thumbSequence ? m_thumbSequence->widestItemWidth() : 0.0;
  if (widest > 0) {
    width = std::min(width, widest);
  }
  // Facing pages always show two columns, so the panel widens to fit a spread, up to half the window; a list still
  // wider scrolls sideways.
  const double facingWidth = m_thumbSequence ? m_thumbSequence->facingPagesWidth() : 0.0;
  if (facingWidth > 0) {
    width = std::max(width, std::min(facingWidth, this->width() / 2.0 - deltaX));
  }
  thumbView->setMinimumWidth((int) std::ceil(width + deltaX));
  if (m_pendingThumbnailsWidth > 0 || m_pendingFiltersWidth > 0) {
    QTimer::singleShot(0, this, &MainWindow::applyPendingDockWidths);
  }
}

void MainWindow::setupThumbView() {
  updateThumbViewMinWidth();
  m_thumbSequence->attachView(thumbView);
  thumbView->installEventFilter(this);
  if (!m_thumbDragDrop) {
    // Drag a thumbnail into the gap between two others to move that scan; drop image files in a
    // gap to insert them there (1.0.81).
    ThumbnailDragDrop::Hooks hooks;
    hooks.refusal = [this]() -> QString {
      if (!isProjectLoaded())
        return tr("Open a project first.");
      if (isBatchProcessingInProgress())
        return tr("Pages can't be moved or inserted while batch processing runs.");
      if (currentPageOrderProvider())
        return tr("Pages can only be moved or inserted with Sort order set to Natural order.");
      return QString();
    };
    hooks.move = [this](const std::vector<ImageId>& images, const ImageId& before) {
      if (!isProjectLoaded() || isBatchProcessingInProgress() || currentPageOrderProvider())
        return;
      if (m_session->pages()->moveImages(images, BEFORE, before)) {
        resetThumbSequence(currentPageOrderProvider(), ThumbnailSequence::KEEP_SELECTION);
        noteProjectInfoChanged();
      }
    };
    hooks.insert = [this](const QStringList& files, const ImageId& before) {
      if (!isProjectLoaded() || isBatchProcessingInProgress() || currentPageOrderProvider())
        return;
      insertFiles(BEFORE, before, files);
      noteProjectInfoChanged();
    };
    hooks.selection = [this] {
      const auto set = m_thumbSequence->selectedItems();
      return std::vector<PageId>(set.begin(), set.end());
    };
    hooks.inProject = [this](const QString& file) {
      const QString wanted = QDir::cleanPath(QFileInfo(file).absoluteFilePath());
      for (const PageInfo& page : m_session->pages()->toPageSequence(IMAGE_VIEW))
        if (QDir::cleanPath(QFileInfo(page.imageId().filePath()).absoluteFilePath())
                .compare(wanted, Qt::CaseInsensitive)
            == 0)
          return true;
      return false;
    };
    hooks.status = [this](const QString& text) { QMainWindow::statusBar()->showMessage(text, 4000); };
    m_thumbDragDrop = new ThumbnailDragDrop(thumbView, *m_thumbSequence, std::move(hooks));
  }
  // Thumbnails always fit the list width (its minimum follows the widest one). While the panel is
  // dragged, the list shrinks before the items are re-centered; a horizontal scroll bar flashed.
  thumbView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  // Thumbnails change width as they load or the list changes; follow them (debounced).
  m_thumbMinWidthUpdater.setSingleShot(true);
  m_thumbMinWidthUpdater.setInterval(150);
  connect(&m_thumbMinWidthUpdater, &QTimer::timeout, this, &MainWindow::updateThumbViewMinWidth);
  if (QGraphicsScene* scene = thumbView->scene()) {
    connect(scene, &QGraphicsScene::sceneRectChanged, this, [this] { m_thumbMinWidthUpdater.start(); });
  }
}

bool MainWindow::eventFilter(QObject* obj, QEvent* ev) {
  if (m_fillScreen.active) {
    if (obj == imageViewFrame && ev->type() == QEvent::Resize && m_fillScreenMessage
        && m_fillScreenMessage->isVisible()) {
      m_fillScreenMessage->move((imageViewFrame->width() - m_fillScreenMessage->width()) / 2,
                                imageViewFrame->height() - m_fillScreenMessage->height() - 28);
    }
    // Esc leaves the mode, unless the editor is in the middle of something Esc cancels there (a
    // polygon, a rectangle, a color pickup, a texture source) or a menu or dialog is open. Taking
    // the shortcut override keeps the page area's own Esc keys (the editor removing the zone just
    // created) from seeing it.
    if (ev->type() == QEvent::ShortcutOverride || ev->type() == QEvent::KeyPress) {
      const auto* key = static_cast<QKeyEvent*>(ev);
      if (key->key() == Qt::Key_Escape && key->modifiers() == Qt::NoModifier && QApplication::activeWindow() == this
          && !QApplication::activeModalWidget() && !QApplication::activePopupWidget()
          && !fillScreenEditorWantsEscape()) {
        if (ev->type() == QEvent::ShortcutOverride) {
          ev->accept();
        } else if (!key->isAutoRepeat()) {
          QTimer::singleShot(0, this, &MainWindow::leaveFillScreen);
        }
        return true;
      }
    }
  }
  // A plain mouse wheel over the page or the thumbnails turns pages, one page per wheel step, as
  // the arrow keys do; Ctrl+wheel zooms the page (as in web browsers). Controls in the page area
  // that use the wheel themselves (spin boxes, drop-down lists, sliders) keep it.
  if (ev->type() == QEvent::Wheel && isProjectLoaded()) {
    auto* widget = qobject_cast<QWidget*>(obj);
    auto* wheel = static_cast<QWheelEvent*>(ev);
    if (widget && widget->window() == this && wheel->modifiers() == Qt::NoModifier && wheelTurnsPage(widget)) {
      const int delta = wheel->angleDelta().y();
      if (!m_wheelPageClock.isValid() || m_wheelPageClock.elapsed() > 400
          || (delta > 0) != (m_wheelPageRemainder > 0)) {
        m_wheelPageRemainder = 0;
      }
      m_wheelPageClock.start();
      m_wheelPageRemainder += delta;
      while (m_wheelPageRemainder >= 120) {
        m_wheelPageRemainder -= 120;
        goPrevPage();
      }
      while (m_wheelPageRemainder <= -120) {
        m_wheelPageRemainder += 120;
        goNextPage();
      }
      wheel->accept();
      return true;
    }
  }
  if (ev->type() == QEvent::DragEnter || ev->type() == QEvent::DragMove || ev->type() == QEvent::Drop) {
    auto* widget = qobject_cast<QWidget*>(obj);
    auto* drop = static_cast<QDropEvent*>(ev);
    if (widget && widget != this && widget->window() == this && !droppedProjectPath(drop->mimeData()).isEmpty()) {
      if (ev->type() == QEvent::Drop) {
        dropEvent(drop);
      } else {
        drop->setDropAction(Qt::CopyAction);
        drop->setAccepted(!m_closing && !m_projectDropPending && !isBatchProcessingInProgress()
                          && (drop->possibleActions() & Qt::CopyAction));
      }
      return true;
    }
  }

  if ((obj == thumbView) && (ev->type() == QEvent::Resize)) {
    // Re-center the thumbnails soon after a resize, so they follow a dragged panel edge.
    if (!m_sceneItemsPosUpdater.isActive()) {
      m_sceneItemsPosUpdater.start(30);
    }
  }

  if (ev->type() == QEvent::Wheel && (obj == thumbView || obj == thumbView->verticalScrollBar())) {
    auto* wheelEvent = static_cast<QWheelEvent*>(ev);
    if (wheelEvent->modifiers() == Qt::AltModifier) {
      const QPoint& angleDelta = wheelEvent->angleDelta();
      const int wheelDist = angleDelta.x() + angleDelta.y();
      if (std::abs(wheelDist) >= 30) {
        scaleThumbnails(std::copysign(1, wheelDist));
      }
      wheelEvent->accept();
      return true;
    }
  }
  return false;
}

bool MainWindow::wheelTurnsPage(QWidget* widget) const {
  if (widget == thumbView || thumbView->isAncestorOf(widget)) {
    return true;
  }
  if (!imageViewFrame->isAncestorOf(widget)) {
    return false;
  }
  for (QWidget* w = widget; w && w != imageViewFrame; w = w->parentWidget()) {
    if (qobject_cast<ImageViewBase*>(w)) {
      return true;
    }
    if (qobject_cast<QAbstractSpinBox*>(w) || qobject_cast<QComboBox*>(w) || qobject_cast<QAbstractSlider*>(w)
        || qobject_cast<QLineEdit*>(w) || qobject_cast<QAbstractScrollArea*>(w)) {
      return false;
    }
  }
  return true;
}

void MainWindow::closeEvent(QCloseEvent* const event) {
  if (m_closing) {
    event->accept();
  } else {
    event->ignore();
    startTimer(0);
  }
}

void MainWindow::timerEvent(QTimerEvent* const event) {
  // We only use the timer event for delayed closing of the window.
  killTimer(event->timerId());

  if (closeProjectInteractive()) {
    m_closing = true;
    ApplicationSettings& appSettings = ApplicationSettings::getInstance();
    appSettings.setMainWindowMaximized(isMaximized());
    if (thumbnailsDockWidget->isVisible()) {
      saveDockWidths();
    }
    if (!isMaximized()) {
      appSettings.setMainWindowNonMaximizedGeometry(saveGeometry());
    }
    close();
  }
}

MainWindow::SavePromptResult MainWindow::promptProjectSave() {
  QMessageBox msgBox(QMessageBox::Question, tr("Save project"), tr("Save the project?"),
                     QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, this);
  msgBox.setDefaultButton(QMessageBox::Yes);

  switch (msgBox.exec()) {
    case QMessageBox::Yes:
      return SAVE;
    case QMessageBox::No:
      return DONT_SAVE;
    default:
      return CANCEL;
  }
}

std::shared_ptr<const PageOrderProvider> MainWindow::currentPageOrderProvider() const {
  if (pauseSortingBtn->isChecked()) {
    return nullptr;
  }

  const int idx = sortOptions->currentIndex();
  if (idx < 0) {
    return nullptr;
  }

  const std::shared_ptr<AbstractFilter> filter(m_session->stages()->filterAt(m_curFilter));
  std::shared_ptr<const PageOrderProvider> currentOrderProvider = filter->pageOrderOptions()[idx].provider();
  return (currentOrderProvider && sortingOrderBtn->isChecked()) ? currentOrderProvider->reversed()
                                                                : currentOrderProvider;
}

void MainWindow::updateSortOptions() {
  const ScopedIncDec<int> guard(m_ignorePageOrderingChanges);

  const std::shared_ptr<AbstractFilter> filter(m_session->stages()->filterAt(m_curFilter));

  sortOptions->clear();

  for (const PageOrderOption& opt : filter->pageOrderOptions()) {
    sortOptions->addItem(opt.name());
  }

  sortOptions->setVisible(sortOptions->count() > 0);
  m_sortOrderRow->setVisible(sortOptions->count() > 0);

  pauseSortingBtn->setEnabled(sortOptions->count() > 0);
  if (sortOptions->count() == 0) {
    pauseSortingBtn->setChecked(false);
  }

  if (sortOptions->count() > 0) {
    sortOptions->setCurrentIndex(filter->selectedPageOrder());
  }
}

void MainWindow::resetThumbSequence(const std::shared_ptr<const PageOrderProvider>& pageOrderProvider,
                                    const ThumbnailSequence::SelectionAction selectionAction) {
  if (m_session->thumbnailCache()) {
    const std::shared_ptr<CompositeCacheDrivenTask> task(m_session->createReadinessCheck(m_curFilter));

    m_thumbSequence->setThumbnailFactory(
        std::make_shared<ThumbnailFactory>(m_session->thumbnailCache(), m_maxLogicalThumbSize, task));
  }

  const auto all = currentPageSequence();
  PageSequence visible;
  const bool filtering = pageSizeFilterAvailable();
  m_sizeFilterRow->setVisible(filtering);
  if (m_thumbLayout) {
    m_thumbLayout->listingChanged(currentThumbnailListing());
  }
  updateSizeFilterCounts();
  for (const auto& page : all)
    if (!filtering || pageInSizeFilter(page.id()))
      visible.append(page);
  m_thumbSequence->sizeExcluded = [this](const PageId& p) {
    return m_session->stages() && !m_session->stages()->pageLayoutFilter()->useForSize(p);
  };
  m_thumbSequence->reset(visible, selectionAction, pageOrderProvider);

  if (!m_session->thumbnailCache()) {
    // Empty project.
    assert(m_session->pages()->numImages() == 0);
    m_thumbSequence->setThumbnailFactory(nullptr);
  }

  if (selectionAction != ThumbnailSequence::KEEP_SELECTION) {
    const PageId page(m_session->selectedPage().get(getCurrentView()));
    if (m_thumbSequence->setSelection(page)) {
      // OK
    } else if (m_thumbSequence->setSelection(PageId(page.imageId(), PageId::LEFT_PAGE))) {
      // OK
    } else if (m_thumbSequence->setSelection(PageId(page.imageId(), PageId::RIGHT_PAGE))) {
      // OK
    } else if (m_thumbSequence->setSelection(PageId(page.imageId(), PageId::SINGLE_PAGE))) {
      // OK
    } else {
      // Last resort.
      PageId next = m_thumbSequence->firstPage().id();
      const int oldIndex = all.pageNo(page);
      for (const auto& candidate : visible)
        if (all.pageNo(candidate.id()) > oldIndex) {
          next = candidate.id();
          break;
        }
      m_thumbSequence->setSelection(next);
    }
  }
}

namespace {
// Lays a side panel out before it is painted (1.0.92). Qt lays widgets out from posted events,
// which can come after the first paint of a newly shown panel, so on the first visit of a stage
// its buttons were drawn in a provisional place and then jumped.
void settlePanelLayout(QWidget* panel) {
  if (!panel)
    return;
  panel->ensurePolished();
  for (QWidget* child : panel->findChildren<QWidget*>())
    child->ensurePolished();
  settleCompactWidths(panel);
  for (int pass = 0; pass < 3; ++pass)
    QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
}
// Tab order of the main window (1.0.93): stage list, then the options panel, then the thumbnail
// dock (its 14 toolbar buttons, sort box and thumbnails). Qt follows creation order, which started
// in the thumbnail dock. Moves the dock's focusable widgets behind everything else; it is run again
// whenever an options panel is put in, because a panel built later would otherwise land after them.
void putThumbnailsLastInTabOrder(QWidget* window, QWidget* dock) {
  if (!window || !dock)
    return;
  std::vector<QWidget*> moved;
  for (QWidget* w = window->nextInFocusChain(); w && w != window; w = w->nextInFocusChain()) {
    if (dock->isAncestorOf(w) && w->focusPolicy() != Qt::NoFocus && !w->focusProxy() && w->window() == window)
      moved.push_back(w);
  }
  QWidget* last = nullptr;
  for (QWidget* w = window->previousInFocusChain(); w && w != window; w = w->previousInFocusChain()) {
    if (!dock->isAncestorOf(w) && w != dock && w->focusPolicy() != Qt::NoFocus && w->window() == window) {
      last = w;
      break;
    }
  }
  for (QWidget* w : moved) {
    if (last)
      QWidget::setTabOrder(last, w);
    last = w;
  }
}
}  // namespace

void MainWindow::setOptionsWidget(FilterOptionsWidget* widget, const Ownership ownership) {
  if (isBatchProcessingInProgress()) {
    if (ownership == TRANSFER_OWNERSHIP) {
      delete widget;
    }
    return;
  }

  if (m_optionsWidget != widget) {
    removeWidgetsFromLayout(m_optionsFrameLayout);
  }
  // Delete the old widget we were owning, if any.
  m_optionsWidgetCleanup.clear();

  if (ownership == TRANSFER_OWNERSHIP) {
    m_optionsWidgetCleanup.add(widget);
  }

  if (m_optionsWidget == widget) {
    settlePanelLayout(widget);
    return;
  }

  if (m_optionsWidget) {
    disconnect(m_optionsWidget, SIGNAL(reloadRequested()), this, SLOT(reloadRequested()));
    disconnect(m_optionsWidget, SIGNAL(projectSaveRequested()), this, SLOT(saveProjectTriggered()));
    disconnect(m_optionsWidget, SIGNAL(invalidateThumbnail(const PageId&)), this,
               SLOT(invalidateThumbnail(const PageId&)));
    disconnect(m_optionsWidget, SIGNAL(invalidateThumbnail(const PageInfo&)), this,
               SLOT(invalidateThumbnail(const PageInfo&)));
    disconnect(m_optionsWidget, SIGNAL(invalidateAllThumbnails()), this, SLOT(invalidateAllThumbnails()));
    disconnect(m_optionsWidget, SIGNAL(goToPage(const PageId&)), this, SLOT(goToPage(const PageId&)));
    disconnect(m_optionsWidget, SIGNAL(fixDpiRequested()), this, SLOT(fixDpiDialogRequested()));
  }

  m_optionsFrameLayout->addWidget(widget);
  m_optionsWidget = widget;

  // We use an asynchronous connection here, because the slot
  // will probably delete the options panel, which could be
  // responsible for the emission of this signal.  Qt doesn't
  // like when we delete an object while it's emitting a signal.
  connect(widget, SIGNAL(reloadRequested()), this, SLOT(reloadRequested()), Qt::QueuedConnection);
  // Queued, as the by-name call it replaces was: the save runs after the merge has returned.
  connect(widget, SIGNAL(projectSaveRequested()), this, SLOT(saveProjectTriggered()), Qt::QueuedConnection);
  connect(widget, SIGNAL(invalidateThumbnail(const PageId&)), this, SLOT(invalidateThumbnail(const PageId&)));
  connect(widget, SIGNAL(invalidateThumbnail(const PageInfo&)), this, SLOT(invalidateThumbnail(const PageInfo&)));
  connect(widget, SIGNAL(invalidateAllThumbnails()), this, SLOT(invalidateAllThumbnails()));
  connect(widget, SIGNAL(goToPage(const PageId&)), this, SLOT(goToPage(const PageId&)));
  connect(widget, SIGNAL(fixDpiRequested()), this, SLOT(fixDpiDialogRequested()));
  settlePanelLayout(widget);
  putThumbnailsLastInTabOrder(this, thumbnailsDockWidget);  // (1.0.93)
}  // MainWindow::setOptionsWidget

ImageViewBase* MainWindow::findPrimaryImageView(QWidget* root) {
  if (!root) {
    return nullptr;
  }
  if (auto* tabs = qobject_cast<output::TabbedImageView*>(root)) {
    QWidget* const page = tabs->currentWidget();
    if (page) {
      if (auto* view = Utils::castOrFindChild<ImageViewBase*>(page))
        return view;
      return tabs->lastReadyImageView();
    }
    return nullptr;
  }
  return Utils::castOrFindChild<ImageViewBase*>(root);
}

void MainWindow::applySavedMainAreaViewState(ImageViewBase* view, const SavedMainAreaViewState& state) {
  if (!view) {
    return;
  }
  view->setZoomLevel(state.zoom);
  if (!state.hasScrollNorm) {
    return;
  }
  QScrollBar* const h = view->horizontalScrollBar();
  QScrollBar* const v = view->verticalScrollBar();
  const int hr = h->maximum() - h->minimum();
  const int vr = v->maximum() - v->minimum();
  if (hr <= 0 || vr <= 0) {
    return;
  }
  const double nx = qBound(0.0, state.scrollNormX, 1.0);
  const double ny = qBound(0.0, state.scrollNormY, 1.0);
  h->setValue(h->minimum() + qRound(nx * hr));
  v->setValue(v->minimum() + qRound(ny * vr));
}

void MainWindow::scheduleSavedMainAreaViewStateRestore(const QPointer<ImageViewBase>& view) {
  if (view.isNull()) {
    return;
  }
  const SavedMainAreaViewState state = m_savedMainAreaViewState;
  QTimer::singleShot(0, this, [view, state]() {
    if (view.isNull()) {
      return;
    }
    MainWindow::applySavedMainAreaViewState(view.data(), state);
  });
}

void MainWindow::setImageWidget(QWidget* widget, const Ownership ownership, DebugImages* debugImages, bool overlay) {
  if (isBatchProcessingInProgress() && (widget != m_batchProcessingWidget.get())) {
    if (ownership == TRANSFER_OWNERSHIP) {
      delete widget;
    }
    return;
  }

  // Freeze the visible page before disabling its controls. Disabled palettes
  // otherwise flash in retained toolbars while the next page is loading.
  if (overlay && widget == m_processingIndicationWidget.get() && m_imageFrameLayout->indexOf(widget) < 0)
    m_processingIndicationWidget->setBackdrop(imageViewFrame->grab());

  // Keep the backing store intact while replacing the stack's widgets.
  const bool updatesWereEnabled = imageViewFrame->updatesEnabled();
  imageViewFrame->setUpdatesEnabled(false);
  const auto restoreUpdates
      = qScopeGuard([this, updatesWereEnabled] { imageViewFrame->setUpdatesEnabled(updatesWereEnabled); });
  if (overlay) {
    m_imageFrameLayout->setStackingMode(QStackedLayout::StackAll);
    for (int i = 0; i < m_imageFrameLayout->count(); ++i) {
      auto* previous = m_imageFrameLayout->widget(i);
      if (previous != widget)
        previous->setEnabled(false);
    }
  }
  widget->setEnabled(true);
  if (!overlay && m_imageFrameLayout->count() > 0) {
    QWidget* oldW = m_imageFrameLayout->widget(0);
    if (ImageViewBase* oldView = findPrimaryImageView(oldW)) {
      m_savedMainAreaViewState.zoom = oldView->zoomLevel();
      QScrollBar* const h = oldView->horizontalScrollBar();
      QScrollBar* const v = oldView->verticalScrollBar();
      const int hr = h->maximum() - h->minimum();
      const int vr = v->maximum() - v->minimum();
      if (hr > 0 && vr > 0) {
        m_savedMainAreaViewState.hasScrollNorm = true;
        m_savedMainAreaViewState.scrollNormX = double(h->value() - h->minimum()) / hr;
        m_savedMainAreaViewState.scrollNormY = double(v->value() - v->minimum()) / vr;
      } else {
        m_savedMainAreaViewState.hasScrollNorm = false;
      }
    }
  }

  if (!overlay) {
    removeImageWidget();
    m_imageFrameLayout->setStackingMode(QStackedLayout::StackOne);
  }

  if (ownership == TRANSFER_OWNERSHIP) {
    m_imageWidgetCleanup.add(widget);
  }

  if (!debugImages || debugImages->empty()) {
    if (widget != m_imageFrameLayout->currentWidget()) {
      m_imageFrameLayout->addWidget(widget);
      if (overlay) {
        m_imageFrameLayout->setCurrentWidget(widget);
      }
      if (ImageViewBase* newView = findPrimaryImageView(widget)) {
        scheduleSavedMainAreaViewStateRestore(QPointer<ImageViewBase>(newView));
      }
    }
  } else {
    m_tabbedDebugImages->setEnabled(true);
    m_tabbedDebugImages->addTab(widget, "Main");
    AutoRemovingFile file;
    QString label;
    while (!(file = debugImages->retrieveNext(&label)).get().isNull()) {
      QWidget* view = new DebugImageView(file);
      m_imageWidgetCleanup.add(view);
      m_tabbedDebugImages->addTab(view, label);
    }
    m_imageFrameLayout->addWidget(m_tabbedDebugImages.get());
  }
  if (m_fillScreen.active) {
    // The Output view is built again for every page: its tab bar and preset bar stay hidden.
    applyFillScreenChrome();
    QTimer::singleShot(0, this, [this] {
      if (m_fillScreen.active) {
        if (output::FillZoneEditor* editor = fillScreenEditor())
          editor->setFocus();
      }
    });
  }
}

void MainWindow::removeImageWidget() {
  removeWidgetsFromLayout(m_imageFrameLayout);

  m_tabbedDebugImages->clear();
  // Delete the old widget we were owning, if any.
  m_imageWidgetCleanup.clear();
}

void MainWindow::invalidateThumbnail(const PageId& pageId) {
  m_thumbSequence->invalidateThumbnail(pageId);
  noteProjectInfoChanged();
}

void MainWindow::invalidateThumbnail(const PageInfo& pageInfo) {
  m_thumbSequence->invalidateThumbnail(pageInfo);
  noteProjectInfoChanged();
}

// A page with light content on a dark background: what the Output box "White on black" shows,
// or, before Output has processed the page, what Deskew detected (1.0.93).
bool MainWindow::isWhiteOnBlackPage(const PageId& pageId) const {
  const auto output = m_session->stages()->outputFilter()->settings();
  const bool outputValue = output->getParams(pageId).isBlackOnWhite();
  const ApplicationSettings& app = ApplicationSettings::getInstance();
  if (output->getOutputProcessingParams(pageId).isBlackOnWhiteSetManually()
      || !(app.isBlackOnWhiteDetectionEnabled() && app.isBlackOnWhiteDetectionOutputEnabled()))
    return !outputValue;
  const auto detected = m_session->stages()->deskewFilter()->imageSettings()->getPageParams(pageId);
  return !(detected ? detected->isBlackOnWhite() : outputValue);
}

// 0 all pages, 1 included in / 2 excluded from the size calculation, 3 white on black (1.0.93).
bool MainWindow::pageInSizeFilter(const PageId& pageId) const {
  switch (m_sizeFilter->currentIndex()) {
    case 1:
      return m_session->stages()->pageLayoutFilter()->useForSize(pageId);
    case 2:
      return !m_session->stages()->pageLayoutFilter()->useForSize(pageId);
    case 3:
      return isWhiteOnBlackPage(pageId);
    default:
      return true;
  }
}

// Returns true when the White on black item went away while it was chosen (the filter is then All pages).
bool MainWindow::updateSizeFilterCounts() {
  if (!m_session->stages() || !m_session->pages())
    return false;
  const auto pages = m_session->pages()->toPageSequence(getCurrentView());
  int included = 0, inverted = 0;
  for (const auto& page : pages) {
    if (m_session->stages()->pageLayoutFilter()->useForSize(page.id()))
      ++included;
    if (isWhiteOnBlackPage(page.id()))
      ++inverted;
  }
  const QSignalBlocker block(m_sizeFilter);
  auto counted = [&](const QString& text, int count) {
    return tr("%1 (%2 %3)").arg(text).arg(count).arg(count == 1 ? tr("page") : tr("pages"));
  };
  m_sizeFilter->setItemText(0, counted(tr("All pages"), pages.numPages()));
  m_sizeFilter->setItemText(1, counted(tr("Included in size calculation"), included));
  m_sizeFilter->setItemText(2, counted(tr("Excluded from size calculation"), pages.numPages() - included));
  // Listed only while the project has such pages.
  bool dropped = false;
  if (inverted > 0) {
    const QString text = counted(tr("White on black pages"), inverted);
    if (m_sizeFilter->count() < 4)
      m_sizeFilter->addItem(text);
    else
      m_sizeFilter->setItemText(3, text);
  } else if (m_sizeFilter->count() > 3) {
    dropped = m_sizeFilter->currentIndex() == 3;
    if (dropped)
      m_sizeFilter->setCurrentIndex(0);
    m_sizeFilter->removeItem(3);
  }
  for (int i = 0; i < m_sizeFilter->count(); ++i)
    m_sizeFilter->setItemData(i, m_sizeFilter->itemText(i), Qt::ToolTipRole);
  m_sizeFilter->setToolTip(m_sizeFilter->currentText());
  return dropped;
}

// After a page changed: new counts, and the thumbnails again if the chosen filter now shows other pages.
void MainWindow::refreshPageFilter() {
  const bool dropped = updateSizeFilterCounts();
  if (!pageSizeFilterAvailable())
    return;
  if (!dropped && m_sizeFilter->currentIndex() == 0)
    return;
  if (!dropped) {
    const auto shown = m_thumbSequence->toPageSequence().selectAll();
    std::set<PageId> expected;
    for (const auto& page : currentPageSequence())
      if (pageInSizeFilter(page.id()))
        expected.insert(page.id());
    if (shown == expected)
      return;
  }
  resetThumbSequence(currentPageOrderProvider(), ThumbnailSequence::RESET_SELECTION);
}

void MainWindow::invalidateAllThumbnails() {
  const bool dropped = updateSizeFilterCounts();
  noteProjectInfoChanged();
  if (pageSizeFilterAvailable() && (dropped || m_sizeFilter->currentIndex() != 0)) {
    const auto shown = m_thumbSequence->toPageSequence().selectAll();
    std::set<PageId> expected;
    for (const auto& page : currentPageSequence())
      if (pageInSizeFilter(page.id()))
        expected.insert(page.id());
    if (dropped || shown != expected) {
      resetThumbSequence(currentPageOrderProvider(), ThumbnailSequence::RESET_SELECTION);
      updateMainArea();
      return;
    }
  }
  m_thumbSequence->invalidateAllThumbnails();
}

std::shared_ptr<AbstractCommand<void>> MainWindow::relinkingDialogRequester() {
  class Requester : public AbstractCommand<void> {
   public:
    explicit Requester(MainWindow* wnd) : m_wnd(wnd) {}

    virtual void operator()() {
      if (!m_wnd.isNull()) {
        m_wnd->showRelinkingDialog();
      }
    }

   private:
    QPointer<MainWindow> m_wnd;
  };
  return std::make_shared<Requester>(this);
}

void MainWindow::showRelinkingDialog() {
  if (!isProjectLoaded()) {
    return;
  }

  auto* dialog = new RelinkingDialog(m_session->projectFile(), this);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowModality(Qt::WindowModal);

  m_session->pages()->listRelinkablePaths(dialog->pathCollector());
  dialog->addOutputFolder(m_session->fileNames().outDir());
  for (const RelinkablePath& path : m_session->otherRelinkablePaths()) {
    dialog->pathCollector()(path);
  }

  connect(dialog, &QDialog::accepted, [this, dialog]() { this->performRelinking(dialog->relinker()); });

  dialog->show();
}

void MainWindow::performRelinking(const std::shared_ptr<AbstractRelinker>& relinker) {
  assert(relinker);

  if (!isProjectLoaded()) {
    return;
  }

  m_session->relink(*relinker);
  resetThumbSequence(currentPageOrderProvider());
  m_session->setSelectedPage(m_thumbSequence->selectionLeader().id(), getCurrentView());

  reloadRequested();
}

void MainWindow::goFirstPage() {
  if (isBatchProcessingInProgress() || !isProjectLoaded()) {
    return;
  }

  const PageInfo firstPage(m_thumbSequence->firstPage());
  if (!firstPage.isNull()) {
    goToPage(firstPage.id());
    startEdgeFollow(false, firstPage.id());
  }
}

void MainWindow::goLastPage() {
  if (isBatchProcessingInProgress() || !isProjectLoaded()) {
    return;
  }

  const PageInfo lastPage(m_thumbSequence->lastPage());
  if (!lastPage.isNull()) {
    goToPage(lastPage.id());
    startEdgeFollow(true, lastPage.id());
  }
}

// Home/End in a sorted list (1.0.77): a page that is detected again on its visit (after Apply to…)
// can move away from the end of the list. Then go to the page that is now first or last, a few
// times at most, unless another page was chosen meanwhile.
void MainWindow::startEdgeFollow(const bool last, const PageId& page) {
  m_edgeFollowLast = last;
  m_edgeFollowPage = page;
  m_edgeFollowLeft = currentPageOrderProvider() ? 20 : 0;
}

void MainWindow::continueEdgeFollow() {
  if (m_edgeFollowLeft <= 0 || isBatchProcessingInProgress())
    return;
  if (m_thumbSequence->selectionLeader().id() != m_edgeFollowPage) {
    m_edgeFollowLeft = 0;  // another page was chosen
    return;
  }
  const PageInfo edge(m_edgeFollowLast ? m_thumbSequence->lastPage() : m_thumbSequence->firstPage());
  if (edge.isNull() || edge.id() == m_edgeFollowPage) {
    m_edgeFollowLeft = 0;
    return;
  }
  --m_edgeFollowLeft;
  m_edgeFollowPage = edge.id();
  goToPage(edge.id());
}

void MainWindow::goNextPage() {
  if (isBatchProcessingInProgress() || !isProjectLoaded()) {
    return;
  }

  const PageInfo nextPage(m_thumbSequence->nextPage(m_thumbSequence->selectionLeader().id()));
  if (!nextPage.isNull()) {
    goToPage(nextPage.id());
  }
}

void MainWindow::goPrevPage() {
  if (isBatchProcessingInProgress() || !isProjectLoaded()) {
    return;
  }

  const PageInfo prevPage(m_thumbSequence->prevPage(m_thumbSequence->selectionLeader().id()));
  if (!prevPage.isNull()) {
    goToPage(prevPage.id());
  }
}

void MainWindow::goNextSelectedPage() {
  if (isBatchProcessingInProgress() || !isProjectLoaded()) {
    return;
  }

  const PageInfo nextSelectedPage(m_thumbSequence->nextSelectedPage(m_thumbSequence->selectionLeader().id()));
  if (!nextSelectedPage.isNull()) {
    goToPage(nextSelectedPage.id(), ThumbnailSequence::KEEP_SELECTION);
  }
}

void MainWindow::goPrevSelectedPage() {
  if (isBatchProcessingInProgress() || !isProjectLoaded()) {
    return;
  }

  const PageInfo prevSelectedPage(m_thumbSequence->prevSelectedPage(m_thumbSequence->selectionLeader().id()));
  if (!prevSelectedPage.isNull()) {
    goToPage(prevSelectedPage.id(), ThumbnailSequence::KEEP_SELECTION);
  }
}

void MainWindow::goToPage(const PageId& pageId, const ThumbnailSequence::SelectionAction selectionAction) {
  // Navigation starts from the selected thumbnail, including programmatic selections.
  const auto origin = m_thumbSequence->selectionLeader().id();
  if (!origin.isNull())
    m_lastRequestedPage = origin;
  if (!m_thumbSequence->setSelection(pageId, selectionAction))
    return;
  // Explicit navigation must reveal the active thumbnail even when Follow page
  // was disabled by browsing the list. Keep that preference unchanged.
  thumbView->ensureVisible(m_thumbSequence->selectionLeaderSceneRect(), 20, 20);

  // If the page was already selected, it will be reloaded.
  // That's by design.
  updateMainArea();
}

void MainWindow::currentPageChanged(const PageInfo& pageInfo,
                                    const QRectF& thumbRect,
                                    const ThumbnailSequence::SelectionFlags flags) {
  m_session->setSelectedPage(pageInfo.id(), getCurrentView());

  if ((flags & ThumbnailSequence::SELECTED_BY_USER) || focusButton->isChecked()) {
    if (!(flags & ThumbnailSequence::AVOID_SCROLLING_TO)) {
      const int scrollMargin = 20;  // Keep selected thumbnail away from edge (issue #51).
      thumbView->ensureVisible(thumbRect, scrollMargin, scrollMargin);
    }
  }

  if (flags & ThumbnailSequence::SELECTED_BY_USER) {
    if (isBatchProcessingInProgress()) {
      stopBatchProcessing();
    } else if (!(flags & ThumbnailSequence::REDUNDANT_SELECTION)) {
      // Start loading / processing the newly selected page.
      updateMainArea();
    }
  }

  if ((flags & ThumbnailSequence::SELECTION_CLEARED) && selectionModeBtn->isChecked()) {
    selectionModeBtn->setChecked(false);
  }

  m_session->scheduleAutoSave();
}

void MainWindow::autoSaveProject() {
  saveProjectWithFeedback(m_session->projectFile());
}

void MainWindow::pageContextMenuRequested(const PageInfo& pageInfo_, const QPoint& screenPos, bool selected) {
  if (isBatchProcessingInProgress()) {
    return;
  }
  // Make a copy to prevent it from being invalidated.
  const PageInfo pageInfo = pageInfo_;

  if (!selected) {
    goToPage(pageInfo.id());
  }

  // Parent widget helps correct multi-monitor placement (issue #75).
  QMenu menu(thumbView);
  menu.setStyleSheet("QMenu::separator { height: 1px; background-color: palette(midlight); margin: 5px 8px; }");

  auto& iconProvider = IconProvider::getInstance();
  QAction* insBefore = menu.addAction(iconProvider.getIcon("insert-before"), tr("Insert before…"));
  QAction* insAfter = menu.addAction(iconProvider.getIcon("insert-after"), tr("Insert after…"));

  menu.addSeparator();

  QAction* includeSize = menu.addAction(tr("Include in page-size calculation"));
  QAction* excludeSize = menu.addAction(tr("Exclude from page-size calculation"));
  menu.addSeparator();
  QAction* remove = menu.addAction(iconProvider.getIcon("user-trash"), tr("Remove from project…"));
  m_thumbLayout->addMenuItem(menu);

  QAction* action = menu.exec(screenPos);
  if (action == includeSize || action == excludeSize) {
    auto pages = m_thumbSequence->selectedItems();
    if (pages.empty())
      pages.insert(pageInfo.id());
    for (const auto& p : pages)
      m_session->stages()->pageLayoutFilter()->setUseForSize(p, action == includeSize);
    resetThumbSequence(currentPageOrderProvider(), ThumbnailSequence::RESET_SELECTION);
    updateMainArea();
  } else if (action == insBefore) {
    showInsertFileDialog(BEFORE, pageInfo.imageId());
  } else if (action == insAfter) {
    showInsertFileDialog(AFTER, pageInfo.imageId());
  } else if (action == remove) {
    showRemovePagesDialog(m_thumbSequence->selectedItems());
  }
}  // MainWindow::pageContextMenuRequested

void MainWindow::toggleTwoPageSpreadReadingOrder() {
  if (!isProjectLoaded() || !m_session->pages()) {
    return;
  }
  const Qt::LayoutDirection nextDir
      = (m_session->pages()->layoutDirection() == Qt::LeftToRight) ? Qt::RightToLeft : Qt::LeftToRight;
  m_session->setLayoutDirection(nextDir);
  resetThumbSequence(currentPageOrderProvider(), ThumbnailSequence::KEEP_SELECTION);
  noteProjectInfoChanged();
}

void MainWindow::pastLastPageContextMenuRequested(const QPoint& screenPos) {
  if (!isProjectLoaded()) {
    return;
  }

  QMenu menu(thumbView);
  QAction* insertHere = menu.addAction(IconProvider::getInstance().getIcon("insert-here"), tr("Insert here…"));
  m_thumbLayout->addMenuItem(menu);

  if (menu.exec(screenPos) == insertHere) {
    showInsertFileDialog(BEFORE, ImageId());
  }
}

void MainWindow::thumbViewFocusToggled(const bool checked) {
  const QRectF rect(m_thumbSequence->selectionLeaderSceneRect());
  if (rect.isNull()) {
    // No selected items.
    return;
  }

  if (checked) {
    const int scrollMargin = 20;  // Follow Page: keep thumbnail visible with padding (issue #51).
    thumbView->ensureVisible(rect, scrollMargin, scrollMargin);
  }
}

void MainWindow::thumbViewScrolled() {
  const QRectF rect(m_thumbSequence->selectionLeaderSceneRect());
  if (rect.isNull()) {
    // No items selected.
    return;
  }

  const QRectF viewportRect(thumbView->viewport()->rect());
  const QRectF viewportItemRect(thumbView->viewportTransform().mapRect(rect));

  const double intersectionThreshold = 0.5;
  if ((viewportItemRect.top() >= viewportRect.top())
      && (viewportItemRect.top() + viewportItemRect.height() * intersectionThreshold <= viewportRect.bottom())) {
    // Item is visible.
  } else if ((viewportItemRect.bottom() <= viewportRect.bottom())
             && (viewportItemRect.bottom() - viewportItemRect.height() * intersectionThreshold >= viewportRect.top())) {
    // Item is visible.
  } else {
    focusButton->setChecked(false);
  }
}

void MainWindow::filterSelectionChanged(const QItemSelection& selected) {
  if (m_ignoreSelectionChanges) {
    return;
  }

  if (selected.empty()) {
    return;
  }

  m_scheduler->cancelInteractive();
  // Should not happen, but just in case.
  m_scheduler->cancelBatchJobs();

  const bool wasBelowFixOrientation = isBelowFixOrientation(m_curFilter);
  const bool wasBelowSelectContent = isBelowSelectContent(m_curFilter);
  m_curFilter = selected.front().top();
  // Another stage (Ctrl+1 … Ctrl+6) ends the full-screen Fill zones mode; that stage is shown with
  // the window as it was.
  if (m_fillScreen.active && m_curFilter != m_session->stages()->outputFilterIdx())
    leaveFillScreen();
  const bool nowBelowFixOrientation = isBelowFixOrientation(m_curFilter);
  const bool nowBelowSelectContent = isBelowSelectContent(m_curFilter);

  m_session->stages()->filterAt(m_curFilter)->selected();

  updateSortOptions();

  // Propagate context boxes down the stage list, if necessary.
  if (!wasBelowSelectContent && nowBelowSelectContent) {
    // IMPORTANT: this needs to go before resetting thumbnails,
    // because it may affect them.
    if (m_contentBoxPropagator) {
      m_contentBoxPropagator->propagate(*m_session->pages());
    }  // Otherwise probably no project is loaded.
  }
  // Propagate page orientations (that might have changed) to the "Split Pages" stage.
  if (!wasBelowFixOrientation && nowBelowFixOrientation) {
    // IMPORTANT: this needs to go before resetting thumbnails,
    // because it may affect them.
    if (m_pageOrientationPropagator) {
      m_pageOrientationPropagator->propagate(*m_session->pages());
    }  // Otherwise probably no project is loaded.
  }

  const int horScrollBarPos = thumbView->horizontalScrollBar()->value();
  const int verScrollBarPos = thumbView->verticalScrollBar()->value();

  resetThumbSequence(currentPageOrderProvider(), ThumbnailSequence::KEEP_SELECTION);

  if (!focusButton->isChecked()) {
    thumbView->horizontalScrollBar()->setValue(horScrollBarPos);
    thumbView->verticalScrollBar()->setValue(verScrollBarPos);
  }

  updateMainArea();
}  // MainWindow::filterSelectionChanged

void MainWindow::switchFilter1() {
  filterList->selectRow(0);
}

void MainWindow::switchFilter2() {
  filterList->selectRow(1);
}

void MainWindow::switchFilter3() {
  filterList->selectRow(2);
}

void MainWindow::switchFilter4() {
  filterList->selectRow(3);
}

void MainWindow::switchFilter5() {
  filterList->selectRow(4);
}

void MainWindow::switchFilter6() {
  filterList->selectRow(5);
}

void MainWindow::pageOrderingChanged(int idx) {
  if (m_ignorePageOrderingChanges) {
    return;
  }

  const int horScrollBarPos = thumbView->horizontalScrollBar()->value();
  const int verScrollBarPos = thumbView->verticalScrollBar()->value();

  m_session->stages()->filterAt(m_curFilter)->selectPageOrder(idx);

  resetThumbSequence(currentPageOrderProvider(), ThumbnailSequence::KEEP_SELECTION);

  if (!focusButton->isChecked()) {
    thumbView->horizontalScrollBar()->setValue(horScrollBarPos);
    thumbView->verticalScrollBar()->setValue(verScrollBarPos);
  }
}

void MainWindow::reloadRequested() {
  // A changed White on black box can change the filter list (1.0.93).
  refreshPageFilter();
  // Start loading / processing the current page.
  updateMainArea();
}

void MainWindow::startBatchProcessing() {
  leaveFillScreen();
  ImageLoader::cancelPrefetch();
  cancelRenderAhead();
  cancelFillExport();
  if (isBatchProcessingInProgress() || !isProjectLoaded()) {
    return;
  }

  m_scheduler->cancelInteractive();

  editSourceImagesBtn->setEnabled(false);
  // Use full page sequence in current display order so all pages are processed
  // (fixes batch missing pages when e.g. order is "decreasing deviation" and
  // selection was not at the first page).
  const PageSequence sequence(m_thumbSequence->toPageSequence());
  for (const PageInfo& page : sequence)
    for (int i = 0; i < m_session->stages()->count(); ++i)
      m_session->stages()->filterAt(i)->loadDefaultSettings(page);
  const auto memory = output::estimateBatchMemory(sequence, *m_session->stages()->outputFilter()->settings());
  m_scheduler->beginBatch(memory.pageBytes, memory.fixedBytes);
  std::shared_ptr<CompositeCacheDrivenTask> outputCheck;
  if (m_curFilter == m_session->stages()->outputFilterIdx() && !m_debug)
    outputCheck = m_session->createReadinessCheck(m_curFilter);
  // Settle all cached layout sizes before deciding which exports are current.
  // If any upstream stage needs image analysis, retain the normal full batch:
  // its result may change the project-wide matched page size.
  if (outputCheck)
    for (const PageInfo& page : sequence) {
      output::OutputReadinessCollector ready;
      outputCheck->process(page, &ready);
      if (!ready.reachedOutput || !ready.sourceUnchanged) {
        outputCheck.reset();
        break;
      }
    }
  for (const PageInfo& page : sequence) {
    if (outputCheck) {
      output::OutputReadinessCollector ready;
      outputCheck->process(page, &ready);
      if (ready.current)
        continue;
    }
    m_scheduler->addBatchJob(page, m_session->createPageTask(page, m_curFilter, /*batch=*/true, m_debug));
  }

  focusButton->setChecked(true);

  removeFilterOptionsWidget();
  filterList->setBatchProcessingInProgress(true);
  filterList->setEnabled(false);

  if (!m_scheduler->startBatch()) {
    stopBatchProcessing();
    return;
  }

  PageInfo selectedPage(m_scheduler->batchSelectedPage());
  if (!selectedPage.isNull()) {
    m_thumbSequence->setSelection(selectedPage.id());
  }
  // Display the batch processing screen.
  updateMainArea();
}  // MainWindow::startBatchProcessing

void MainWindow::stopBatchProcessing(MainAreaAction mainArea) {
  if (!isBatchProcessingInProgress()) {
    return;
  }
  // Folder sizes change with a batch run; measure them again afterwards.
  if (m_projectInfoDialog && m_projectInfoDialog->isVisible()) {
    QTimer::singleShot(0, m_projectInfoDialog.data(), &ProjectInfoDialog::refreshAll);
  }

  const PageInfo page(m_scheduler->batchSelectedPage());
  if (!page.isNull()) {
    m_thumbSequence->setSelection(page.id());
  }

  m_scheduler->stopBatch();
  editSourceImagesBtn->setEnabled(!selectedPages().empty());

  filterList->setBatchProcessingInProgress(false);
  filterList->setEnabled(true);

  switch (mainArea) {
    case UPDATE_MAIN_AREA:
      updateMainArea();
      break;
    case CLEAR_MAIN_AREA:
      removeImageWidget();
      break;
  }

  resetThumbSequence(currentPageOrderProvider());
}

void MainWindow::connectScheduler() {
  connect(m_scheduler.get(), &PageJobScheduler::resultArrived, this, &MainWindow::pageJobEnded);
  connect(m_scheduler.get(), &PageJobScheduler::pageResult, this, &MainWindow::pageResult);
  connect(m_scheduler.get(), &PageJobScheduler::renderAheadFinished, this, &MainWindow::renderAheadFinished);
  connect(m_scheduler.get(), &PageJobScheduler::fillExportFinished, this, &MainWindow::fillExportFinished);
  connect(m_scheduler.get(), &PageJobScheduler::previewRenderFinished, this, &MainWindow::previewRenderFinished);
  connect(m_scheduler.get(), &PageJobScheduler::taskDropped, this, &MainWindow::droppedTaskEnded);
  connect(m_scheduler.get(), &PageJobScheduler::batchCompleted, this, &MainWindow::batchCompleted);
  connect(m_scheduler.get(), &PageJobScheduler::batchPageSelected, this,
          [this](const PageId& page) { m_thumbSequence->setSelection(page); });
}

void MainWindow::pageJobEnded(bool cancelled) {
  noteProjectInfoChanged();
  // A processed page may have been detected as white on black (1.0.93); counts only, the list
  // of thumbnails changes only when the White on black item goes away while it is chosen.
  if (!cancelled && updateSizeFilterCounts() && pageSizeFilterAvailable())
    resetThumbSequence(currentPageOrderProvider(), ThumbnailSequence::KEEP_SELECTION);
}

void MainWindow::fillExportFinished(const PageId& page, const FilterResultPtr& result) {
  m_fillExportPage = PageId();
  m_session->noteResult(page, result, m_session->stages()->outputFilterIdx());
  if (reachedStage(result, m_session->stages()->outputFilter())) {
    // The Output tab still shows the page from before the edit; reload it on the next tab switch.
    m_session->stages()->outputFilter()->markOutputRefreshed(page);
    invalidateThumbnail(page);
  }
}

// A page whose tone changed in Preview mode was rendered again.
void MainWindow::previewRenderFinished(const PageId& page, const FilterResultPtr& result) {
  m_session->noteResult(page, result, m_session->stages()->outputFilterIdx());
  const bool ok = reachedStage(result, m_session->stages()->outputFilter());
  if (ok)
    m_session->stages()->outputFilter()->markOutputRefreshed(page);
  invalidateThumbnail(page);
  if (m_preview)
    m_preview->pageRendered(page, ok);
  startPreviewRender();
}

void MainWindow::renderAheadFinished(const PageId& page, const FilterResultPtr& result) {
  m_session->noteResult(page, result, m_session->stages()->outputFilterIdx());
  if (reachedStage(result, m_session->stages()->outputFilter()))
    invalidateThumbnail(page);
}

void MainWindow::pageResult(const BackgroundTaskPtr& task, const FilterResultPtr& result) {
  m_session->noteTaskResult(*task, result);
  if (!isBatchProcessingInProgress()) {
    if (!result->filter()) {
      // Error loading file.  No special action is necessary.
    } else if (result->filter() != m_session->stages()->filterAt(m_curFilter)) {
      // Error from one of the previous filters.
      const int idx = m_session->stages()->findFilter(result->filter());
      assert(idx >= 0);
      m_curFilter = idx;

      ScopedIncDec<int> selectionGuard(m_ignoreSelectionChanges);
      filterList->selectRow(idx);
    }
  }

  // A failed page must stop the batch before displaying its error, whatever filter reports it. Otherwise
  // setImageWidget discards the error panel while batch processing is active.
  if (isBatchProcessingInProgress() && (result->failed() || !result->filter()))
    stopBatchProcessing();

  // This needs to be done even if batch processing is taking place,
  // for instance because thumbnail invalidation is done from here.
  const PageId selection = m_thumbSequence->selectionLeader().id();
  const QRectF oldThumbRect = m_thumbSequence->selectionLeaderSceneRect();
  const bool selectionWasVisible
      = !isBatchProcessingInProgress() && !selection.isNull()
        && thumbView->viewport()->rect().contains(thumbView->mapFromScene(oldThumbRect.center()));
  result->updateUI(this);
  if (m_preview && !m_previewExitPage.isNull()
      && (result->filter() == m_session->stages()->filterAt(m_curFilter) || !result->filter())
      && m_thumbSequence->selectionLeader().id() == m_previewExitPage && m_scheduler->interactiveIdle())
    QTimer::singleShot(0, this, [this] { finishPreviewExit(); });  // the page behind Preview is shown
  if (m_edgeFollowLeft > 0 && !result->failed() && result->filter() == m_session->stages()->filterAt(m_curFilter))
    QTimer::singleShot(0, this, [this] { continueEdgeFollow(); });
  if (selectionWasVisible && m_thumbSequence->selectionLeader().id() == selection) {
    const QRectF thumbRect = m_thumbSequence->selectionLeaderSceneRect();
    // Processing an incomplete thumbnail can move it in a sorted list.
    if (thumbRect != oldThumbRect) {
      thumbView->ensureVisible(thumbRect, 20, 20);
      const auto pages = m_thumbSequence->toPageSequence();
      m_statusBarPanel->updatePage(pages.pageNo(selection) + 1, pages.numPages(), selection);
    }
  }

  if (!isBatchProcessingInProgress() && !result->failed()
      && result->filter() == m_session->stages()->filterAt(m_curFilter)) {
    renderAheadOrPrefetch();
  }
}  // MainWindow::pageResult

void MainWindow::renderAheadOrPrefetch() {
  const auto current = m_thumbSequence->selectionLeader().id();
  const PageInfo next
      = m_navigationDirection < 0 ? m_thumbSequence->prevPage(current) : m_thumbSequence->nextPage(current);
  // Limit speculation to ordinary-sized pages and never generate or modify output files.
  const bool fillZones = isOutputFilter() && m_session->stages()->outputFilter()->fillZoneTabActive();
  if (fillZones && !next.isNull()
      && qint64(next.metadata().size().width()) * next.metadata().size().height() <= 25000000) {
    // Render ahead in Fill Zones: process the next page as its visit would, so the
    // visit only reloads the result. This writes that page's output as any visit does.
    if (m_scheduler->singlePage(PageJobScheduler::SingleJob::RenderAhead) != next.id()) {
      cancelRenderAhead();
      m_scheduler->submitSingle(PageJobScheduler::SingleJob::RenderAhead, next.id(),
                                m_session->createPageTask(next, m_curFilter, false, false));
    }
  } else if (!next.isNull() && qint64(next.metadata().size().width()) * next.metadata().size().height() <= 25000000)
    ImageLoader::prefetch(next.imageId(), next.metadata().dpi(),
                          m_curFilter == m_session->stages()->findFilter(m_session->stages()->outputFilter())
                              ? m_session->fileNames().filePathFor(next.id())
                              : QString());
}

void MainWindow::batchCompleted() {
  stopBatchProcessing();

  QApplication::alert(this);  // Flash the taskbar entry.
  if (m_checkBeepWhenFinished()) {
    batch_end_alarm::sound();
  }

  if (m_session->selectedPage().get(getCurrentView()) == m_thumbSequence->lastPage().id()) {
    // If batch processing finished at the last page, jump to the first one.
    goFirstPage();
  }
}

// A task that is cancelled late (the user moved on, a batch was stopped) can still finish
// storing its work: the output file and its record, or a content box. Its result is dropped,
// so nothing else looks at the page again; without this its thumbnail kept the question mark
// of an unprocessed page while the page itself was up to date (1.0.100).
void MainWindow::droppedTaskEnded(const BackgroundTaskPtr& task) {
  if (const auto* pageTask = dynamic_cast<const LoadFileTask*>(task.get())) {
    invalidateThumbnail(pageTask->pageId());
  }
}

void MainWindow::debugToggled(const bool enabled) {
  m_debug = enabled;
}

void MainWindow::fixDpiDialogRequested() {
  if (isBatchProcessingInProgress() || !isProjectLoaded()) {
    return;
  }

  assert(!m_fixDpiDialog);
  m_fixDpiDialog = new FixDpiDialog(m_session->pages()->toImageFileInfo(), this);
  m_fixDpiDialog->setAttribute(Qt::WA_DeleteOnClose);
  m_fixDpiDialog->setWindowModality(Qt::WindowModal);

  connect(m_fixDpiDialog, SIGNAL(accepted()), SLOT(fixedDpiSubmitted()));

  m_fixDpiDialog->show();
}

void MainWindow::fixedDpiSubmitted() {
  assert(m_fixDpiDialog);
  assert(m_session->pages());
  assert(m_thumbSequence);

  const PageInfo selectedPageBefore(m_thumbSequence->selectionLeader());

  m_session->pages()->updateMetadataFrom(m_fixDpiDialog->files());

  // The thumbnail list also stores page metadata, including the DPI.
  resetThumbSequence(m_thumbSequence->pageOrderProvider(), ThumbnailSequence::KEEP_SELECTION);

  const PageInfo selectedPageAfter(m_thumbSequence->selectionLeader());

  // Reload if the current page was affected.
  // Note that imageId() isn't supposed to change - we check just in case.
  if ((selectedPageBefore.imageId() != selectedPageAfter.imageId())
      || (selectedPageBefore.metadata() != selectedPageAfter.metadata())) {
    reloadRequested();
  }
}

void MainWindow::saveProjectTriggered() {
  saveProject();
}

void MainWindow::saveProjectAsTriggered() {
  saveProjectAs();
}

bool MainWindow::saveProject() {
  if (m_session->projectFile().isEmpty()) {
    return saveProjectAs();
  }

  if (!saveProjectWithFeedback(m_session->projectFile())) {
    return false;
  }
  updateWindowTitle();
  return true;
}

QString MainWindow::chooseProjectFileToSave(const QString& projectDir) {
  if (m_projectFileChooser) {
    return m_projectFileChooser(projectDir);
  }
  return QFileDialog::getSaveFileName(this, QString(), projectDir, tr("ScanTailor projects") + " (*.ScanTailor)");
}

bool MainWindow::saveProjectAs() {
  // XXX: this function is duplicated in OutOfMemoryDialog.

  QString projectDir;
  if (!m_session->projectFile().isEmpty()) {
    projectDir = QFileInfo(m_session->projectFile()).absolutePath();
  } else {
    projectDir = ApplicationSettings::getInstance().getLastProjectDir();
  }

  QString projectFile(chooseProjectFileToSave(projectDir));
  if (projectFile.isEmpty()) {
    return false;
  }

  if (!projectFile.endsWith(".ScanTailor", Qt::CaseInsensitive)) {
    projectFile += ".ScanTailor";
  }

  if (!saveProjectWithFeedback(projectFile)) {
    return false;
  }
  m_session->setProjectFile(projectFile);
  updateWindowTitle();

  ApplicationSettings::getInstance().setLastProjectDir(QFileInfo(projectFile).absolutePath());

  RecentProjects rp;
  rp.read();
  rp.setMostRecent(projectFile);
  rp.write();
  return true;
}  // MainWindow::saveProjectAs

void MainWindow::newProject() {
  if (!closeProjectInteractive()) {
    return;
  }

  // It will delete itself when it's done.
  auto* context = new ProjectCreationContext(this);
  connect(context, SIGNAL(done(ProjectCreationContext*)), this, SLOT(newProjectCreated(ProjectCreationContext*)));
}

void MainWindow::importPdf() {
  if (!closeProjectInteractive()) {
    return;
  }
  ApplicationSettings& settings = ApplicationSettings::getInstance();
  const QString lastDir = settings.getPdfImportDir();
  const QString pdfPath = QFileDialog::getOpenFileName(this, tr("Import PDF"), lastDir, tr("PDF files (*.pdf)"));
  if (pdfPath.isEmpty()) {
    return;
  }
  settings.setPdfImportDir(QFileInfo(pdfPath).absolutePath());
  const QString folder = importPdfFile(pdfPath);
  if (folder.isEmpty()) {
    return;
  }
  // New project, with the written pages already in it.
  auto* context = new ProjectCreationContext(this, folder);
  connect(context, SIGNAL(done(ProjectCreationContext*)), this, SLOT(newProjectCreated(ProjectCreationContext*)));
}

QString MainWindow::importPdfFile(const QString& pdfPath, const std::function<bool(PdfImportDialog&)>& dialogHook) {
  QApplication::setOverrideCursor(Qt::WaitCursor);
  const pdf_import::Info info = pdf_import::inspect(pdfPath);
  QApplication::restoreOverrideCursor();
  if (!info.error.isEmpty()) {
    QMessageBox::warning(this, tr("Import PDF"), info.error);
    return {};
  }
  PdfImportDialog dialog(pdfPath, info, this);
  dialog.setWindowModality(Qt::WindowModal);
  const bool accepted = dialogHook ? dialogHook(dialog) : dialog.exec() == QDialog::Accepted;
  if (!accepted) {
    return {};
  }
  const pdf_import::Options options = dialog.options();
  QProgressDialog progress(tr("Writing the pages as TIFF files…"), tr("Cancel"), 0, info.pageCount, this);
  progress.setObjectName("pdfImportProgress");
  progress.setWindowTitle(tr("Import PDF"));
  progress.setWindowModality(Qt::WindowModal);
  progress.setMinimumDuration(300);
  const pdf_import::Result result = pdf_import::extract(pdfPath, options, [&](int done, int total) {
    progress.setValue(done);
    progress.setLabelText(tr("Writing page %1 of %2…").arg(std::min(done + 1, total)).arg(total));
    QCoreApplication::processEvents();
    return !progress.wasCanceled();
  });
  progress.reset();
  if (result.canceled) {
    return {};
  }
  if (!result.error.isEmpty()) {
    QMessageBox::warning(this, tr("Import PDF"), result.error);
    return {};
  }
  return options.outDir;
}

void MainWindow::newProjectCreated(ProjectCreationContext* context) {
  auto pages = std::make_shared<ProjectPages>(context->files(), ProjectPages::AUTO_PAGES, context->layoutDirection());
  switchToNewProject(pages, context->outDir());
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
  if (!m_closing && !m_projectDropPending && !isBatchProcessingInProgress()
      && (event->possibleActions() & Qt::CopyAction) && !droppedProjectPath(event->mimeData()).isEmpty()) {
    event->setDropAction(Qt::CopyAction);
    event->accept();
  } else {
    event->ignore();
  }
}

void MainWindow::dropEvent(QDropEvent* event) {
  const auto path = droppedProjectPath(event->mimeData());
  if (m_closing || m_projectDropPending || isBatchProcessingInProgress() || !(event->possibleActions() & Qt::CopyAction)
      || path.isEmpty()) {
    event->ignore();
    return;
  }
  // Opening can replace the child widget under the pointer. Finish the drop
  // first, then use the normal close/save prompt and project-opening flow.
  event->setDropAction(Qt::CopyAction);
  event->accept();
  m_projectDropPending = true;
  QTimer::singleShot(0, this, [this, path] {
    const auto clearPending = qScopeGuard([this] { m_projectDropPending = false; });
    if (!m_closing && !isBatchProcessingInProgress() && closeProjectInteractive()) {
      openProject(path);
    }
  });
}

void MainWindow::openProject() {
  if (!closeProjectInteractive()) {
    return;
  }

  const QString projectDir(ApplicationSettings::getInstance().getLastProjectDir());
  const QString projectFile(QFileDialog::getOpenFileName(this, tr("Open project"), projectDir,
                                                         tr("ScanTailor projects") + " (*.ScanTailor)"));
  if (projectFile.isEmpty()) {
    // Cancelled by user.
    return;
  }

  openProject(projectFile);
}

void MainWindow::openProject(const QString& projectFile) {
  QFile file(projectFile);
  if (!file.open(QIODevice::ReadOnly)) {
    QMessageBox::warning(this, tr("Error"), tr("Unable to open the project file."));
    return;
  }

  QDomDocument doc;
  if (!doc.setContent(&file)) {
    QMessageBox::warning(this, tr("Error"), tr("The project file is broken."));
    return;
  }

  file.close();

  auto* context = new ProjectOpeningContext(this, projectFile, doc);
  connect(context, SIGNAL(done(ProjectOpeningContext*)), SLOT(projectOpened(ProjectOpeningContext*)));
  context->proceed();
}

void MainWindow::projectOpened(ProjectOpeningContext* context) {
  RecentProjects rp;
  rp.read();
  rp.setMostRecent(context->projectFile());
  rp.write();

  ApplicationSettings::getInstance().setLastProjectDir(QFileInfo(context->projectFile()).absolutePath());

  switchToNewProject(context->projectReader()->pages(), context->projectReader()->outputDirectory(),
                     context->projectFile(), context->projectReader());
}

void MainWindow::closeProject() {
  closeProjectInteractive();
}

void MainWindow::openSettingsDialog() {
  auto* dialog = new SettingsDialog(this);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowModality(Qt::WindowModal);
  connect(dialog, SIGNAL(settingsChanged()), this, SLOT(onSettingsChanged()));
  dialog->show();
}

void MainWindow::openDefaultParamsDialog() {
  auto* dialog = new DefaultParamsDialog(this);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowModality(Qt::WindowModal);
  dialog->show();
}

void MainWindow::onSettingsChanged() {
  ApplicationSettings& settings = ApplicationSettings::getInstance();
  bool needInvalidate = true;

  static_cast<Application*>(qApp)->installLanguage(settings.getLanguage());

  if (m_session->thumbnailCache()) {
    const QSize maxThumbSize = settings.getThumbnailQuality();
    if (m_session->thumbnailCache()->getMaxThumbSize() != maxThumbSize) {
      m_session->thumbnailCache()->setMaxThumbSize(maxThumbSize);
    }
  }

  m_thumbLayout->reloadFromSettings();

  const QSizeF maxLogicalThumbSize = settings.getMaxLogicalThumbnailSize();
  if (m_maxLogicalThumbSize != maxLogicalThumbSize) {
    m_maxLogicalThumbSize = maxLogicalThumbSize;
    updateMaxLogicalThumbSize();
    needInvalidate = false;
  }

  if (needInvalidate) {
    m_thumbSequence->invalidateAllThumbnails();
  }
}

void MainWindow::showAboutDialog() {
  Ui::AboutDialog ui;
  auto* dialog = new QDialog(this);
  ui.setupUi(dialog);
  ui.version->setText(QString(tr("version ")) + QString::fromUtf8(VERSION));

  QResource license(":/GPLv3.html");
  ui.licenseViewer->setHtml(QString::fromUtf8((const char*) license.data(), static_cast<int>(license.size())));

  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowModality(Qt::WindowModal);
  dialog->show();
}

/**
 * This function is called asynchronously, always from the main thread.
 */
void MainWindow::handleOutOfMemorySituation() {
  deleteLater();

  m_outOfMemoryDialog->setParams(m_session->projectFile(), m_session->stages(), m_session->pages(),
                                 m_session->selectedPage(), m_session->fileNames());
  m_outOfMemoryDialog->setProjectExtras(m_session->created(), m_session->comicBook());

  closeProjectWithoutSaving();

  m_outOfMemoryDialog->setAttribute(Qt::WA_DeleteOnClose);
  m_outOfMemoryDialog.release()->show();
}

/**
 * Note: the removed widgets are not deleted.
 */
void MainWindow::removeWidgetsFromLayout(QLayout* layout) {
  QLayoutItem* child;
  while ((child = layout->takeAt(0))) {
    delete child;
  }
}

void MainWindow::removeFilterOptionsWidget() {
  removeWidgetsFromLayout(m_optionsFrameLayout);
  // Delete the old widget we were owning, if any.
  m_optionsWidgetCleanup.clear();

  m_optionsWidget = nullptr;
}

void MainWindow::updateProjectActions() {
  const bool loaded = isProjectLoaded();
  editSourceImagesBtn->setEnabled(loaded && !isBatchProcessingInProgress() && !selectedPages().empty());
  actionSaveProject->setEnabled(loaded);
  actionSaveProjectAs->setEnabled(loaded);
  actionFixDpi->setEnabled(loaded);
  actionRelinking->setEnabled(loaded);
  actionReverseTwoPageOrder->setEnabled(loaded);
  if (m_projectInfoAction) {
    m_projectInfoAction->setEnabled(loaded);
  }
  if (m_previewAction) {
    m_previewAction->setEnabled(loaded);
    m_previewFromStartAction->setEnabled(loaded);
  }
  if (m_comicBookAction) {
    m_comicBookAction->setEnabled(loaded);
  }
}

bool MainWindow::isBatchProcessingInProgress() const {
  return m_scheduler->batchRunning();
}

bool MainWindow::isProjectLoaded() const {
  return !m_session->fileNames().outDir().isEmpty();
}

bool MainWindow::isBelowSelectContent() const {
  return isBelowSelectContent(m_curFilter);
}

bool MainWindow::isBelowSelectContent(const int filterIdx) const {
  return filterIdx > m_session->stages()->selectContentFilterIdx();
}

bool MainWindow::isBelowFixOrientation(int filterIdx) const {
  return filterIdx > m_session->stages()->fixOrientationFilterIdx();
}

bool MainWindow::isOutputFilter() const {
  return isOutputFilter(m_curFilter);
}

bool MainWindow::isOutputFilter(const int filterIdx) const {
  return filterIdx == m_session->stages()->outputFilterIdx();
}

PageView MainWindow::getCurrentView() const {
  return m_session->stages()->filterAt(m_curFilter)->getView();
}

void MainWindow::updateMainArea() {
  if (m_session->pages()->numImages() == 0) {
    filterList->setBatchProcessingPossible(false);
    setDockWidgetsVisible(false);
    showNewOpenProjectPanel();
    m_statusBarPanel->clear();
  } else if (isBatchProcessingInProgress()) {
    filterList->setBatchProcessingPossible(false);
    setImageWidget(m_batchProcessingWidget.get(), KEEP_OWNERSHIP);
  } else {
    setDockWidgetsVisible(true);
    const PageInfo page(m_thumbSequence->selectionLeader());
    if (page.isNull()) {
      filterList->setBatchProcessingPossible(false);
      removeImageWidget();
      removeFilterOptionsWidget();
    } else {
      // Note that loadPageInteractive may reset it to false.
      filterList->setBatchProcessingPossible(true);
      PageSequence pageSequence = m_thumbSequence->toPageSequence();
      if (pageSequence.numPages() > 0) {
        m_statusBarPanel->updatePage(pageSequence.pageNo(page.id()) + 1, pageSequence.numPages(), page.id());
      }
      loadPageInteractive(page);
    }
  }
}

bool MainWindow::checkReadyForOutput(const PageId* ignore) const {
  return m_session->stages()->pageLayoutFilter()->checkReadyForOutput(*m_session->pages(), ignore);
}

void MainWindow::connectFillExport() {
  m_session->stages()->outputFilter()->connectFillZonesEdited(this, SLOT(scheduleFillExport(const PageId&)));
}

void MainWindow::scheduleFillExport(const PageId& page) {
  // Every edit restarts the wait; an export for older zones is useless, so it stops.
  cancelFillExport();
  if (isBatchProcessingInProgress() || page.isNull())
    return;
  m_fillExportPage = page;
  m_fillExportTimer.start();
}

void MainWindow::startFillExport() {
  const PageInfo current = m_thumbSequence->selectionLeader();
  const bool exportRunning = m_scheduler->singleRunning(PageJobScheduler::SingleJob::FillExport);
  if (m_fillExportPage.isNull() || exportRunning || isBatchProcessingInProgress() || !isProjectLoaded()
      || !isOutputFilter() || !m_session->stages()->outputFilter()->fillZoneTabActive()
      || current.id() != m_fillExportPage) {
    if (!exportRunning)
      m_fillExportPage = PageId();
    return;
  }
  m_scheduler->submitSingle(PageJobScheduler::SingleJob::FillExport, current.id(),
                            m_session->createPageTask(current, m_curFilter, false, false));
}

void MainWindow::cancelFillExport() {
  m_fillExportTimer.stop();
  m_scheduler->cancelSingle(PageJobScheduler::SingleJob::FillExport);
  m_fillExportPage = PageId();
}

void MainWindow::cancelRenderAhead() {
  m_scheduler->cancelSingle(PageJobScheduler::SingleJob::RenderAhead);
}

void MainWindow::loadPageInteractive(const PageInfo& page) {
  assert(!isBatchProcessingInProgress());
  if (!m_lastRequestedPage.isNull() && m_lastRequestedPage != page.id()) {
    const auto sequence = m_thumbSequence->toPageSequence();
    const int previous = sequence.pageNo(m_lastRequestedPage), current = sequence.pageNo(page.id());
    if (previous >= 0 && current >= 0)
      m_navigationDirection = current < previous ? -1 : 1;
  }
  m_lastRequestedPage = page.id();

  m_scheduler->cancelInteractive();

  if (isOutputFilter() && !checkReadyForOutput(&page.id())) {
    filterList->setBatchProcessingPossible(false);

    const QString errText(
        tr("Output is not yet possible, as the final size"
           " of pages is not yet known.\nTo determine it,"
           " run batch processing at \"Select Content\" or"
           " \"Margins\"."));

    removeFilterOptionsWidget();
    setImageWidget(new ErrorWidget(errText), TRANSFER_OWNERSHIP);
    return;
  }

  for (int i = 0; i < m_session->stages()->count(); i++) {
    m_session->stages()->filterAt(i)->loadDefaultSettings(page);
  }

  if (!isBatchProcessingInProgress()) {
    if (m_imageFrameLayout->indexOf(m_processingIndicationWidget.get()) != -1) {
      m_processingIndicationWidget->processingRestartedEffect();
    }
    bool currentWidgetIsImage = (Utils::castOrFindChild<ImageViewBase*>(m_imageFrameLayout->widget(0)) != nullptr);
    setImageWidget(m_processingIndicationWidget.get(), KEEP_OWNERSHIP, nullptr, currentWidgetIsImage);
    m_session->stages()->filterAt(m_curFilter)->preUpdateUI(this, page);
  }

  assert(m_session->thumbnailCache());

  ImageLoader::cancelPrefetch();
  // A render-ahead of this very page keeps running; the visit waits for it in the
  // output task's page lock and then reuses its result. Any other is dropped.
  if (m_scheduler->singlePage(PageJobScheduler::SingleJob::RenderAhead) != page.id())
    cancelRenderAhead();
  // A running background export of this page is kept the same way; a pending one is dropped,
  // because this visit processes the page itself.
  if (m_fillExportPage != page.id() || !m_scheduler->singleRunning(PageJobScheduler::SingleJob::FillExport))
    cancelFillExport();
  m_scheduler->cancelInteractive();
  m_scheduler->submitInteractive(page, m_session->createPageTask(page, m_curFilter, false, m_debug));
}  // MainWindow::loadPageInteractive

void MainWindow::updateWindowTitle() {
  QString projectName;

  if (m_session->projectFile().isEmpty()) {
    projectName = tr("Unnamed");
  } else {
    projectName = QFileInfo(m_session->projectFile()).completeBaseName();
  }
  const QString version(QString::fromUtf8(VERSION));
  setWindowTitle(tr("%2 - ScanTailor Alternative %3 [%1bit]").arg(sizeof(void*) * 8).arg(projectName).arg(version));
}

/**
 * \brief Closes the currently project, prompting to save it if necessary.
 *
 * \return true if the project was closed, false if the user cancelled the process or the save failed.
 */
bool MainWindow::closeProjectInteractive() {
  if (!isProjectLoaded()) {
    return true;
  }

  ProjectSession::CloseCheck check = ProjectSession::CloseCheck::BackupFailed;
  if (!m_session->projectFile().isEmpty()) {
    check = m_session->checkBeforeClose();
  }
  if (check == ProjectSession::CloseCheck::Unchanged) {
    // The project hasn't really changed.
    closeProjectWithoutSaving();
    return true;
  }

  if (check == ProjectSession::CloseCheck::BackupFailed) {
    // No project file yet, or the backup file could not be written: save as the user chooses.
    switch (promptProjectSave()) {
      case SAVE:
        // A cancelled picker or a failed write keeps the project open: closing now would lose the edits.
        if (!saveProject()) {
          return false;
        }
        break;
      case DONT_SAVE:
        break;
      case CANCEL:
        return false;
    }
    closeProjectWithoutSaving();
    return true;
  }

  switch (promptProjectSave()) {
    case SAVE:
      switch (choiceBeforeWriting(this, *m_session, m_session->projectFile())) {
        case PartialProjectPrompt::Choice::Overwrite:
          if (!m_session->replaceProjectFileWithBackup()) {
            QMessageBox::warning(this, tr("Error"), tr("Error saving the project file!"));
            return false;
          }
          break;
        case PartialProjectPrompt::Choice::SaveAs:
          // The backup is named after the file the project is saved to now; remove the old one first.
          m_session->discardBackup();
          if (!saveProjectAs()) {
            return false;
          }
          break;
        case PartialProjectPrompt::Choice::Cancel:
          return false;
      }
      // fall through
    case DONT_SAVE:
      m_session->discardBackup();
      break;
    case CANCEL:
      return false;
  }

  closeProjectWithoutSaving();
  return true;
}  // MainWindow::closeProjectInteractive

void MainWindow::closeProjectWithoutSaving() {
  m_lastRequestedPage = PageId();
  m_navigationDirection = 1;
  ImageLoader::cancelPrefetch();
  cancelRenderAhead();
  cancelFillExport();
  auto pages = std::make_shared<ProjectPages>();
  switchToNewProject(pages, QString());
}

bool MainWindow::saveProjectWithFeedback(const QString& projectFile) {
  switch (choiceBeforeWriting(this, *m_session, projectFile)) {
    case PartialProjectPrompt::Choice::Overwrite:
      break;
    case PartialProjectPrompt::Choice::SaveAs:
      return saveProjectAs();
    case PartialProjectPrompt::Choice::Cancel:
      return false;
  }
  if (!m_session->save(projectFile)) {
    QMessageBox::warning(this, tr("Error"), tr("Error saving the project file!"));
    return false;
  }
  QMainWindow::statusBar()->showMessage(tr("Project saved: %1").arg(QFileInfo(projectFile).fileName()), 5000);
  noteProjectInfoChanged();
  return true;
}

/**
 * Note: showInsertFileDialog(BEFORE, ImageId()) is legal and means inserting at the end.
 */
void MainWindow::showInsertFileDialog(BeforeOrAfter beforeOrAfter, const ImageId& existing) {
  if (isBatchProcessingInProgress() || !isProjectLoaded()) {
    return;
  }
  // We need to filter out files already in project (issue #88: use normalized paths so
  // dialog and project paths compare correctly when project already has images).
  class ProxyModel : public QSortFilterProxyModel {
   public:
    explicit ProxyModel(const ProjectPages& pages) {
      setDynamicSortFilter(true);

      const PageSequence sequence(pages.toPageSequence(IMAGE_VIEW));
      for (const PageInfo& page : sequence) {
        const QString path(QFileInfo(page.imageId().filePath()).absoluteFilePath());
        if (!path.isEmpty()) {
          m_inProjectPaths.insert(QDir::cleanPath(path));
        }
      }
    }

   protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override {
      const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
      const QVariant data(idx.data(QFileSystemModel::FilePathRole));
      if (data.isNull()) {
        return true;
      }
      const QString path(QDir::cleanPath(QFileInfo(data.toString()).absoluteFilePath()));
      return !m_inProjectPaths.contains(path);
    }

    bool lessThan(const QModelIndex& left, const QModelIndex& right) const override { return left.row() < right.row(); }

   private:
    QSet<QString> m_inProjectPaths;
  };

  QString dialogDir;
  if (existing.isNull()) {
    dialogDir
        = m_session->projectFile().isEmpty() ? QDir::homePath() : QFileInfo(m_session->projectFile()).absolutePath();
  } else {
    dialogDir = QFileInfo(existing.filePath()).absolutePath();
    if (dialogDir.isEmpty()) {
      dialogDir
          = m_session->projectFile().isEmpty() ? QDir::homePath() : QFileInfo(m_session->projectFile()).absolutePath();
    }
  }
  auto dialog = std::make_unique<QFileDialog>(this, tr("Files to insert"), dialogDir);
  dialog->setFileMode(QFileDialog::ExistingFiles);
  // A proxy model makes this STA's own chooser, so it needs the plain icons (see FileChooserIcons.h).
  dialog->setProxyModel(new ProxyModel(*m_session->pages()));
  file_chooser::usePlainIcons(*dialog);
  dialog->setNameFilter(tr("Images not in project (%1)").arg(imagefiles::scanNameFilter()));
  // XXX: Adding individual pages from a multi-page TIFF where
  // some of the pages are already in project is not supported right now.
  if (dialog->exec() != QDialog::Accepted) {
    return;
  }

  insertFiles(beforeOrAfter, existing, dialog->selectedFiles());
}  // MainWindow::showInsertFileDialog

void MainWindow::insertFiles(BeforeOrAfter beforeOrAfter, const ImageId& existing, QStringList files) {
  if (files.empty()) {
    return;
  }

  // The order of items returned by QFileDialog is platform-dependent,
  // so we enforce our own ordering.
  std::sort(files.begin(), files.end(), SmartFilenameOrdering());

  // I suspect on some platforms it may be possible to select the same file twice,
  // so to be safe, remove duplicates.
  files.erase(std::unique(files.begin(), files.end()), files.end());


  std::vector<ImageFileInfo> newFiles;
  std::vector<QString> loadedFiles;
  std::vector<QString> failedFiles;  // Those we failed to read metadata from.
  // Keep the sorted (name) order: the insert loop below places the files in this order.
  for (int i = 0; i < files.size(); ++i) {
    const QFileInfo fileInfo(files[i]);
    ImageFileInfo imageFileInfo(fileInfo, std::vector<ImageMetadata>());

    const ImageMetadataLoader::Status status = ImageMetadataLoader::load(
        files.at(i), [&](const ImageMetadata& metadata) { imageFileInfo.imageInfo().push_back(metadata); });

    if (status == ImageMetadataLoader::LOADED) {
      newFiles.push_back(imageFileInfo);
      loadedFiles.push_back(fileInfo.absoluteFilePath());
    } else {
      failedFiles.push_back(fileInfo.absoluteFilePath());
    }
  }

  if (!failedFiles.empty()) {
    auto errDialog = std::make_unique<LoadFilesStatusDialog>(this);
    errDialog->setLoadedFiles(loadedFiles);
    errDialog->setFailedFiles(failedFiles);
    errDialog->setOkButtonName(QString(" %1 ").arg(tr("Skip failed files")));
    if ((errDialog->exec() != QDialog::Accepted) || loadedFiles.empty()) {
      return;
    }
  }

  // Check if there is at least one DPI that's not OK.
  if (std::find_if(newFiles.begin(), newFiles.end(), [&](const ImageFileInfo& p) -> bool { return !p.isDpiOK(); })
      != newFiles.end()) {
    auto dpiDialog = std::make_unique<FixDpiDialog>(newFiles, this);
    dpiDialog->setWindowModality(Qt::WindowModal);
    if (dpiDialog->exec() != QDialog::Accepted) {
      return;
    }

    newFiles = dpiDialog->files();
  }

  // Actually insert the new pages, in name order. BEFORE: every image goes in front of the
  // same existing page, so they line up in order. AFTER: every image goes after the one
  // inserted just before it (inserting all after the existing page would reverse them).
  ImageId anchor = existing;
  for (const ImageFileInfo& file : newFiles) {
    int imageNum = -1;  // Zero-based image number in a multi-page TIFF.
    for (const ImageMetadata& metadata : file.imageInfo()) {
      ++imageNum;

      const int numSubPages = ProjectPages::adviseNumberOfLogicalPages(metadata, OrthogonalRotation());
      const ImageInfo imageInfo(ImageId(file.fileInfo(), imageNum), metadata, numSubPages, false, false);
      insertImage(imageInfo, beforeOrAfter, anchor);
      if (beforeOrAfter == AFTER) {
        anchor = imageInfo.id();
      }
    }
  }
}  // MainWindow::insertFiles

void MainWindow::showRemovePagesDialog(const std::set<PageId>& pages) {
  auto dialog = std::make_unique<QDialog>(this);
  Ui::RemovePagesDialog ui;
  ui.setupUi(dialog.get());
  ui.icon->setPixmap(style()->standardIcon(QStyle::SP_MessageBoxQuestion).pixmap(48, 48));

  ui.text->setText(tr("Remove %n page(s) from the project?", nullptr, int(pages.size())));

  QPushButton* removeBtn = ui.buttonBox->button(QDialogButtonBox::Ok);
  removeBtn->setText(tr("Remove"));

  dialog->setWindowModality(Qt::WindowModal);
  if (dialog->exec() == QDialog::Accepted) {
    removeFromProject(pages);
    m_session->eraseOutputFiles(pages);
  }
}

/**
 * Note: insertImage(..., BEFORE, ImageId()) is legal and means inserting at the end.
 */
void MainWindow::insertImage(const ImageInfo& newImage, BeforeOrAfter beforeOrAfter, ImageId existing) {
  std::vector<PageInfo> pages(m_session->insertImage(newImage, beforeOrAfter, existing, getCurrentView()));

  if (beforeOrAfter == BEFORE) {
    // The second one will be inserted first, then the first
    // one will be inserted BEFORE the second one.
    std::reverse(pages.begin(), pages.end());
  }

  for (const PageInfo& pageInfo : pages) {
    m_thumbSequence->insert(pageInfo, beforeOrAfter, existing);
    existing = pageInfo.imageId();
  }
  updateSizeFilterCounts();
}

void MainWindow::removeFromProject(const std::set<PageId>& pages) {
  m_scheduler->cancelPages(pages);

  m_session->pages()->removePages(pages);
  m_session->problems().removePages(pages);

  const PageSequence itemsInOrder = m_thumbSequence->toPageSequence();
  std::set<PageId> newSelection;

  bool selectFirstNonDeleted = false;
  if (itemsInOrder.numPages() > 0) {
    // if first page was deleted select first not deleted page
    // otherwise select last not deleted page from beginning
    selectFirstNonDeleted = pages.find(itemsInOrder.pageAt(0).id()) != pages.end();

    PageId lastNonDeleted;
    for (const PageInfo& page : itemsInOrder) {
      const PageId& id = page.id();
      const bool wasDeleted = (pages.find(id) != pages.end());

      if (!wasDeleted) {
        if (selectFirstNonDeleted) {
          m_thumbSequence->setSelection(id);
          newSelection.insert(id);
          break;
        } else {
          lastNonDeleted = id;
        }
      } else if (!selectFirstNonDeleted && !lastNonDeleted.isNull()) {
        m_thumbSequence->setSelection(lastNonDeleted);
        newSelection.insert(lastNonDeleted);
        break;
      }
    }

    m_thumbSequence->removePages(pages);

    if (newSelection.empty()) {
      // fallback to old behaviour
      if (m_thumbSequence->selectionLeader().isNull()) {
        m_thumbSequence->setSelection(m_thumbSequence->firstPage().id());
      }
    }
  }

  updateSizeFilterCounts();
  updateMainArea();
}  // MainWindow::removeFromProject

PageSelectionAccessor MainWindow::newPageSelectionAccessor() {
  auto provider = std::make_shared<PageSelectionProviderImpl>(this);
  return PageSelectionAccessor(provider);
}

void MainWindow::changeEvent(QEvent* event) {
  if (event != nullptr) {
    switch (event->type()) {
      case QEvent::LanguageChange:
        retranslateUi(this);
        updateWindowTitle();
        break;
      default:
        QWidget::changeEvent(event);
        break;
    }
  }
}

void MainWindow::setDockWidgetsVisible(bool state) {
  // Showing the side panels must not widen the window: Qt grows a window that is not maximized
  // by the width of the panels it shows, which pushed a half-screen window (snapped to the right)
  // past the edge of the screen, with the thumbnails out of view. The panels take their room
  // from the page area instead.
  const bool keepSize = isVisible() && !isMaximized() && !isFullScreen();
  const QSize before = size();
  // Called on every page change; only a change from shown to hidden or back saves or restores
  // the panel widths.
  if (state && m_fillScreen.active) {
    return;  // the full screen Fill zones mode keeps the panels hidden
  }
  const bool wasShown = thumbnailsDockWidget->isVisible();
  if (!state && wasShown) {
    saveDockWidths();
  }
  // While Qt lays out panels that just appeared, it counts the page area's current width into the window's
  // minimum and widens the window to it, a maximized one too. On a laptop screen that put the thumbnail panel
  // past the screen's edge. The minimum is right again once the layout has settled, so it waits until then.
  if (state != wasShown && layout()->sizeConstraint() != QLayout::SetNoConstraint) {
    const QLayout::SizeConstraint constraint = layout()->sizeConstraint();
    layout()->setSizeConstraint(QLayout::SetNoConstraint);
    QTimer::singleShot(0, this, [this, constraint] { layout()->setSizeConstraint(constraint); });
  }
  filterDockWidget->setVisible(state);
  thumbnailsDockWidget->setVisible(state);
  if (state && !wasShown && isVisible()) {
    restoreDockWidths();
  }
  if (keepSize) {
    auto restore = [this, before] {
      if (!isMaximized() && !isFullScreen() && size() != before) {
        resize(before.expandedTo(minimumSizeHint()));
      }
    };
    if (layout()) {
      layout()->activate();
    }
    restore();
    QTimer::singleShot(0, this, restore);
  }
}

void MainWindow::saveDockWidths() {
  ApplicationSettings& settings = ApplicationSettings::getInstance();
  settings.setFiltersPanelWidth(filterDockWidget->width());
  settings.setThumbnailsPanelWidth(thumbnailsDockWidget->width());
}

void MainWindow::restoreDockWidths() {
  const ApplicationSettings& settings = ApplicationSettings::getInstance();
  const side_panels::Widths fitted
      = side_panels::fitToWindow({settings.getFiltersPanelWidth(), settings.getThumbnailsPanelWidth()}, width());
  m_pendingFiltersWidth = fitted.filters;
  m_pendingThumbnailsWidth = fitted.thumbnails;
  if (m_pendingFiltersWidth <= 0 && m_pendingThumbnailsWidth <= 0) {
    return;
  }
  m_dockRestoreClock.start();
  QTimer::singleShot(0, this, &MainWindow::applyPendingDockWidths);
}

void MainWindow::applyPendingDockWidths() {
  // The thumbnail panel's minimum width is only known once the thumbnails have loaded (it follows
  // the widest one), so a narrow saved width is applied again as the minimum drops. Give up after
  // a few seconds, so a later automatic update never undoes a width the user set by hand.
  if (!m_dockRestoreClock.isValid() || m_dockRestoreClock.elapsed() > 8000) {
    m_pendingFiltersWidth = m_pendingThumbnailsWidth = 0;
    return;
  }
  QList<QDockWidget*> docks;
  QList<int> widths;
  if (m_pendingFiltersWidth > 0) {
    docks << filterDockWidget;
    widths << m_pendingFiltersWidth;
  }
  if (m_pendingThumbnailsWidth > 0) {
    docks << thumbnailsDockWidget;
    widths << m_pendingThumbnailsWidth;
  }
  if (docks.isEmpty()) {
    return;
  }
  resizeDocks(docks, widths, Qt::Horizontal);
  if (std::abs(filterDockWidget->width() - m_pendingFiltersWidth) <= 2) {
    m_pendingFiltersWidth = 0;
  }
  if (std::abs(thumbnailsDockWidget->width() - m_pendingThumbnailsWidth) <= 2) {
    m_pendingThumbnailsWidth = 0;
  }
}

void MainWindow::showProjectInfo() {
  if (!isProjectLoaded()) {
    return;
  }
  if (!m_projectInfoDialog) {
    ProjectInfoDialog::Actions actions;
    actions.collect = [this](const bool exact) { return collectProjectInfo(exact); };
    actions.relink = [this] { showRelinkingDialog(); };
    actions.clearEditingCache = [this] { return clearEditingCache(); };
    actions.openPage = [this](const PageId& page, const int stage, const bool fillZones) {
      openPageAtStage(page, stage, fillZones);
    };
    m_projectInfoDialog = new ProjectInfoDialog(this, actions);
  }
  m_projectInfoDialog->show();
  m_projectInfoDialog->raise();
  m_projectInfoDialog->activateWindow();
}

// Project info: the page and the stage where it failed (or the Fill Zones tab of Output).
void MainWindow::openPageAtStage(const PageId& page, const int stage, const bool fillZones) {
  if (!isProjectLoaded() || isBatchProcessingInProgress() || m_fillScreen.active)
    return;
  const auto outputFilter = m_session->stages()->outputFilter();
  if (fillZones)
    outputFilter->setLastTab(output::TAB_FILL_ZONES);
  goToPage(page);
  if (m_curFilter != stage) {
    filterList->selectRow(stage);
  } else if (fillZones) {
    if (output::TabbedImageView* tabs = outputTabs())
      tabs->setCurrentTab(output::TAB_FILL_ZONES);
  }
}

// The page Preview was left on: the item seen last (a cover: the nearest page).
static PageId previewTargetPage(const PagePreviewWindow* preview) {
  const auto& all = preview->items();
  PageId target;
  for (int i = preview->currentIndex(); i < int(all.size()) && target.isNull(); ++i)
    target = all[size_t(i)].page;
  for (int i = preview->currentIndex(); i >= 0 && target.isNull(); --i)
    target = all[size_t(i)].page;
  return target;
}

void MainWindow::previewExitRequested(const PagePreviewWindow* preview) {
  // Esc: load the page behind the window first, so it never shows another page when it goes away.
  if (!m_preview || m_preview.data() != preview)
    return;
  const PageId target = previewTargetPage(preview);
  const PageId leader = m_thumbSequence->selectionLeader().id();
  if (!target.isNull() && target != leader) {
    m_previewExitPage = target;
    goToPage(target);
  } else if (m_previewPageChanged && !leader.isNull()) {
    m_previewExitPage = leader;
    updateMainArea();  // the current page's output changed
  } else {
    m_preview->close();
    return;
  }
  QPointer<PagePreviewWindow> guard(m_preview);
  QTimer::singleShot(3000, this, [this, guard] {
    if (guard && m_preview == guard && !m_previewExitPage.isNull())
      finishPreviewExit();
  });
}

void MainWindow::finishPreviewExit() {
  if (!m_preview)
    return;
  imageViewFrame->repaint();  // the new page is painted before the preview disappears
  m_preview->close();         // its closed callback clears m_previewExitPage
  m_previewExitPage = PageId();
  activateWindow();
}

output::FillZoneEditor* MainWindow::fillScreenEditor() const {
  for (auto* editor : imageViewFrame->findChildren<output::FillZoneEditor*>()) {
    if (editor->isVisible())
      return editor;
  }
  return nullptr;
}

output::TabbedImageView* MainWindow::outputTabs() const {
  const auto views = imageViewFrame->findChildren<output::TabbedImageView*>();
  return views.isEmpty() ? nullptr : views.front();
}

// Esc belongs to the editor while it is drawing a polygon, dragging a rectangle, picking a color or
// choosing a texture source; then it cancels that and the mode stays.
bool MainWindow::fillScreenEditorWantsEscape() const {
  const output::FillZoneEditor* editor = fillScreenEditor();
  return editor && editor->escapeWanted();
}

void MainWindow::applyFillScreenChrome() {
  // The tab bar (on the right edge) and the preset bar above the editor are hidden while the mode
  // is on, shown again when it ends.
  const bool hide = m_fillScreen.active;
  for (output::TabbedImageView* tabs : imageViewFrame->findChildren<output::TabbedImageView*>()) {
    bool changed = false;
    if (QTabBar* bar = tabs->findChild<QTabBar*>(QString(), Qt::FindDirectChildrenOnly)) {
      if (bar->isHidden() != hide) {
        bar->setVisible(!hide);
        changed = true;
      }
    }
    for (QWidget* bar : tabs->findChildren<QWidget*>(QStringLiteral("namedFillBar")))
      bar->setVisible(!hide);
    if (changed) {
      QResizeEvent resize(tabs->size(), tabs->size());  // the tab widget lays itself out again
      QCoreApplication::sendEvent(tabs, &resize);
    }
  }
  if (m_fillScreen.active) {
    // Quiet zones: arriving on a page (also coming back to it) shows no outline of the zones it has
    // then; only zones made during the visit are outlined. A rebuilt editor on the same page keeps it.
    QWidget* current = m_imageFrameLayout->currentWidget();
    for (output::FillZoneEditor* editor : imageViewFrame->findChildren<output::FillZoneEditor*>()) {
      if (editor->isHidden() || !current || !current->isAncestorOf(editor))
        continue;
      if (editor->pageId() != m_fillScreenVisitPage) {
        m_fillScreenVisitPage = editor->pageId();
        m_fillScreenOldZones = m_session->stages()->outputFilter()->settings()->fillZonesForPage(m_fillScreenVisitPage);
      }
      editor->setQuietZones(m_fillScreenOldZones);
      connect(editor, &output::FillZoneEditor::noticeShown, this, &MainWindow::showFillScreenMessage,
              Qt::UniqueConnection);
      break;
    }
  }
  if (m_fillScreenMessage)
    m_fillScreenMessage->raise();
}

void MainWindow::showFillScreenMessage(const QString& text) {
  if (!m_fillScreen.active || !m_fillScreenMessage)
    return;
  // Only the editor's notices (a refused Ctrl-click, "applied", …) come here, never the hints for
  // the current action or the page view's own tip; over a full-screen page those would be clutter
  // (1.0.98). A notice goes away by itself after 3.5 s.
  if (text.isEmpty())
    return;
  m_fillScreenMessage->setText(text);
  m_fillScreenMessage->adjustSize();
  m_fillScreenMessage->move((imageViewFrame->width() - m_fillScreenMessage->width()) / 2,
                            imageViewFrame->height() - m_fillScreenMessage->height() - 28);
  m_fillScreenMessage->show();
  m_fillScreenMessage->raise();
  m_fillScreenMessageTimer.start(3500);
}

void MainWindow::toggleFillScreen() {
  if (m_fillScreen.active) {
    leaveFillScreen();
  } else if (isProjectLoaded() && !isBatchProcessingInProgress() && !m_preview) {
    enterFillScreen();
  }
}

void MainWindow::setFullScreenPageBackground(const bool black) {
  // Black around the page in full screen, the color scheme's page background (gray) otherwise.
  // ImageViewBase reads the property when it paints; the frame behind it gets the color from the
  // style sheet rule QFrame#imageViewFrame[fullScreenPage="true"].
  imageViewFrame->setProperty("fullScreenPage", black);
  imageViewFrame->style()->unpolish(imageViewFrame);
  imageViewFrame->style()->polish(imageViewFrame);
  imageViewFrame->update();
  for (QAbstractScrollArea* view : imageViewFrame->findChildren<QAbstractScrollArea*>())
    view->viewport()->update();
}

void MainWindow::enterFillScreen() {
  const auto outputFilter = m_session->stages()->outputFilter();
  FillScreenState& state = m_fillScreen;
  state = FillScreenState();
  state.stage = m_curFilter;
  state.tab = outputFilter->lastTab();
  state.wasFullScreen = isFullScreen();
  state.wasMaximized = isMaximized();
  state.geometry = geometry();
  state.menuBar = menuBar()->isVisible();
  state.statusBar = QMainWindow::statusBar()->isVisible();
  state.filterDock = filterDockWidget->isVisible();
  state.thumbnailsDock = thumbnailsDockWidget->isVisible();
  state.frameShape = imageViewFrame->frameShape();
  state.margins = centralWidget()->layout()->contentsMargins();

  if (!m_fillScreenMessage) {
    m_fillScreenMessage = new QLabel(imageViewFrame);
    m_fillScreenMessage->setObjectName(QStringLiteral("fillScreenMessage"));
    m_fillScreenMessage->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_fillScreenMessage->setStyleSheet(
        QStringLiteral("QLabel { background-color: rgba(0, 0, 0, 190); color: rgb(235, 235, 235); border-radius: 6px; "
                       "padding: 7px 14px; }"));
    QFont font = m_fillScreenMessage->font();
    font.setPointSizeF(font.pointSizeF() * 1.15);
    m_fillScreenMessage->setFont(font);
    m_fillScreenMessage->hide();
    m_fillScreenMessageTimer.setSingleShot(true);
    connect(&m_fillScreenMessageTimer, &QTimer::timeout, m_fillScreenMessage, &QWidget::hide);
  }

  setDockWidgetsVisible(false);
  m_fillScreenVisitPage = PageId();
  m_fillScreenOldZones = ZoneSet();
  state.active = true;  // from here the page changes of updateMainArea() keep the panels hidden
  menuBar()->hide();
  QMainWindow::statusBar()->hide();
  // The page fills the screen: no frame line and no layout margin around it.
  imageViewFrame->setFrameShape(QFrame::NoFrame);
  setFullScreenPageBackground(true);
  centralWidget()->layout()->setContentsMargins(0, 0, 0, 0);
  showFullScreen();

  // The Fill Zones tab of the Output stage, as Alt+3 chooses it.
  if (m_curFilter != m_session->stages()->outputFilterIdx()) {
    outputFilter->setLastTab(output::TAB_FILL_ZONES);
    switchFilter6();
  } else if (output::TabbedImageView* tabs = outputTabs()) {
    tabs->setCurrentTab(output::TAB_FILL_ZONES);
  } else {
    outputFilter->setLastTab(output::TAB_FILL_ZONES);
    updateMainArea();
  }
  applyFillScreenChrome();
  if (output::FillZoneEditor* editor = fillScreenEditor())
    editor->setFocus();
}

void MainWindow::leaveFillScreen() {
  if (!m_fillScreen.active)
    return;
  const FillScreenState state = m_fillScreen;
  m_fillScreen.active = false;
  for (output::FillZoneEditor* editor : imageViewFrame->findChildren<output::FillZoneEditor*>())
    editor->clearQuietZones();
  m_fillScreenVisitPage = PageId();
  m_fillScreenOldZones = ZoneSet();
  if (m_fillScreenMessage)
    m_fillScreenMessage->hide();
  m_fillScreenMessageTimer.stop();

  menuBar()->setVisible(state.menuBar);
  QMainWindow::statusBar()->setVisible(state.statusBar);
  imageViewFrame->setFrameShape(state.frameShape);
  setFullScreenPageBackground(false);
  centralWidget()->layout()->setContentsMargins(state.margins);
  if (state.filterDock && state.thumbnailsDock) {
    setDockWidgetsVisible(true);
  } else {
    filterDockWidget->setVisible(state.filterDock);
    thumbnailsDockWidget->setVisible(state.thumbnailsDock);
  }
  applyFillScreenChrome();
  if (!state.wasFullScreen) {
    if (state.wasMaximized) {
      showMaximized();
    } else {
      showNormal();
      setGeometry(state.geometry);
    }
  }

  // The stage and the Output tab from before, on the page shown now.
  const auto outputFilter = m_session->stages()->outputFilter();
  if (m_curFilter == m_session->stages()->outputFilterIdx() && state.stage == m_session->stages()->outputFilterIdx()) {
    // Output was on screen before: its tab, as Alt+1 .. Alt+5 choose it.
    if (output::TabbedImageView* tabs = outputTabs()) {
      tabs->setCurrentTab(state.tab);
    } else if (outputFilter->lastTab() != state.tab) {
      outputFilter->setLastTab(state.tab);
      updateMainArea();
    }
  } else {
    outputFilter->setLastTab(state.tab);  // the next visit of Output shows this tab
    // Back to the stage before, unless the stage was changed in the meantime.
    if (m_curFilter == m_session->stages()->outputFilterIdx())
      filterList->selectRow(state.stage);
  }
  imageViewFrame->update();
}

void MainWindow::openPreview() {
  if (!isProjectLoaded() || isBatchProcessingInProgress() || m_preview || m_fillScreen.active) {
    return;
  }
  // All pages in project order (not the thumbnail filter) from the first page, with the comic book
  // covers around them, each shown from its rendered output file.
  const PageSequence pages = m_session->pages()->toPageSequence(getCurrentView());
  std::vector<PagePreviewWindow::Item> items;
  auto cover = [&](const int slot, const QString& label) {
    const QString& path = m_session->comicBook().covers[size_t(slot)];
    if (!path.isEmpty())
      items.push_back({PageId(), path, label});
  };
  cover(comic::FC, tr("Front cover"));
  cover(comic::IFC, tr("Inner front cover"));
  const int start = 0;
  int number = 0;
  for (const PageInfo& page : pages) {
    ++number;
    items.push_back({page.id(), m_session->fileNames().filePathFor(page.id()), tr("Page %1").arg(number)});
  }
  cover(comic::IBC, tr("Inner back cover"));
  cover(comic::BC, tr("Back cover"));
  if (items.empty()) {
    return;
  }
  cancelRenderAhead();
  ImageLoader::cancelPrefetch();
  m_previewPageChanged = false;
  m_previewExitPage = PageId();
  auto* preview = new PagePreviewWindow(std::move(items), start, this);
  m_preview = preview;
  preview->toneRequested = [this](const PageId& page, const int direction) { previewTone(page, direction); };
  preview->exitRequested = [this, preview](const PagePreviewWindow::Item&) { previewExitRequested(preview); };
  preview->closed = [this, preview](const PagePreviewWindow::Item&) {
    // Any way of closing but Esc (Esc has shown the page behind the window already): back on the
    // page seen last.
    const PageId target = previewTargetPage(preview);
    const bool pageChanged = m_previewPageChanged;
    const bool exitDone = !m_previewExitPage.isNull();
    m_previewExitPage = PageId();
    QTimer::singleShot(0, this, [this, target, pageChanged, exitDone] {
      activateWindow();
      if (exitDone)
        return;
      if (!target.isNull() && target != m_thumbSequence->selectionLeader().id()) {
        goToPage(target);
      } else if (pageChanged) {
        updateMainArea();  // the current page's output changed
      }
    });
  };
  if (QScreen* screen = this->screen())
    preview->setGeometry(screen->geometry());
  preview->showFullScreen();
  preview->activateWindow();
  preview->setFocus();
  preview->showIndex(start);
  // A page whose fill zones changed after its output was saved (the background export waits for
  // edits to pause, 1.0.79) is rendered first, so Preview never shows the old page (1.0.80).
  {
    const auto settings = m_session->stages()->outputFilter()->settings();
    std::vector<PageId> stale;
    const auto& all = preview->items();
    for (size_t k = 0; k < all.size(); ++k) {
      const size_t i = (size_t(std::max(0, start)) + k) % all.size();  // the page shown first goes first
      const PageId page = all[i].page;
      if (page.isNull() || std::find(stale.begin(), stale.end(), page) != stale.end())
        continue;
      const auto stored = settings->getOutputParams(page);
      if (stored && !output::FillZoneComparator::equal(stored->fillZones(), ZoneSet(settings->fillZonesForPage(page))))
        stale.push_back(page);
    }
    if (!stale.empty()) {
      cancelFillExport();  // Preview renders that page itself
      for (const PageId& page : stale)
        if (std::find(m_previewPending.begin(), m_previewPending.end(), page) == m_previewPending.end())
          m_previewPending.push_back(page);
      preview->showMessage(tr("Rendering %n page(s) with changed fill zones…", nullptr, int(stale.size())), 60000);
      startPreviewRender();
    }
  }
}

void MainWindow::previewTone(const PageId& page, const int direction) {
  if (!m_preview)
    return;
  const auto settings = m_session->stages()->outputFilter()->settings();
  output::ColorParams color = settings->getParams(page).colorParams();
  output::ColorCommonOptions common = color.colorCommonOptions();
  output::PaperRestorationOptions paper = common.paperRestoration();
  if (color.colorMode() != output::PAPER_GRAYSCALE || !paper.enabled) {
    m_preview->showMessage(
        tr("[ and ] work on grayscale pages with \"Convert paper to grayscale\" on (Output, Paper cleanup)."), 3500);
    return;
  }
  const int tone = std::clamp(paper.tone + direction, -10, 10);
  if (tone == paper.tone) {
    m_preview->showMessage(direction > 0 ? tr("This page is as dark as it goes (%1).").arg(tone)
                                         : tr("This page is as light as it goes (%1).").arg(tone));
    return;
  }
  paper.tone = tone;
  common.setPaperRestoration(paper);
  color.setColorCommonOptions(common);
  settings->setColorParams(page, color);
  previewRenderChanged(page);
  m_preview->showMessage(
      (direction > 0 ? tr("Darker, tone %1: rendering…") : tr("Lighter, tone %1: rendering…")).arg(tone), 60000);
}

void MainWindow::previewRenderChanged(const PageId& page) {
  // The page's settings changed in Preview: render it again, then Preview reloads it.
  m_previewPageChanged = true;
  invalidateThumbnail(page);
  if (std::find(m_previewPending.begin(), m_previewPending.end(), page) == m_previewPending.end())
    m_previewPending.push_back(page);
  startPreviewRender();
}

void MainWindow::startPreviewRender() {
  // One page at a time; a page changed again while it renders is rendered once more afterwards.
  if (m_scheduler->singleRunning(PageJobScheduler::SingleJob::PreviewRender) || !isProjectLoaded()) {
    return;
  }
  // A pending page that is no longer in the project is skipped, so it does not hold back the pages behind it.
  while (!m_previewPending.empty()) {
    const PageId page = m_previewPending.front();
    m_previewPending.erase(m_previewPending.begin());
    for (const PageInfo& info : m_session->pages()->toPageSequence(getCurrentView())) {
      if (info.id() == page) {
        m_scheduler->submitSingle(PageJobScheduler::SingleJob::PreviewRender, page,
                                  m_session->createPageTask(info, m_session->stages()->outputFilterIdx(), true, false));
        return;
      }
    }
  }
}

void MainWindow::noteProjectInfoChanged() {
  if (m_projectInfoDialog && m_projectInfoDialog->isVisible()) {
    m_projectInfoDialog->scheduleRefresh();
  }
  m_comicExporter->scheduleRefresh();
}

ProjectInfo MainWindow::collectProjectInfo(const bool exact) {
  ProjectInfo info;
  if (!isProjectLoaded() || !m_session->stages()) {
    return info;
  }
  info.projectFile = m_session->projectFile();
  info.projectName
      = m_session->projectFile().isEmpty() ? QString() : QFileInfo(m_session->projectFile()).completeBaseName();
  info.outputDir = m_session->fileNames().outDir();
  info.unsaved = m_session->hasUnsavedChanges(exact);
  if (!m_session->projectFile().isEmpty()) {
    info.lastSaved = QFileInfo(m_session->projectFile()).lastModified();
  }

  info.created = m_session->created();
  if (!info.created.isValid()) {
    // Projects from before 1.0.36 do not record it: the oldest of the project file and the output.
    QDateTime oldest;
    auto consider = [&](const QDateTime& when) {
      if (when.isValid() && (!oldest.isValid() || when < oldest))
        oldest = when;
    };
    if (!m_session->projectFile().isEmpty()) {
      const QFileInfo project(m_session->projectFile());
      consider(project.birthTime());
      consider(project.lastModified());
    }
    for (const QFileInfo& file :
         QDir(info.outputDir).entryInfoList({QStringLiteral("*.tif"), QStringLiteral("*.tiff")}, QDir::Files)) {
      consider(file.birthTime());
      consider(file.lastModified());
    }
    info.created = oldest;
    info.createdEstimated = oldest.isValid();
  }

  QMap<QString, int> folders;
  for (const ImageFileInfo& file : m_session->pages()->toImageFileInfo()) {
    const QFileInfo fresh(file.fileInfo().absoluteFilePath());
    ++info.scanFiles;
    ++folders[fresh.absolutePath()];
    QString type = fresh.suffix().toUpper();
    if (type == QLatin1String("TIF"))
      type = QStringLiteral("TIFF");
    if (type == QLatin1String("JPEG"))
      type = QStringLiteral("JPG");
    ++info.fileTypes[type];
    if (fresh.exists()) {
      info.scanBytes += fresh.size();
    } else {
      info.missingScans << fresh.absoluteFilePath();
    }
    if (!file.imageInfo().empty()) {
      ++info.scanDpi[file.imageInfo().front().dpi().horizontal()];
    }
  }
  QList<QPair<int, QString>> byUse;
  for (auto it = folders.cbegin(); it != folders.cend(); ++it)
    byUse.append({it.value(), it.key()});
  std::sort(byUse.begin(), byUse.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  for (const auto& folder : byUse)
    info.sourceFolders << folder.second;

  const auto split = m_session->stages()->pageSplitFilter()->settings();
  const auto deskew = m_session->stages()->deskewFilter()->settings();
  const auto select = m_session->stages()->selectContentFilter()->settings();
  const auto layout = m_session->stages()->pageLayoutFilter()->settings();
  const auto output = m_session->stages()->outputFilter()->settings();
  // The batch's own read-only check of whether a page's output is up to date.
  std::shared_ptr<CompositeCacheDrivenTask> outputCheck;
  if (!isBatchProcessingInProgress()) {
    outputCheck = m_session->createReadinessCheck(m_session->stages()->outputFilterIdx());
  }
  int current = 0;
  QSet<QString> backgrounds;
  const PageSequence pages = m_session->pages()->toPageSequence(getCurrentView());
  info.pages = int(pages.numPages());
  std::vector<PageId> order;
  for (const PageInfo& page : pages) {
    const PageId id = page.id();
    order.push_back(id);
    ++info.stageDone[0];
    if (split->getPageRecord(id.imageId()).params())
      ++info.stageDone[1];
    if (deskew->getPageParams(id))
      ++info.stageDone[2];
    if (select->getPageParams(id))
      ++info.stageDone[3];
    if (layout->getPageParams(id))
      ++info.stageDone[4];
    if (output->getOutputParams(id) && QFileInfo::exists(m_session->fileNames().filePathFor(id)))
      ++info.outputExported;
    if (outputCheck) {
      output::OutputReadinessCollector ready;
      outputCheck->process(page, &ready);
      // A page whose last processing failed is not counted as up to date, whatever file it still has.
      if (ready.current && !m_session->problems().has(id))
        ++current;
    }
    const output::Params params = output->getParams(id);
    switch (params.colorParams().colorMode()) {
      case output::BLACK_AND_WHITE:
        ++info.modes[tr("Black and white")];
        break;
      case output::COLOR_GRAYSCALE:
        ++info.modes[tr("Color")];
        break;
      case output::MIXED:
        ++info.modes[tr("Mixed")];
        break;
      case output::PAPER_GRAYSCALE:
        ++info.modes[tr("Color to grayscale")];
        break;
    }
    ++info.outputDpi[params.outputDpi().horizontal()];
    const auto& common = params.colorParams().colorCommonOptions();
    const auto& texture = common.paperTexture();
    // The same rule as the output: background only with the paper converted to grayscale.
    if (params.colorParams().colorMode() == output::PAPER_GRAYSCALE && common.paperRestoration().enabled
        && texture.enabled && !texture.skip) {
      ++info.backgroundPages;
      const QString path = output->texturePath(id);
      if (!path.isEmpty())
        backgrounds.insert(path);
    }
    const ZoneSet fills = output->fillZonesForPage(id);
    if (fills.begin() != fills.end())
      ++info.fillZonePages;
    if (m_session->stages()->pageLayoutFilter()->useForSize(id))
      ++info.sizeIncluded;
    else
      ++info.sizeExcluded;
  }
  info.problems = m_session->problems().sorted(order);
  info.keptFiles = output->keptFiles();
  info.outputCurrent = outputCheck ? current : -1;
  info.stageDone[5] = outputCheck ? current : info.outputExported;
  info.pageSizeMM = layout->getAggregateHardSizeMM();
  for (const QString& path : backgrounds) {
    info.backgroundFiles << path;
    if (!QFileInfo::exists(path))
      info.missingBackgrounds << QFileInfo(path).fileName();
  }
  info.backgroundFiles.sort();
  for (int slot = 0; slot < 5; ++slot) {
    const QString name = output->namedFill(slot).name;
    if (!name.isEmpty())
      info.presets << QStringLiteral("%1 %2").arg(slot + 1).arg(name);
  }
  return info;
}

bool MainWindow::clearEditingCache() {
  if (isBatchProcessingInProgress() || !isProjectLoaded()) {
    return false;
  }
  // Stop everything that may be reading or writing these files, then delete them. Thumbnails
  // stay. STA rebuilds the editing cache (fill zones, paper and tone bases) when it needs it.
  ImageLoader::cancelPrefetch();
  cancelRenderAhead();
  cancelFillExport();
  ImageLoader::clearCache();
  m_session->clearEditingCache();
  return true;
}

void MainWindow::keepOnScreen() {
  // A restored window must fit the screen it is on (for instance when the saved size came from a
  // window snapped to half the screen, or the taskbar moved); move it in, and shrink it if needed.
  if (!isVisible() || isMaximized() || isFullScreen()) {
    return;
  }
  QScreen* screen = QGuiApplication::screenAt(frameGeometry().center());
  if (!screen) {
    screen = this->screen();
  }
  if (!screen) {
    return;
  }
  const QRect available = screen->availableGeometry();
  const QRect frame = frameGeometry();
  if (available.contains(frame)) {
    return;
  }
  const QRect inner = geometry();
  const QMargins border(inner.left() - frame.left(), inner.top() - frame.top(), frame.right() - inner.right(),
                        frame.bottom() - inner.bottom());
  QRect target = frame;
  target.setWidth(std::min(target.width(), available.width()));
  target.setHeight(std::min(target.height(), available.height()));
  if (target.right() > available.right())
    target.moveRight(available.right());
  if (target.left() < available.left())
    target.moveLeft(available.left());
  if (target.bottom() > available.bottom())
    target.moveBottom(available.bottom());
  if (target.top() < available.top())
    target.moveTop(available.top());
  setGeometry(target.marginsRemoved(border));
}

void MainWindow::scaleThumbnails(int scaleFactor) {
  const double dx = 25.0 * scaleFactor;
  const double dy = 16.0 * scaleFactor;
  const double width = qBound(100.0, m_maxLogicalThumbSize.width() + dx, 1000.0);
  const double height = qBound(64.0, m_maxLogicalThumbSize.height() + dy, 640.0);
  m_maxLogicalThumbSize = QSizeF(width, height);
  if (!m_maxLogicalThumbSizeUpdater.isActive()) {
    m_maxLogicalThumbSizeUpdater.start(350);
  }
  ApplicationSettings::getInstance().setMaxLogicalThumbnailSize(m_maxLogicalThumbSize);
}

void MainWindow::updateMaxLogicalThumbSize() {
  m_thumbSequence->setMaxLogicalThumbSize(m_maxLogicalThumbSize);
  updateThumbViewMinWidth();
  resetThumbSequence(currentPageOrderProvider(), ThumbnailSequence::KEEP_SELECTION);
}

void MainWindow::setupIcons() {
  auto& iconProvider = IconProvider::getInstance();
  focusButton->setIcon(iconProvider.getIcon("eye"));
  editSourceImagesBtn->setIcon(iconProvider.getIcon("edit-source"));
  prevPageBtn->setIcon(iconProvider.getIcon("triangle-up-arrow"));
  nextPageBtn->setIcon(iconProvider.getIcon("triangle-down-arrow"));
  filterSelectedBtn->setIcon(iconProvider.getIcon("check-mark"));
  gotoPageBtn->setIcon(iconProvider.getIcon("right-pointing"));
  selectionModeBtn->setIcon(iconProvider.getIcon("checkbox-styled"));
  pauseSortingBtn->setIcon(iconProvider.getIcon("stop"));
  sortingOrderBtn->setIcon(iconProvider.getIcon("sorting-order"));
  deviationHighlightingBtn->setIcon(iconProvider.getIcon("six-spoked-asterisk"));
  diminishThumbnailsBtn->setIcon(iconProvider.getIcon("diminishing-glass"));
  magnifyThumbnailsBtn->setIcon(iconProvider.getIcon("magnifying-glass"));
}

void MainWindow::execGotoPageDialog() {
  if (isBatchProcessingInProgress() || !isProjectLoaded()) {
    return;
  }

  bool ok;
  const PageSequence pageSequence = m_thumbSequence->toPageSequence();
  const PageId& selectionLeader = m_thumbSequence->selectionLeader().id();
  int pageNumber
      = QInputDialog::getInt(this, tr("Go to page"), tr("Enter the page number:"),
                             pageSequence.pageNo(selectionLeader) + 1, 1, (int) (pageSequence.numPages()), 1, &ok);
  if (ok) {
    const PageId& newSelectionLeader = pageSequence.pageAt(pageNumber - 1).id();
    if (selectionLeader != newSelectionLeader) {
      goToPage(newSelectionLeader);
    }
  }
}

void MainWindow::setupThumbnailLayoutControl() {
  ThumbnailLayoutControl::Parts parts;
  parts.button = thumbColumnViewBtn;
  parts.view = thumbView;
  parts.panelLayout = verticalLayout;
  parts.thumbnails = m_thumbSequence.get();
  m_thumbLayout = new ThumbnailLayoutControl(parts, this);
  connect(m_thumbLayout, &ThumbnailLayoutControl::naturalOrderRequested, this, &MainWindow::restoreNaturalOrder);
  connect(m_thumbLayout, &ThumbnailLayoutControl::allPagesRequested, this,
          [this] { m_sizeFilter->setCurrentIndex(0); });
}

// What the thumbnail list shows now, for the facing pages rule. While sorting is paused the list is in natural
// order whatever the sort options say; only the direction button still turns it around.
ThumbnailListing MainWindow::currentThumbnailListing() const {
  ThumbnailListing listing;
  if (!pauseSortingBtn->isChecked() && sortOptions->currentIndex() > 0) {
    listing.sortName = sortOptions->currentText();
  }
  listing.reversed = sortingOrderBtn->isChecked();
  listing.hidesPages = pageSizeFilterAvailable() && m_sizeFilter->currentIndex() != 0;
  listing.rightToLeft = m_session->pages() && m_session->pages()->layoutDirection() == Qt::RightToLeft;
  return listing;
}

void MainWindow::restoreNaturalOrder() {
  {
    const ScopedIncDec<int> guard(m_ignorePageOrderingChanges);
    sortingOrderBtn->setChecked(false);
    if (sortOptions->count() > 0) {
      sortOptions->setCurrentIndex(0);
    }
  }
  pageOrderingChanged(0);
}

PageSequence MainWindow::currentPageSequence() {
  PageSequence pageSequence = m_session->pages()->toPageSequence(getCurrentView());
  if (sortingOrderBtn->isChecked()) {
    std::reverse(pageSequence.begin(), pageSequence.end());
  }
  return pageSequence;
}

void MainWindow::reloadCurrentPage() {
  ImageLoader::clearCache();
  if (isBatchProcessingInProgress() || !isProjectLoaded())
    return;

  updateMainArea();
}

void MainWindow::editSelectedSourceImages() {
  if (!isProjectLoaded() || isBatchProcessingInProgress())
    return;
  const auto selection = source_images::collect(allPages(), selectedPages());
  const auto result = source_images::dispatch(
      selection.files,
      [this](int count) {
        return QMessageBox::question(this, tr("Open source images"),
                                     tr("Open %n source image(s)? This may open many windows.", nullptr, count),
                                     QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel)
               == QMessageBox::Yes;
      },
      [](const QUrl& url) {
        return source_images::openImage(url, ApplicationSettings::getInstance().getImageEditor());
      });
  if (result.cancelled)
    return;
  if (!selection.missing.isEmpty() || !result.failed.isEmpty()) {
    QMessageBox message(QMessageBox::Warning, tr("Open source images"),
                        tr("Some source images could not be opened. Check that the files exist. Check the image editor "
                           "under Settings > Miscellaneous, or the system default application for their format."),
                        QMessageBox::Ok, this);
    QString details;
    if (!selection.missing.isEmpty())
      details += tr("Missing files:\n") + selection.missing.join('\n');
    if (!result.failed.isEmpty())
      details += tr("\nOpen requests that failed:\n") + result.failed.join('\n');
    message.setDetailedText(details);
    message.exec();
  }
}
