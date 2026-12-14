// SPDX-License-Identifier: GPL-3.0-or-later
#include <BinaryImage.h>
#include <BinaryThreshold.h>
#include <GrayImage.h>
#include <SkewFinder.h>
#include <Transform.h>
#include <QAbstractScrollArea>
#include <QAbstractSlider>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDataStream>
#include <QDialogButtonBox>
#include <QDir>
#include <QDomDocument>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFontDatabase>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QGroupBox>
#include <QHeaderView>
#include <QHelpEvent>
#include <QImageReader>
#include <QImageWriter>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QLocale>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSpinBox>
#include <QStackedLayout>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyleOptionButton>
#include <QStyleOptionSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextDocument>
#include <QTextStream>
#include <QThread>
#include <QToolButton>
#include <QToolTip>
#include <QTranslator>
#include <QWheelEvent>
#include <QtPdf/QPdfDocument>
#include <QtPdf/QPdfDocumentRenderOptions>
#include <chrono>
#include <cstring>
#include <iostream>
#include <map>
#include <set>
#include "Accent.h"
#include "Application.h"
#include "ApplicationSettings.h"
#include "AutoRemovingFile.h"
#include "BasicImageView.h"
#include "CollapsibleGroupBox.h"
#include "ColorSchemeManager.h"
#include "ComicBook.h"
#include "ComicBookDialog.h"
#include "ComicBookExporter.h"
#include "CompositeCacheDrivenTask.h"
#include "DarkColorScheme.h"
#include "DebugImages.h"
#include "DefaultParamsDialog.h"
#include "FileChooserIcons.h"
#include "FilterData.h"
#include "FilterOptionsWidget.h"
#include "FixDpiDialog.h"
#include "IconProvider.h"
#include "ImageLoader.h"
#include "ImageViewBase.h"
#include "IncompleteThumbnail.h"
#include "LightColorScheme.h"
#include "MainWindow.h"
#include "MainWindowTestAccess.h"
#include "NewOpenProjectPanel.h"
#include "NullTaskStatus.h"
#include "OutputSectionHeader.h"
#include "PageJobScheduler.h"
#include "PagePreviewWindow.h"
#include "PdfImport.h"
#include "PdfImportDialog.h"
#include "ProcessingIndicationWidget.h"
#include "ProjectCreationContext.h"
#include "ProjectFilesDialog.h"
#include "ProjectPages.h"
#include "ProjectReader.h"
#include "ProjectSession.h"
#include "ProjectWriter.h"
#include "RecentProjects.h"
#include "RelinkablePath.h"
#include "RelinkingDialog.h"
#include "RelinkingDialogTestAccess.h"
#include "ScenarioHarness.h"
#include "ScenarioModes.h"
#include "SerializableSpline.h"
#include "SettingsDialog.h"
#include "ShowInExplorer.h"
#include "SidePanelWidths.h"
#include "StageListView.h"
#include "StageSequence.h"
#include "StyledIconPack.h"
#include "SyntheticProject.h"
#include "ThumbnailDragDrop.h"
#include "ThumbnailPixmapCache.h"
#include "ThumbnailSequence.h"
#include "TiffWriter.h"
#include "UnitsProvider.h"
#include "XmlUnmarshaller.h"
#include "filters/deskew/Filter.h"
#include "filters/deskew/FrameMath.h"
#include "filters/deskew/ImageView.h"
#include "filters/deskew/ObliqueFinder.h"
#include "filters/deskew/Params.h"
#include "filters/output/CacheDrivenTask.h"
#include "filters/output/ColorParams.h"
#include "filters/output/FillColorProperty.h"
#include "filters/output/FillZoneComparator.h"
#include "filters/output/LevelPresetOptions.h"
#include "filters/output/LevelPresetsWidget.h"
#include "filters/output/OutputApplyScope.h"
#include "filters/output/OutputParams.h"
#include "filters/output/Settings.h"
#include "filters/output/editing/FillZoneEditor.h"
#include "filters/output/editing/IsolatedSpot.h"
#include "filters/output/editing/TabbedImageView.h"
#include "filters/select_content/ContentBoxFinder.h"
#include "filters/select_content/ImageView.h"
#include "version.h"

using namespace std::chrono_literals;
using Access = MainWindow::TestAccess;
using RelinkAccess = RelinkingDialog::TestAccess;
using scenario::child;
using scenario::holdFor;
using scenario::require;
using scenario::settle;
using scenario::waitForBatchEnd;
using scenario::waitForIdle;
using scenario::waitUntil;

void HomeScreenChecks::run(MainWindow& window, const QString& path) {
  {
    QTemporaryDir mixed;
    QFile psd(mixed.filePath("page.PSD"));
    if (!psd.open(QIODevice::WriteOnly))
      throw std::runtime_error("Cannot create PSD picker fixture");
    QDataStream stream(&psd);
    stream.setByteOrder(QDataStream::BigEndian);
    psd.write("8BPS", 4);
    stream << quint16(1);
    psd.write(QByteArray(6, 0));
    stream << quint16(3) << quint32(2) << quint32(3) << quint16(8) << quint16(3) << quint32(0) << quint32(0)
           << quint32(0) << quint16(0);
    psd.write(QByteArray(18, char(220)));
    psd.close();
    QImage sample(3, 2, QImage::Format_RGB32);
    sample.fill(Qt::white);
    if (!sample.save(mixed.filePath("page.jpg")) || !TiffWriter::writeImage(mixed.filePath("page.tif"), sample))
      throw std::runtime_error("Mixed import fixtures failed");
    ProjectFilesDialog picker;
    QMetaObject::invokeMethod(&picker, "inpDirEdited", Qt::DirectConnection, Q_ARG(QString, mixed.path()));
    auto* list = picker.findChild<QListView*>("offProjectList");
    if (!list)
      throw std::runtime_error("Project picker file list absent");
    list->selectAll();
    QMetaObject::invokeMethod(&picker, "addToProject", Qt::DirectConnection);
    if (picker.inProjectFiles().size() != 3)
      throw std::runtime_error("Project picker did not accept PSD alongside TIFF and JPEG");
  }
  std::cerr << "show/open" << std::endl;
  window.show();
  auto* imageViewFrame = child<QFrame>(window, "imageViewFrame");
  auto* thumbView = child<QGraphicsView>(window, "thumbView");
  auto* sortOptions = child<QComboBox>(window, "sortOptions");
  auto* sortingOrderBtn = child<QToolButton>(window, "sortingOrderBtn");
  auto* pauseSortingBtn = child<QToolButton>(window, "pauseSortingBtn");
  auto* focusButton = child<QToolButton>(window, "focusButton");
  auto* sizeFilter = child<QComboBox>(window, "sizeReferenceFilter");
  window.openProject(path);
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the project to open");
  for (int i = 0; i < 5; ++i) {
    std::cerr << "close " << i << std::endl;
    Access::closeWithoutSaving(window);
    settle();
    auto* panel = window.findChild<NewOpenProjectPanel*>();
    if (!panel)
      throw std::runtime_error("Home panel not shown");
    QPushButton* recent = nullptr;
    for (auto* button : panel->findChildren<QPushButton*>())
      if (button->toolTip() == path)
        recent = button;
    if (!recent)
      throw std::runtime_error("Recent project link missing");
    std::cerr << "recent click " << i << std::endl;
    QTest::mouseClick(recent, Qt::LeftButton, Qt::NoModifier, QPoint(10, recent->height() / 2));
    waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the recent project to open");
  }
  {
    StatusBarPanel status;
    status.resize(850, 40);
    status.show();
    status.onDpiChanged(Dpi(300, 600));
    status.onPhysSizeChanged(QSizeF(3000, 6000));
    settle();
    auto* dimensions = status.findChild<QLabel*>("physSizeLabel");
    if (!dimensions || !dimensions->isVisible())
      throw std::runtime_error("Dimensions status missing");
    const auto units = UnitsProvider::getInstance().getUnits();
    const auto text = dimensions->text();
    QTest::mousePress(dimensions, Qt::LeftButton);
    auto* popup = status.findChild<QWidget*>("pageDimensionsPopup");
    if (!popup || !popup->isVisible())
      throw std::runtime_error("Dimensions popup did not open on press");
    auto numbers = [&](int row) {
      return popup->findChild<QLabel*>(QString("dimensionValue%1").arg(row))->text().split(QChar(0x00d7));
    };
    if (std::abs(QLocale().toDouble(numbers(0)[0].trimmed()) - 3000) > .01
        || std::abs(QLocale().toDouble(numbers(0)[1].trimmed()) - 6000) > .01
        || std::abs(QLocale().toDouble(numbers(1)[0].trimmed()) - 254) > .02
        || std::abs(QLocale().toDouble(numbers(1)[1].trimmed()) - 254) > .02
        || std::abs(QLocale().toDouble(numbers(2)[0].trimmed()) - 25.4) > .002
        || std::abs(QLocale().toDouble(numbers(3)[0].trimmed()) - 10) > .002)
      throw std::runtime_error("Dimensions conversions incorrect for anisotropic DPI");
    if (UnitsProvider::getInstance().getUnits() != units || dimensions->text() != text)
      throw std::runtime_error("Dimensions popup changes selected units");
    const auto snapshots = qEnvironmentVariable("STA_SIZE_REFERENCE_SNAPSHOTS");
    if (!snapshots.isEmpty()) {
      QDir().mkpath(snapshots);
      popup->grab().save(snapshots + "/dimensions-popup.png");
    }
    QTest::mouseRelease(dimensions, Qt::LeftButton, Qt::NoModifier, QPoint(-10, -10));
    if (popup->isVisible())
      throw std::runtime_error("Dimensions popup remained after release outside label");
    QTest::mousePress(dimensions, Qt::LeftButton);
    status.clear();
    if (status.findChild<QWidget*>("pageDimensionsPopup")->isVisible())
      throw std::runtime_error("Dimensions popup remained after page clear");
  }
  // Exercise page navigation with the main view focused and Follow Page off.
  // A long list makes the previous page lie outside the viewport.
  QFile originalProject(path);
  if (!originalProject.open(QIODevice::ReadOnly))
    throw std::runtime_error("Navigation fixture missing");
  QDomDocument navigation;
  navigation.setContent(originalProject.readAll());
  originalProject.close();
  auto navRoot = navigation.documentElement();
  auto files = navRoot.firstChildElement("files"), images = navRoot.firstChildElement("images"),
       pages = navRoot.firstChildElement("pages");
  auto fileTemplate = files.firstChildElement().cloneNode(true),
       imageTemplate = images.firstChildElement().cloneNode(true),
       pageTemplate = pages.firstChildElement().cloneNode(true);
  while (!files.firstChild().isNull())
    files.removeChild(files.firstChild());
  while (!images.firstChild().isNull())
    images.removeChild(images.firstChild());
  while (!pages.firstChild().isNull())
    pages.removeChild(pages.firstChild());
  const QDir fixtureDir(QFileInfo(path).absolutePath());
  for (int n = 0; n < 24; ++n) {
    const auto name = QString("nav-%1.png").arg(n + 1, 2, 10, QChar('0'));
    QFile::copy(fixtureDir.filePath("page.png"), fixtureDir.filePath(name));
    auto f = fileTemplate.cloneNode(true).toElement();
    f.setAttribute("id", 100 + n);
    f.setAttribute("name", name);
    files.appendChild(f);
    auto im = imageTemplate.cloneNode(true).toElement();
    im.setAttribute("id", 200 + n);
    im.setAttribute("fileId", 100 + n);
    images.appendChild(im);
    auto pg = pageTemplate.cloneNode(true).toElement();
    pg.setAttribute("id", 300 + n);
    pg.setAttribute("imageId", 200 + n);
    pages.appendChild(pg);
  }
  const auto navPath = fixtureDir.filePath("navigation.ScanTailor");
  QFile navFile(navPath);
  if (!navFile.open(QIODevice::WriteOnly))
    throw std::runtime_error("Cannot create navigation fixture");
  navFile.write(navigation.toByteArray());
  navFile.close();
  std::cerr << "navigation fixture open" << std::endl;
  Access::closeWithoutSaving(window);
  window.openProject(navPath);
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the navigation project to open");
  window.resize(1000, 700);
  scenario::activate(window);
  const auto navPages = window.allPages();
  if (navPages.numPages() != 24)
    throw std::runtime_error("Navigation fixture page count wrong");
  std::cerr << "navigation fixture ready" << std::endl;
  {
    auto& config = ApplicationSettings::getInstance();
    const auto original = config.getImageEditor();
    const QString program = "C:/Program Files/Test Editor/editor.exe";
    {
      SettingsDialog dialog;
      auto* tabs = dialog.findChild<QTabWidget*>("tabWidget");
      auto* misc = dialog.findChild<QWidget*>("miscellaneousTab");
      auto* processing = dialog.findChild<QWidget*>("tab_2");
      auto* edit = dialog.findChild<QLineEdit*>("imageEditorPath");
      if (!tabs || !misc || !edit || tabs->indexOf(misc) != tabs->indexOf(processing) + 1)
        throw std::runtime_error("Miscellaneous tab is not after Processing");
      edit->setText(program);
      dialog.reject();
    }
    if (config.getImageEditor() != original)
      throw std::runtime_error("Cancel saved the image editor");
    {
      SettingsDialog dialog;
      dialog.findChild<QLineEdit*>("imageEditorPath")->setText(program);
      QMetaObject::invokeMethod(&dialog, "commitChanges", Qt::DirectConnection);
    }
    if (config.getImageEditor() != program)
      throw std::runtime_error("Image editor setting was not saved");
    {
      SettingsDialog dialog;
      auto* edit = dialog.findChild<QLineEdit*>("imageEditorPath");
      if (edit->text() != program)
        throw std::runtime_error("Image editor setting did not reload");
      dialog.findChild<QPushButton*>("clearImageEditor")->click();
      QMetaObject::invokeMethod(&dialog, "commitChanges", Qt::DirectConnection);
    }
    if (!config.getImageEditor().isEmpty())
      throw std::runtime_error("Clear did not restore the default image application");
    config.setImageEditor(original);
  }

  {
    Access::scheduler(window).cancelInteractive();
    QImage page(400, 600, QImage::Format_RGB32);
    page.fill(QColor(240, 230, 210));
    auto* previous = new BasicImageView(page);
    auto* toolbarButton = new QPushButton("Fill Presets: Text Page", previous);
    toolbarButton->setGeometry(20, 20, 220, 30);
    toolbarButton->setStyleSheet(
        "QPushButton {background: #555; color: white;} QPushButton:disabled {background: #222; color: #888;}");
    QPointer<BasicImageView> old(previous);
    Access::setImageWidget(window, previous, true);
    settle();
    auto before = imageViewFrame->grab().toImage();
    auto center = before.rect().center();
    auto color = before.pixel(center);
    Access::setImageWidget(window, &Access::processingIndicator(window), false, nullptr, true);
    if (Access::imageFrameLayout(window).stackingMode() != QStackedLayout::StackAll || !previous->isVisible()
        || previous->isEnabled())
      throw std::runtime_error("Loading overlay hid or left the old page editable");
    auto immediate = imageViewFrame->grab().toImage();
    const QRect toolbarRect(toolbarButton->mapTo(imageViewFrame, QPoint(0, 0)), toolbarButton->size());
    if (immediate.copy(toolbarRect) != before.copy(toolbarRect))
      throw std::runtime_error("Retained toolbar flashed disabled colors");
    if (immediate.pixel(center) != color)
      throw std::runtime_error("Fast page switch flashed a loading frame");
    holdFor(220ms, "the loading indicator appears after 200 ms");
    auto slow = imageViewFrame->grab().toImage();
    if (slow.pixel(center) == color)
      throw std::runtime_error("Slow loading did not display its indicator");
    const QPoint away(center.x() + 100, center.y());
    if (slow.pixel(away) != before.pixel(away))
      throw std::runtime_error("Slow loading faded the retained page outside the indicator");
    Access::processingIndicator(window).processingRestartedEffect();
    if (imageViewFrame->grab().toImage().pixel(center) != color)
      throw std::runtime_error("Rapid navigation retained a dark loading frame");
    auto* next = new BasicImageView(page);
    Access::setImageWidget(window, next, true);
    if (old || Access::imageFrameLayout(window).stackingMode() != QStackedLayout::StackOne || !next->isEnabled())
      throw std::runtime_error("Page swap retained old widgets or disabled the new page");
  }

  for (bool thumbnailFocus : {false, true}) {
    std::cerr << "navigation focus " << thumbnailFocus << std::endl;
    Access::thumbnails(window).setSelection(navPages.pageAt(19).id());
    focusButton->setChecked(false);
    const auto rect = Access::thumbnails(window).selectionLeaderSceneRect();
    thumbView->verticalScrollBar()->setValue(int(rect.top()));
    std::cerr << "navigation selection set" << std::endl;
    auto* navView = new BasicImageView(QImage(400, 600, QImage::Format_RGB32));
    Access::setImageWidget(window, navView, true);
    QWidget* focused = thumbnailFocus ? thumbView->viewport() : navView->viewport();
    focused->setFocus();
    settle();
    std::cerr << "navigation key" << std::endl;
    QTest::keyClick(focused, Qt::Key_PageUp);
    settle();
    const auto leader = Access::thumbnails(window).selectionLeader().id();
    if (Access::navigationDirection(window) != -1)
      throw std::runtime_error("Page Up did not reverse prefetch direction");
    if (leader != navPages.pageAt(18).id()
        || Access::session(window).selectedPage().get(Access::currentView(window)) != leader)
      throw std::runtime_error("Page Up desynchronized page and thumbnail selection");
    if (Access::thumbnails(window).selectedItems() != std::set<PageId>{leader})
      throw std::runtime_error("Old thumbnail remains selected after Page Up");
    const auto selectedRect
        = thumbView->viewportTransform().mapRect(Access::thumbnails(window).selectionLeaderSceneRect());
    if (!thumbView->viewport()->rect().contains(selectedRect.center().toPoint()))
      throw std::runtime_error("Keyboard navigation left selected thumbnail outside visible list");
    QWidget* nextFocus = thumbView->viewport();
    if (!thumbnailFocus) {
      auto* mainView = window.findChild<ImageViewBase*>();
      if (!mainView)
        throw std::runtime_error("No main page view after navigation");
      nextFocus = mainView->viewport();
    }
    nextFocus->setFocus();
    settle();
    QTest::keyClick(nextFocus, Qt::Key_PageDown);
    settle();
    if (Access::navigationDirection(window) != 1)
      throw std::runtime_error("Page Down did not restore forward prefetch");
    if (Access::thumbnails(window).selectionLeader().id() != navPages.pageAt(19).id())
      throw std::runtime_error("Page Down selected wrong thumbnail");
    const auto nextRect = thumbView->viewportTransform().mapRect(Access::thumbnails(window).selectionLeaderSceneRect());
    if (!thumbView->viewport()->rect().contains(nextRect.center().toPoint()))
      throw std::runtime_error("Page Down left active thumbnail off screen");
    if (focusButton->isChecked())
      throw std::runtime_error("Keyboard navigation changed Follow page preference");
  }
  Access::thumbnails(window).setSelection(navPages.pageAt(9).id());
  Access::thumbnails(window).setSelection(navPages.pageAt(19).id(), ThumbnailSequence::KEEP_SELECTION);
  const auto multiSelection = Access::thumbnails(window).selectedItems();
  Access::goPrevSelectedPage(window);
  if (Access::thumbnails(window).selectedItems() != multiSelection
      || Access::thumbnails(window).selectionLeader().id() != navPages.pageAt(9).id())
    throw std::runtime_error("Selected-page navigation lost multi-selection");
  const auto multiRect = thumbView->viewportTransform().mapRect(Access::thumbnails(window).selectionLeaderSceneRect());
  if (!thumbView->viewport()->rect().contains(multiRect.center().toPoint()))
    throw std::runtime_error("Selected-page navigation left thumbnail hidden");
  {
    auto layout = Access::session(window).stages()->pageLayoutFilter();
    layout->setUseForSize(navPages.pageAt(2).id(), false);
    layout->setUseForSize(navPages.pageAt(5).id(), false);
    Access::switchStage(window, 5);
    settle();
    sizeFilter->setCurrentIndex(2);
    settle();
    require(Access::thumbnails(window).toPageSequence().numPages() == 2,
            "Excluded filter did not show only exceptions");
    require(window.allPages().numPages() == navPages.numPages(), "Filtered view narrowed All Pages apply scope");
    Access::goToPage(window, navPages.pageAt(2).id());
    Access::goNextPage(window);
    require(Access::thumbnails(window).selectionLeader().id() == navPages.pageAt(5).id(),
            "Page navigation did not respect visible filter");
    // The same filter is available in all three page-layout/output stages.
    // It changes browsing, while All Pages remains the complete project.
    for (int stage : {3, 4, 5}) {
      if (stage == 3)
        Access::switchStage(window, 4);
      else if (stage == 4)
        Access::switchStage(window, 5);
      else
        Access::switchStage(window, 6);
      settle();
      require(Access::sizeFilterRow(window)->isVisibleTo(&window),
              "Size filter missing from Select Content, Margins or Output");
      require(sizeFilter->currentIndex() == 2 && Access::thumbnails(window).toPageSequence().numPages() == 2,
              "Stage switch lost exception filter");
      require(window.allPages().numPages() == navPages.numPages(), "Filtered stage narrowed All Pages apply scope");
      const std::set<PageId> excluded{navPages.pageAt(2).id(), navPages.pageAt(5).id()};
      auto checkFilteredSort = [&] {
        const auto shown = Access::thumbnails(window).toPageSequence();
        require(shown.selectAll() == excluded, "Sorting restored pages hidden by the exclusion filter");
        require(window.allPages().numPages() == navPages.numPages(), "Sorted filter narrowed All Pages apply scope");
        Access::goToPage(window, shown.pageAt(0).id());
        Access::goNextPage(window);
        require(Access::thumbnails(window).selectionLeader().id() == shown.pageAt(1).id(),
                "Sorted forward navigation left visible pages");
        Access::goNextPage(window);
        require(Access::thumbnails(window).selectionLeader().id() == shown.pageAt(1).id(),
                "Sorted navigation passed last visible page");
        Access::goPrevPage(window);
        Access::goPrevPage(window);
        require(Access::thumbnails(window).selectionLeader().id() == shown.pageAt(0).id(),
                "Sorted backward navigation left visible pages");
      };
      for (int order = 0; order < sortOptions->count(); ++order) {
        sortOptions->setCurrentIndex(order);
        checkFilteredSort();
        sortingOrderBtn->click();
        checkFilteredSort();
        pauseSortingBtn->setChecked(true);
        checkFilteredSort();
        pauseSortingBtn->setChecked(false);
        checkFilteredSort();
        sortingOrderBtn->click();
        sizeFilter->setCurrentIndex(1);
        const auto included = Access::thumbnails(window).toPageSequence().selectAll();
        require(included.size() == size_t(navPages.numPages() - 2) && !included.count(navPages.pageAt(2).id())
                    && !included.count(navPages.pageAt(5).id()),
                "Sorted included filter contains an excluded page");
        Access::pageOrderingChanged(window, order);
        require(Access::thumbnails(window).toPageSequence().selectAll() == included,
                "Reordering discarded the included filter");
        sizeFilter->setCurrentIndex(2);
        checkFilteredSort();
      }
      sortOptions->setCurrentIndex(0);
      Access::goToPage(window, navPages.pageAt(2).id());
      Access::goNextPage(window);
      require(Access::thumbnails(window).selectionLeader().id() == navPages.pageAt(5).id(),
              "Filtered stage navigation included a hidden page");
      sizeFilter->setCurrentIndex(1);
      require(Access::thumbnails(window).toPageSequence().numPages() == navPages.numPages() - 2,
              "Included filter count differs by stage");
      sizeFilter->setCurrentIndex(0);
      require(Access::thumbnails(window).toPageSequence().numPages() == navPages.numPages(),
              "All-pages filter failed in added stage");
      sizeFilter->setCurrentIndex(2);
    }
    Access::switchStage(window, 1);
    settle();
    require(!Access::sizeFilterRow(window)->isVisibleTo(&window)
                && Access::thumbnails(window).toPageSequence().numPages() == navPages.numPages(),
            "Filter leaked into Fix Orientation");
    Access::switchStage(window, 5);
    settle();
    layout->setUseForSize(navPages.pageAt(2).id(), true);
    layout->setUseForSize(navPages.pageAt(5).id(), true);
    Access::resetThumbnails(window, Access::pageOrderProvider(window), ThumbnailSequence::RESET_SELECTION);
    Access::updateMainArea(window);
    require(Access::thumbnails(window).toPageSequence().numPages() == 0, "Empty exception filter failed");
    sizeFilter->setCurrentIndex(0);
    settle();
    require(Access::thumbnails(window).toPageSequence().numPages() == navPages.numPages(),
            "Cannot recover All Pages from empty filter");
    layout->setUseForSize(navPages.pageAt(2).id(), false);
    const auto roundtrip = QFileInfo(path).dir().filePath("size-reference-roundtrip.ScanTailor");
    require(Access::save(window, roundtrip), "Save reference classification failed");
    Access::closeWithoutSaving(window);
    window.openProject(roundtrip);
    waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the saved project to reopen");
    require(!Access::session(window).stages()->pageLayoutFilter()->useForSize(navPages.pageAt(2).id()),
            "Project reopen lost reference exclusion");
    Access::switchStage(window, 5);
    settle();
    sizeFilter->setCurrentIndex(2);
    settle();
    require(sizeFilter->itemText(0).contains(QString::number(navPages.numPages()))
                && sizeFilter->itemText(2).contains("(1 page)"),
            "Filter counts missing");
    const auto snapshots = qEnvironmentVariable("STA_SIZE_REFERENCE_SNAPSHOTS");
    if (!snapshots.isEmpty()) {
      require(sizeFilter->mapTo(&window, QPoint()).y() > thumbView->mapTo(&window, QPoint(0, thumbView->height())).y(),
              "Filter not below thumbnail view");
      QDir().mkpath(snapshots);
      window.grab().save(snapshots + "/margins-filter.png");
    }
    Access::switchStage(window, 4);
    settle();
    auto* section = window.findChild<CollapsibleGroupBox*>("pageSizeCalculationGroup");
    require(section, "Reference section absent");
    section->setCollapsed(false);
    auto* apply = window.findChild<QPushButton*>("applySizeReferenceButton");
    require(apply && apply->isVisibleTo(&window), "Reference Apply absent");
    if (!snapshots.isEmpty()) {
      for (int n = 0; n < 5; ++n)
        QApplication::processEvents();
      auto* explanation = window.findChild<QLabel*>("sizeReferenceExplanation");
      if (!explanation || explanation->height() < explanation->heightForWidth(explanation->width()))
        throw std::runtime_error("Reference explanation clipped");
      window.grab().save(snapshots + "/select-content-section.png");
    }
    section->setCollapsed(true);
    require(!apply->isVisibleTo(&window), "Collapsed reference heading still shows Apply");
    section->setCollapsed(false);
    require(apply->isVisibleTo(&window), "Reopened reference heading hides Apply");
    apply->click();
    QDialog* dialog = nullptr;
    for (auto* candidate : window.findChildren<QDialog*>())
      if (candidate->windowTitle() == "Apply page size calculation")
        dialog = candidate;
    require(dialog, "Reference Apply requester absent");
    require(!dialog->findChild<QGroupBox*>("optionsBox")->isVisible(), "Reference Apply exposes content box options");
    dialog->findChild<QRadioButton*>("allPagesRB")->setChecked(true);
    QMetaObject::invokeMethod(dialog, "onSubmit", Qt::DirectConnection);
    settle();
    for (const auto& page : navPages)
      require(!Access::session(window).stages()->pageLayoutFilter()->useForSize(page.id()),
              "Reference Apply missed pages");
    require(sizeFilter->currentIndex() == 2 && sizeFilter->itemText(1).contains("(0 pages)"),
            "Live counts reset filter or missed bulk change");
    require(Access::thumbnails(window).toPageSequence().numPages() == navPages.numPages(),
            "Select Content filter did not refresh after reference Apply");
    {
      std::set<PageId> gone{navPages.pageAt(0).id(), navPages.pageAt(1).id()};
      Access::removeFromProject(window, gone);
      settle();
      const QString left = QString("(%1 pages)").arg(navPages.numPages() - 2);
      require(sizeFilter->itemText(0).contains(left) && sizeFilter->itemText(2).contains(left)
                  && sizeFilter->itemText(1).contains("(0 pages)"),
              "Filter counts not updated after removing pages");
    }
    {  // White on black pages: listed only while the project has such pages (1.0.93).
      require(sizeFilter->count() == 3, "White on black listed without such pages");
      const auto seq = Access::session(window).pages()->toPageSequence(Access::currentView(window));
      const PageId inv = seq.pageAt(0).id();
      auto out = Access::session(window).stages()->outputFilter()->settings();
      auto pp = out->getOutputProcessingParams(inv);
      pp.setBlackOnWhiteSetManually(true);
      out->setOutputProcessingParams(inv, pp);
      out->setBlackOnWhite(inv, false);
      Access::reload(window);
      settle();
      require(sizeFilter->count() == 4 && sizeFilter->itemText(3).contains("(1 page)"), "White on black item missing");
      sizeFilter->setCurrentIndex(3);
      settle();
      require(Access::thumbnails(window).toPageSequence().numPages() == 1
                  && Access::thumbnails(window).toPageSequence().pageAt(0).id() == inv,
              "White on black filter shows other pages");
      out->setBlackOnWhite(inv, true);
      Access::reload(window);
      settle();
      require(sizeFilter->count() == 3 && sizeFilter->currentIndex() == 0
                  && Access::thumbnails(window).toPageSequence().numPages() == seq.numPages(),
              "White on black item stayed after the last such page");
      std::cout << "white on black filter: shown with 1 page, gone with 0" << std::endl;
    }
  }
  Access::closeWithoutSaving(window);
  window.openProject(path);
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the project to reopen");
  QImage image(400, 600, QImage::Format_RGB32);
  image.fill(Qt::white);
  auto* view = new BasicImageView(image);
  Access::setImageWidget(window, view, true);
  settle();
  view->setZoomLevel(3.);
  view->setWidgetFocalPoint(QPointF(30, 40));
  auto* fit = window.findChild<QAction*>("actionFitPage");
  if (!fit || fit->shortcut() != QKeySequence("Ctrl+0"))
    throw std::runtime_error("Fit shortcut missing");
  fit->trigger();
  settle();
  if (view->zoomLevel() != 1.)
    throw std::runtime_error("Fit did not reset zoom");
  const auto center = view->imageToWidget().map(QPointF(200, 300));
  if ((center - QPointF(view->viewport()->rect().center())).manhattanLength() > 4.)
    throw std::runtime_error("Fit did not recenter image");
  const auto page = window.allPages().pageAt(0);
  auto outputSettings = Access::session(window).stages()->outputFilter()->settings();
  auto params = outputSettings->getParams(page.id());
  params.setOutputDpi(Dpi(300, 300));
  auto color = params.colorParams();
  color.setColorMode(output::COLOR_GRAYSCALE);
  params.setColorParams(color);
  outputSettings->setParams(page.id(), params);
  PropertySet properties;
  properties.locateOrCreate<output::FillColorProperty>()->setColor(Qt::white);
  ZoneSet fills;
  fills.add(Zone(SerializableSpline(QPolygonF(QRectF(50, 50, 40, 40))), properties));
  outputSettings->setFillZones(page.id(), fills);
  auto task
      = Access::session(window).createPageTask(page, Access::session(window).stages()->outputFilterIdx(), true, false);
  auto result = (*task)();
  if (!reachedStage(result, Access::session(window).stages()->outputFilter()))
    throw std::runtime_error("Cannot create warm-up fixture output");
  if (!Access::save(window, path))
    throw std::runtime_error("Cannot save warm-up fixture project");
  const auto outputPath = Access::session(window).fileNames().filePathFor(page.id());
  auto bytes = [](const QString& name) {
    QFile file(name);
    if (!file.open(QIODevice::ReadOnly))
      throw std::runtime_error("Cannot read warm-up fixture file");
    return file.readAll();
  };
  const auto outputBefore = bytes(outputPath), projectBefore = bytes(path);
  Access::closeWithoutSaving(window);
  // A realistic-size batch with 112 already exported small fixture pages.
  QDomDocument batchDoc;
  batchDoc.setContent(projectBefore);
  auto batchRoot = batchDoc.documentElement();
  auto bf = batchRoot.firstChildElement("files"), bi = batchRoot.firstChildElement("images"),
       bp = batchRoot.firstChildElement("pages");
  auto ft = bf.firstChildElement().cloneNode(true), it = bi.firstChildElement().cloneNode(true),
       pt = bp.firstChildElement().cloneNode(true);
  while (!bf.firstChild().isNull())
    bf.removeChild(bf.firstChild());
  while (!bi.firstChild().isNull())
    bi.removeChild(bi.firstChild());
  while (!bp.firstChild().isNull())
    bp.removeChild(bp.firstChild());
  batchRoot.removeChild(batchRoot.firstChildElement("filters"));
  batchRoot.appendChild(batchDoc.createElement("filters"));
  for (int n = 0; n < 112; ++n) {
    const auto name = QString("batch-%1.png").arg(n, 3, 10, QChar('0'));
    QFile::copy(fixtureDir.filePath("page.png"), fixtureDir.filePath(name));
    auto f = ft.cloneNode(true).toElement();
    f.setAttribute("id", 1000 + n);
    f.setAttribute("name", name);
    bf.appendChild(f);
    auto im = it.cloneNode(true).toElement();
    im.setAttribute("id", 2000 + n);
    im.setAttribute("fileId", 1000 + n);
    bi.appendChild(im);
    auto pg = pt.cloneNode(true).toElement();
    pg.setAttribute("id", 3000 + n);
    pg.setAttribute("imageId", 2000 + n);
    bp.appendChild(pg);
  }
  const auto batchPath = fixtureDir.filePath("batch112.ScanTailor");
  QFile batchFile(batchPath);
  batchFile.open(QIODevice::WriteOnly);
  batchFile.write(batchDoc.toByteArray());
  batchFile.close();
  window.openProject(batchPath);
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the 112-page project to open");
  Access::scheduler(window).cancelInteractive();
  auto batchPages = window.allPages();
  auto batchSettings = Access::session(window).stages()->outputFilter()->settings();
  for (const auto& pg : batchPages) {
    auto task
        = Access::session(window).createPageTask(pg, Access::session(window).stages()->outputFilterIdx(), true, false);
    auto result = (*task)();
    if (!reachedStage(result, Access::session(window).stages()->outputFilter()))
      throw std::runtime_error("Cannot prepare 112-page output fixture");
  }
  auto cacheCheck = Access::session(window).createReadinessCheck(Access::session(window).stages()->outputFilterIdx());
  auto readyCount = [&] {
    int count = 0;
    for (const auto& pg : batchPages) {
      output::OutputReadinessCollector ready;
      cacheCheck->process(pg, &ready);
      if (ready.current)
        ++count;
    }
    return count;
  };
  readyCount();
  if (readyCount() != 112)
    throw std::runtime_error("112 fixture exports are not current");
  {
    const auto sourcePath = batchPages.pageAt(3).imageId().filePath();
    const auto sourceBytes = bytes(sourcePath);
    const auto sourceStamp = QFileInfo(sourcePath).lastModified();
    QFile changed(sourcePath);
    changed.open(QIODevice::ReadWrite);
    changed.setFileTime(sourceStamp.addSecs(2), QFileDevice::FileModificationTime);
    changed.close();
    output::OutputReadinessCollector check;
    cacheCheck->process(batchPages.pageAt(3), &check);
    if (check.current || check.sourceUnchanged)
      throw std::runtime_error("Changed source was treated as current");
    changed.open(QIODevice::WriteOnly);
    changed.write(sourceBytes);
    // Closing flushes the buffered bytes and, on Linux and macOS, sets the modification time; set the old time after.
    changed.close();
    changed.open(QIODevice::ReadWrite);
    changed.setFileTime(sourceStamp, QFileDevice::FileModificationTime);
    changed.close();
    if (readyCount() != 112)
      throw std::runtime_error("Restored source metadata did not match");
  }
  Access::setCurrentStageIndex(window, Access::session(window).stages()->outputFilterIdx());
  Access::setDebugEnabled(window, false);
  QElapsedTimer batchTimer;
  batchTimer.start();
  Access::startBatch(window);
  if (Access::batchInProgress(window))
    throw std::runtime_error("Unchanged batch queued unnecessary output tasks");
  const double noChangeMS = batchTimer.nsecsElapsed() / 1e6;
  Access::scheduler(window).cancelInteractive();
  const auto missingPage = batchPages.pageAt(77).id();
  const auto missingPath = Access::session(window).fileNames().filePathFor(missingPage);
  if (!QFile::remove(missingPath) || readyCount() != 111)
    throw std::runtime_error("Missing TIFF was incorrectly skipped");
  Access::startBatch(window);
  if (!Access::batchInProgress(window) || Access::scheduler(window).batchSelectedPage().id() != missingPage)
    throw std::runtime_error("Missing TIFF was not queued for regeneration");
  waitForBatchEnd(window, 10s, "the missing TIFF to be regenerated");
  if (!QFileInfo::exists(missingPath) || readyCount() != 112)
    throw std::runtime_error("Missing TIFF was not regenerated");
  Access::scheduler(window).cancelInteractive();
  {
    QFile changed(missingPath);
    changed.open(QIODevice::ReadWrite);
    changed.setFileTime(QFileInfo(missingPath).lastModified().addSecs(2), QFileDevice::FileModificationTime);
    changed.close();
    if (readyCount() != 111)
      throw std::runtime_error("Modified TIFF was incorrectly skipped");
    Access::startBatch(window);
    waitForBatchEnd(window, 10s, "the modified TIFF to be regenerated");
    if (readyCount() != 112)
      throw std::runtime_error("Modified TIFF was not regenerated");
  }
  Access::scheduler(window).cancelInteractive();
  const auto dirty = batchPages.pageAt(55).id();
  PropertySet repair;
  repair.locateOrCreate<output::FillColorProperty>()->setColor(Qt::black);
  ZoneSet edits;
  edits.add(Zone(SerializableSpline(QPolygonF(QRectF(80, 80, 25, 25))), repair));
  batchSettings->setFillZones(dirty, edits);
  batchSettings->markFillThumbnailPreview(dirty);
  if (readyCount() != 111)
    throw std::runtime_error("Pending fill edit was skipped by export preflight");
  std::map<PageId, QDateTime> stamps;
  for (const auto& pg : batchPages)
    stamps[pg.id()] = QFileInfo(Access::session(window).fileNames().filePathFor(pg.id())).lastModified();
  ImageLoader::clearCache();
  batchTimer.restart();
  Access::startBatch(window);
  if (!Access::batchInProgress(window) || Access::scheduler(window).batchSelectedPage().id() != dirty)
    throw std::runtime_error("Batch did not select the sole changed page");
  // Not waitForBatchEnd: its idle tail would be counted in the measured time below.
  waitUntil([&] { return !Access::batchInProgress(window); }, 10s, "the changed-page batch");
  if (Access::batchInProgress(window) || readyCount() != 112)
    throw std::runtime_error("Changed-page batch did not complete");
  const double oneChangeMS = batchTimer.nsecsElapsed() / 1e6;
  for (const auto& pg : batchPages)
    if (pg.id() != dirty
        && QFileInfo(Access::session(window).fileNames().filePathFor(pg.id())).lastModified() != stamps[pg.id()])
      throw std::runtime_error("Unchanged export was rewritten");
  auto stored = batchSettings->getOutputParams(dirty);
  if (!stored || !output::FillZoneComparator::equal(stored->fillZones(), edits))
    throw std::runtime_error("Fill edits were not exported");
  std::cout << "112-page batch: unchanged=" << noChangeMS << " ms, one fill edit=" << oneChangeMS << " ms" << std::endl;
  const auto reportPath = qEnvironmentVariable("STA_BATCH_REPORT");
  if (!reportPath.isEmpty()) {
    QJsonObject report{{"pages", 112},
                       {"source_dimensions", "400x600"},
                       {"unchanged_batch_ms", noChangeMS},
                       {"one_changed_fill_cold_cache_ms", oneChangeMS},
                       {"unchanged_exports_rewritten", 0},
                       {"pending_preview_exported", true},
                       {"deleted_tiff_regenerated", true},
                       {"modified_tiff_regenerated", true},
                       {"changed_source_invalidates_export", true}};
    QFile reportFile(reportPath);
    if (reportFile.open(QIODevice::WriteOnly))
      reportFile.write(QJsonDocument(report).toJson());
  }
  Access::closeWithoutSaving(window);
  {  // Exercise real thumbnail mouse events, independently of page rendering.
    auto& settings = ApplicationSettings::getInstance();
    const bool confirmSelection = settings.isCancelingSelectionQuestionEnabled();
    settings.setCancelingSelectionQuestionEnabled(false);
    QGraphicsView view;
    view.resize(320, 600);
    ThumbnailSequence sequence(QSizeF(100, 140), ThumbnailSequence::SINGLE_COLUMN);
    sequence.attachView(&view);
    sequence.reset(navPages, ThumbnailSequence::RESET_SELECTION);
    view.show();
    settle();
    std::vector<QRectF> rectangles;
    for (int i = 0; i < navPages.numPages(); ++i) {
      sequence.setSelection(navPages.pageAt(i).id());
      rectangles.push_back(sequence.selectionLeaderSceneRect());
    }
    auto click = [&](int i, Qt::KeyboardModifiers modifiers) {
      view.ensureVisible(rectangles[i]);
      settle();
      QTest::mouseClick(view.viewport(), Qt::LeftButton, modifiers, view.mapFromScene(rectangles[i].center()));
    };
    auto expect = [&](std::initializer_list<int> indices) {
      std::set<PageId> expected;
      for (int i : indices)
        expected.insert(navPages.pageAt(i).id());
      if (sequence.selectedItems() != expected)
        throw std::runtime_error("Thumbnail modifier selection mismatch");
    };
    click(0, Qt::NoModifier);
    click(3, Qt::ControlModifier);
    expect({0, 3});
    click(6, Qt::ControlModifier | Qt::ShiftModifier);
    expect({0, 3, 4, 5, 6});
    click(4, Qt::ControlModifier | Qt::ShiftModifier);
    expect({0, 3, 4, 5, 6});
    click(5, Qt::ControlModifier);
    expect({0, 3, 4, 6});
    click(9, Qt::NoModifier);
    expect({9});
    click(7, Qt::ShiftModifier);
    expect({7, 8, 9});
    sequence.setSelectionModeEnabled(true);
    click(11, Qt::ControlModifier | Qt::ShiftModifier);
    expect({7, 8, 9, 10, 11});
    sequence.setSelectionModeEnabled(false);
    click(1, Qt::NoModifier);
    click(3, Qt::ShiftModifier);
    expect({1, 2, 3});
    settings.setCancelingSelectionQuestionEnabled(confirmSelection);
  }
  projectDrops(window, path);
  closeKeepsUnsavedProject(window, path);
}

void HomeScreenChecks::projectDrops(MainWindow& window, const QString& path) {
  std::cerr << "project drop checks" << std::endl;
  auto bytes = [](const QString& name) {
    QFile file(name);
    if (!file.open(QIODevice::ReadOnly))
      throw std::runtime_error("Drop fixture unreadable");
    return file.readAll();
  };
  {
    QTemporaryDir comparison;
    const auto a = comparison.filePath("a"), b = comparison.filePath("b");
    for (const auto& name : {a, b}) {
      QFile file(name);
      require(file.open(QIODevice::WriteOnly), "Comparison fixture failed");
      file.write("equal");
    }
    require(ProjectSession::sameFileContents(a, b), "Equal files compare unequal");
    {
      QFile file(b);
      require(file.open(QIODevice::WriteOnly), "Comparison fixture update failed");
      file.write("other");
    }
    require(!ProjectSession::sameFileContents(a, b), "Same-length edits were treated as unchanged");
  }
  const auto alternate
      = QFileInfo(path).dir().filePath(QString::fromUtf8("Dropped project \xc3\xa9 & spaces.ScAnTaIlOr"));
  require(QFile::copy(path, alternate), "Cannot copy dropped project fixture");
  Access::closeWithoutSaving(window);
  auto drag = [&](const QList<QUrl>& urls, bool expected, bool finish = true, QWidget* target = nullptr) {
    if (!target)
      target = &window;
    QMimeData mime;
    mime.setUrls(urls);
    QDragEnterEvent enter(QPoint(20, 20), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &enter);
    require(enter.isAccepted() == expected, "Project drag acceptance mismatch");
    if (enter.isAccepted()) {
      if (finish) {
        QDropEvent drop(QPointF(20, 20), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(target, &drop);
        require(drop.isAccepted() && drop.dropAction() == Qt::CopyAction, "Project drop was not accepted as a copy");
      } else {
        QDragLeaveEvent leave;
        QApplication::sendEvent(target, &leave);
      }
    }
  };
  require(window.acceptDrops(), "Main window does not accept drops");
  drag({QUrl::fromLocalFile(QFileInfo(path).dir().filePath("page.png"))}, false);
  drag({QUrl::fromLocalFile(path), QUrl::fromLocalFile(alternate)}, false);
  drag({QUrl("https://example.invalid/test.ScanTailor")}, false);
  drag({QUrl::fromLocalFile(QFileInfo(path).dir().filePath("missing.ScanTailor"))}, false);
  drag({QUrl::fromLocalFile(QFileInfo(path).absolutePath())}, false);
  Access::scheduler(window).beginBatch();
  drag({QUrl::fromLocalFile(alternate)}, false);
  Access::scheduler(window).stopBatch();
  drag({QUrl::fromLocalFile(alternate)}, true, true, window.centralWidget());
  require(Access::projectDropPending(window) && !Access::isProjectLoaded(window),
          "Drop opened project before event completion");
  drag({QUrl::fromLocalFile(path)}, false);
  waitUntil([&] { return Access::session(window).projectFile() == alternate; }, 10s, "the dropped project to open");
  std::cerr << "home drop opened" << std::endl;
  require(Access::session(window).projectFile() == alternate && window.allPages().numPages() == 1
              && !Access::projectDropPending(window),
          "Project did not open from home drop");
  const auto page = window.allPages().pageAt(0).id();
  const bool editedReference = !Access::session(window).stages()->pageLayoutFilter()->useForSize(page);
  Access::session(window).stages()->pageLayoutFilter()->setUseForSize(page, editedReference);
  const auto unchanged = bytes(alternate);
  bool prompted = false;
  QMessageBox::StandardButton choice = QMessageBox::Cancel;
  QTimer answer;
  answer.setInterval(5);
  QObject::connect(&answer, &QTimer::timeout, &window, [&] {
    if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
      std::cerr << "drop prompt: " << box->text().toStdString() << std::endl;
      prompted = true;
      if (auto* button = box->button(choice))
        button->click();
      else
        box->reject();
    }
  });
  answer.start();
  drag({QUrl::fromLocalFile(path)}, true, true, child<QGraphicsView>(window, "thumbView")->viewport());
  waitUntil([&] { return prompted && !Access::projectDropPending(window); }, 10s, "the cancelled drop to finish");
  answer.stop();
  std::cerr << "cancel drop returned prompt=" << prompted
            << " same=" << (Access::session(window).projectFile() == alternate)
            << " reference=" << Access::session(window).stages()->pageLayoutFilter()->useForSize(page)
            << " expected=" << editedReference << " pending=" << Access::projectDropPending(window) << std::endl;
  require(prompted && Access::session(window).projectFile() == alternate
              && Access::session(window).stages()->pageLayoutFilter()->useForSize(page) == editedReference
              && !Access::projectDropPending(window),
          "Cancel did not preserve dropped-over project edits");
  require(bytes(alternate) == unchanged, "Cancelled drop modified project file");
  prompted = false;
  choice = QMessageBox::No;
  answer.start();
  drag({QUrl::fromLocalFile(path)}, true);
  waitUntil([&] { return prompted && Access::session(window).projectFile() == path; }, 10s,
            "the discarding drop to open the project");
  answer.stop();
  std::cerr << "discard drop returned" << std::endl;
  require(prompted && Access::session(window).projectFile() == path && bytes(alternate) == unchanged,
          "Discard-and-open drop failed or saved discarded edits");
  const auto savePage = window.allPages().pageAt(0).id();
  PropertySet fillProperties;
  fillProperties.locateOrCreate<output::FillColorProperty>()->setColor(Qt::white);
  ZoneSet savedFills;
  savedFills.add(Zone(SerializableSpline(QPolygonF(QRectF(40, 40, 10, 10))), fillProperties));
  Access::session(window).stages()->outputFilter()->settings()->setFillZones(savePage, savedFills);
  const auto beforeSave = bytes(path);
  prompted = false;
  choice = QMessageBox::Yes;
  answer.start();
  drag({QUrl::fromLocalFile(alternate)}, true);
  waitUntil([&] { return prompted && Access::session(window).projectFile() == alternate; }, 10s,
            "the saving drop to open the project");
  answer.stop();
  std::cerr << "save drop returned prompt=" << prompted
            << " same=" << (Access::session(window).projectFile() == alternate)
            << " changed=" << (bytes(path) != beforeSave) << std::endl;
  require(prompted && Access::session(window).projectFile() == alternate && bytes(path) != beforeSave,
          "Save-and-open project drop failed");
  Access::closeWithoutSaving(window);
  std::cout << "Project drops: local file, mixed-case extension, Unicode/spaces, save/discard/cancel, batch and "
               "invalid-input guards passed"
            << std::endl;
}

// Close > Save on an untitled project must not close it unless the file was written (a cancelled picker or a
// failed write would otherwise lose the edits).
void HomeScreenChecks::closeKeepsUnsavedProject(MainWindow& window, const QString& path) {
  std::cerr << "close keeps unsaved project" << std::endl;
  Access::closeWithoutSaving(window);
  window.openProject(path);
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the project to open for the close check");
  Access::session(window).setProjectFile(QString());
  QTemporaryDir target;
  require(target.isValid(), "Close check folder failed");
  int pickerCalls = 0;
  QString pickerAnswer;
  Access::setProjectFileChooser(window, [&](const QString&) {
    ++pickerCalls;
    return pickerAnswer;
  });
  int saveQuestions = 0;
  QTimer answer;
  answer.setInterval(5);
  QObject::connect(&answer, &QTimer::timeout, &window, [&] {
    auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
    if (!box)
      return;
    if (auto* yes = box->button(QMessageBox::Yes)) {
      ++saveQuestions;
      yes->click();
    } else {
      box->reject();
    }
  });
  answer.start();
  const QString saved = target.filePath("saved.ScanTailor");

  require(!Access::closeInteractive(window), "Close returned true although the Save As picker was cancelled");
  require(Access::isProjectLoaded(window) && pickerCalls == 1 && saveQuestions == 1,
          "Cancelling the Save As picker closed the project");

  pickerAnswer = target.filePath("missing folder/lost.ScanTailor");
  require(!Access::closeInteractive(window), "Close returned true although the project file could not be written");
  require(Access::isProjectLoaded(window) && pickerCalls == 2 && Access::session(window).projectFile().isEmpty()
              && !QFileInfo::exists(pickerAnswer),
          "A failed save closed the project");

  pickerAnswer = saved;
  require(Access::closeInteractive(window), "Close failed after a successful save");
  answer.stop();
  require(!Access::isProjectLoaded(window) && QFileInfo::exists(saved), "A successful save did not close the project");
  Access::setProjectFileChooser(window, nullptr);
  std::cout << "Close keeps an untitled project after a cancelled or failed save: passed" << std::endl;
}

// Close path of the real app: delete a MainWindow whose thumbnail list is
// scrolled away from the top with a page selected (main.cpp uses WA_DeleteOnClose).
void HomeScreenChecks::shutdown(const QString& path) {
  auto* window = new MainWindow();
  window->resize(1000, 700);
  window->show();
  window->openProject(path);
  waitUntil([&] { return Access::isProjectLoaded(*window); }, 10s, "the project to open");
  const auto pages = window->allPages();
  if (pages.numPages() < 10)
    throw std::runtime_error("Shutdown fixture too small");
  Access::goToPage(*window, pages.pageAt(pages.numPages() - 1).id());
  settle();
  auto* bar = child<QGraphicsView>(*window, "thumbView")->verticalScrollBar();
  bar->setValue(bar->maximum());
  settle();
  if (bar->value() == 0 || Access::thumbnails(*window).selectionLeaderSceneRect().isNull())
    throw std::runtime_error("Thumbnail list not scrolled or nothing selected");
  std::cout << "thumb scroll value " << bar->value() << " of " << bar->maximum() << std::endl;
  // STA_SHUTDOWN_CLOSE_FIRST=1 follows the real close path (closeProjectInteractive ends in
  // closeProjectWithoutSaving).
  if (qEnvironmentVariableIntValue("STA_SHUTDOWN_CLOSE_FIRST"))
    Access::closeWithoutSaving(*window);
  delete window;
  std::cout << "MainWindow destroyed with scrolled thumbnails: ok" << std::endl;
}

// Window and recent projects: one entry per project however its path is spelled; opening a
// project does not widen the window (side panels take their room from the page area); a
// restored window that sticks out of the screen is moved in; the home screen fits 900 pixels.
void HomeScreenChecks::windowProject(const QString& path) {
  {
    QSettings settings;
    settings.remove("project/recent");
    settings.beginWriteArray("project/recent");
#ifdef Q_OS_WIN
    const QStringList spellings{"C:\\Scans\\Frontier\\a.ScanTailor", "C:/Scans/Frontier/a.ScanTailor",
                                "c:/scans/frontier/A.ScanTailor", "C:/Scans/Frontier/./b.ScanTailor",
                                "C:/Scans/Frontier/b.ScanTailor"};
#else
    // Backslashes, drive letters and upper/lower case do not make one path out of two elsewhere.
    const QStringList spellings{"/Scans/Frontier/a.ScanTailor", "/Scans/Frontier//a.ScanTailor",
                                "/Scans/Frontier/./a.ScanTailor", "/Scans/Frontier/./b.ScanTailor",
                                "/Scans/Frontier/b.ScanTailor"};
#endif
    for (int i = 0; i < spellings.size(); ++i) {
      settings.setArrayIndex(i);
      settings.setValue("path", spellings[i]);
    }
    settings.endArray();
  }
  RecentProjects recent;
  recent.read();
  int count = 0;
  recent.enumerate([&](const QString&) { ++count; });
  require(count == 2, "Recent projects kept " + std::to_string(count) + " entries for 2 projects");
#ifdef Q_OS_WIN
  recent.setMostRecent("C:\\Scans\\Frontier\\b.ScanTailor");
  const QString expectedFirst = "C:/Scans/Frontier/b.ScanTailor";
#else
  recent.setMostRecent("/Scans/Frontier/../Frontier/b.ScanTailor");
  const QString expectedFirst = "/Scans/Frontier/b.ScanTailor";
#endif
  count = 0;
  QString first;
  recent.enumerate([&](const QString& p) {
    if (count++ == 0)
      first = p;
  });
  require(count == 2 && first == expectedFirst, "Reopening a project under another spelling added a duplicate");
  MainWindow window;
  window.show();
  settle();
  auto* thumbView = child<QGraphicsView>(window, "thumbView");
  auto* thumbnailsDockWidget = child<QDockWidget>(window, "thumbnailsDockWidget");
  auto* filterDockWidget = child<QDockWidget>(window, "filterDockWidget");
  require(window.minimumSizeHint().width() <= 900,
          "The home screen needs " + std::to_string(window.minimumSizeHint().width()) + " pixels");
  if (!qEnvironmentVariable("STA_HOME_SHOT").isEmpty()) {
    window.resize(900, 700);
    settle();
    window.grab().save(qEnvironmentVariable("STA_HOME_SHOT"));
  }
  const int width = std::max(1100, window.minimumSizeHint().width() + 50);
  window.resize(width, 800);
  settle();
  window.openProject(path);
  waitUntil([&] { return Access::isProjectLoaded(window) && scenario::thumbnailsComplete(window); }, 30s,
            "the thumbnails after opening the project");
  std::cout << "width before " << width << ", after opening the project " << window.width() << std::endl;
  require(window.width() == width, "Opening a project changed the window width");
  // The thumbnail panel can be made as narrow as its widest thumbnail (portrait pages fill only
  // part of the thumbnail size setting).
  settle();
  Access::updateThumbViewMinWidth(window);
  const double widest = Access::thumbnails(window).widestItemWidth(), box = Access::maxLogicalThumbSize(window).width();
  const int before = thumbnailsDockWidget->width();
  // Dragging the panel edge must never show a horizontal scroll bar under the thumbnails.
  for (int w : {380, 340, 300, 260, 220, 190, 240, 320}) {
    window.resizeDocks({thumbnailsDockWidget}, {w}, Qt::Horizontal);
    QApplication::processEvents();
    require(!thumbView->horizontalScrollBar()->isVisible(),
            "A horizontal scroll bar appeared while resizing the thumbnail panel");
    settle();
    require(!thumbView->horizontalScrollBar()->isVisible(),
            "A horizontal scroll bar appeared while resizing the thumbnail panel");
  }
  settle();
  window.resizeDocks({thumbnailsDockWidget}, {60}, Qt::Horizontal);
  settle();
  const int narrowest = thumbnailsDockWidget->width();
  std::cout << "thumbnails: size setting " << box << ", widest thumbnail " << widest << "; panel " << before
            << " -> narrowest " << narrowest << std::endl;
  require(widest > 0 && widest < box, "The test project should have thumbnails narrower than the size setting");
  // Before 1.0.31 the panel could not get narrower than the size setting plus the icon column.
  require(narrowest < box, "The thumbnail panel cannot be made narrower than the thumbnail size setting");
  std::cout << "thumbnail list width " << thumbView->viewport()->width() << " (scroll bar "
            << (thumbView->verticalScrollBar()->isVisible() ? "shown" : "hidden") << ")" << std::endl;
  require(thumbView->viewport()->width() + 1 >= widest, "The narrowest thumbnail panel cuts off thumbnails");
  // Equal dark margins left and right of the thumbnails (the scroll bar must not eat the right one).
  Access::thumbnails(window).updateSceneItemsPos();
  settle();
  {
    const QImage list = thumbView->viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32);
    const QRgb background = list.pixel(0, list.height() / 2);
    int left = list.width(), right = list.width();
    for (int y = 0; y < list.height(); ++y) {
      int first = -1, last = -1;
      for (int x = 0; x < list.width(); ++x)
        if (list.pixel(x, y) != background) {
          if (first < 0)
            first = x;
          last = x;
        }
      if (first >= 0) {
        left = std::min(left, first);
        right = std::min(right, list.width() - 1 - last);
      }
    }
    std::cout << "dark margin left " << left << " px, right " << right << " px" << std::endl;
    require(std::abs(left - right) <= 3, "The thumbnails are not centered in the list");
  }
  if (!qEnvironmentVariable("STA_THUMB_SHOT").isEmpty())
    window.grab().save(qEnvironmentVariable("STA_THUMB_SHOT"));
  const QRect available = window.screen()->availableGeometry();
  window.resize(window.minimumSizeHint().width(), std::min(600, available.height() - 80));
  settle();
  if (available.width() >= window.frameGeometry().width() && available.height() >= window.frameGeometry().height()) {
    window.move(available.right() - window.frameGeometry().width() / 2, available.top() + 10);
    settle();
    Access::keepOnScreen(window);
    settle();
    std::cout << "screen " << available.width() << "x" << available.height() << ", frame after keepOnScreen x "
              << window.frameGeometry().x() << ".." << window.frameGeometry().right() << std::endl;
    require(available.contains(window.frameGeometry()), "A window sticking out of the screen was not moved in");
  } else
    std::cout << "screen " << available.width() << "x" << available.height()
              << " is smaller than the window; move-in part skipped" << std::endl;
  // Panel widths survive a restart (a new main window reading the same settings).
  window.resize(1100, 800);
  settle();
  window.resizeDocks({thumbnailsDockWidget, filterDockWidget}, {230, 300}, Qt::Horizontal);
  settle();
  const int thumbsSet = thumbnailsDockWidget->width(), filtersSet = filterDockWidget->width();
  Access::closeWithoutSaving(window);
  settle();
  {
    MainWindow again;
    again.show();
    again.resize(1100, 800);
    settle();
    again.openProject(path);
    waitUntil([&] { return Access::isProjectLoaded(again) && scenario::thumbnailsComplete(again); }, 30s,
              "the thumbnails after the restart");
    auto* againThumbnailsDock = child<QDockWidget>(again, "thumbnailsDockWidget");
    auto* againFilterDock = child<QDockWidget>(again, "filterDockWidget");
    // The window applies the saved widths again while the thumbnails load, and gives up after 8 seconds.
    waitUntil(
        [&] {
          return std::abs(againThumbnailsDock->width() - thumbsSet) <= 3
                 && std::abs(againFilterDock->width() - filtersSet) <= 3;
        },
        10s, "the saved panel widths to be restored");
    std::cout << "panels set to thumbnails " << thumbsSet << ", filters " << filtersSet << "; after restart "
              << againThumbnailsDock->width() << ", " << againFilterDock->width() << std::endl;
    require(std::abs(againThumbnailsDock->width() - thumbsSet) <= 3,
            "The thumbnail panel width was not kept across a restart");
    require(std::abs(againFilterDock->width() - filtersSet) <= 3,
            "The filter panel width was not kept across a restart");
    Access::closeWithoutSaving(again);
  }
  std::cout << "window check ok" << std::endl;
}

void HomeScreenChecks::insertOrder(const QString& path) {
  const QString dir = QFileInfo(path).absolutePath() + "/insert-files";
  QDir(dir).removeRecursively();
  QDir().mkpath(dir);
  auto make = [&](const QString& name) {
    QImage img(400, 600, QImage::Format_RGB32);
    img.fill(Qt::white);
    img.setDotsPerMeterX(11811);
    img.setDotsPerMeterY(11811);
    require(img.save(dir + "/" + name), "cannot write " + name.toStdString());
    return dir + "/" + name;
  };
  const QString f1 = make("ins-001.png"), f2 = make("ins-002.png"), f3 = make("ins-003.png"), f4 = make("ins-004.png");

  MainWindow window;
  window.resize(1000, 700);
  window.show();
  window.openProject(path);
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the project to open");
  auto names = [&](const PageSequence& seq) {
    QStringList out;
    for (const PageInfo& p : seq)
      out << QFileInfo(p.imageId().filePath()).completeBaseName();
    return out;
  };
  const PageSequence before = Access::session(window).pages()->toPageSequence(IMAGE_VIEW);
  require(before.numPages() > 8, "project too small");
  const ImageId target = before.pageAt(5).imageId();
  const QString targetName = QFileInfo(target.filePath()).completeBaseName();

  // Selected in reverse on purpose: the dialog's order is platform dependent.
  Access::insertFiles(window, BEFORE, target, {f2, f1});
  waitUntil([&] { return window.allPages().numPages() == before.numPages() + 2; }, 10s, "the first two inserted pages");
  Access::insertFiles(window, AFTER, target, {f4, f3});
  waitUntil([&] { return window.allPages().numPages() == before.numPages() + 4; }, 10s, "the last two inserted pages");

  const QStringList want{"ins-001", "ins-002", targetName, "ins-003", "ins-004"};
  for (const QStringList& got : {names(Access::session(window).pages()->toPageSequence(IMAGE_VIEW)),
                                 names(Access::thumbnails(window).toPageSequence())}) {
    require(got.size() == before.numPages() + 4, "four pages added");
    const QStringList around = got.mid(5, 5);
    std::cerr << "insert order: " << around.join(", ").toStdString() << std::endl;
    require(around == want, "insert order is " + around.join(", ").toStdString());
  }
  Access::closeWithoutSaving(window);
  settle();
  std::cerr << "insert order checks passed" << std::endl;
}

static bool anyLabelSays(const ProjectInfoDialog* dialog, const QString& text);

// What a label with markup shows.
static QString shownText(const QLabel* label) {
  QTextDocument document;
  document.setHtml(label->text());
  return document.toPlainText();
}

void HomeScreenChecks::projectInfo(const QString& path) {
  MainWindow window;
  window.resize(1200, 900);
  window.show();
  window.openProject(path);
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the project to open");
  waitForIdle(window, 60s, "the page being processed");
  auto* projectInfoAction = child<QAction>(window, "actionProjectInfo");
  require(projectInfoAction->isEnabled(), "Project info action missing or disabled");
  projectInfoAction->trigger();
  waitUntil(
      [&] {
        auto* shown = Access::projectInfoDialog(window);
        return shown && shown->isVisible();
      },
      10s, "the Project info window to open");
  auto* dialog = Access::projectInfoDialog(window);
  require(dialog && dialog->isVisible(), "Project info window did not open");
  waitUntil([&] { return dialog->diskMeasured(); }, 20s, "the folder sizes to be measured");
  require(dialog->diskMeasured(), "Folder sizes were not measured");
  const ProjectInfo first = dialog->info();
  std::cout << "pages " << first.pages << ", scans " << first.scanFiles << ", folders " << first.sourceFolders.size()
            << ", stages";
  for (int s : first.stageDone)
    std::cout << " " << s;
  std::cout << ", output current " << first.outputCurrent << ", exported " << first.outputExported
            << ", background pages " << first.backgroundPages << ", fill pages " << first.fillZonePages << ", size "
            << first.pageSizeMM.width() << "x" << first.pageSizeMM.height() << " mm, unsaved " << first.unsaved
            << ", begun " << first.created.toString(Qt::ISODate).toStdString()
            << (first.createdEstimated ? " (estimated)" : "") << std::endl;
  require(first.pages == 126 && first.scanFiles == 126, "Wrong page or scan count");
  require(first.sourceFolders.size() == 1 && first.missingScans.isEmpty(), "Wrong source folders or missing scans");
  require(first.stageDone[0] == 126, "Fix Orientation count wrong");
  require(first.modes.value(QStringLiteral("Color to grayscale")) == 126, "Output modes wrong");
  require(first.backgroundPages > 0 && !first.backgroundFiles.isEmpty(), "Background replacement not reported");
  require(first.created.isValid() && first.createdEstimated, "An older project should show an estimated begun date");
  // Nothing failed: no Needs attention section, no Exported row, and a status line that names what is open.
  {
    const auto* attention = dialog->findChild<QFrame*>("projectInfoAttention");
    require(attention && !attention->isVisibleTo(dialog), "Needs attention is shown for a project with nothing wrong");
    require(first.problems.empty() && first.keptFiles.isEmpty(), "A project with nothing wrong lists problems");
    require(!anyLabelSays(dialog, "Exported"), "The Exported row is still in the Project info window");
    require(!dialog->summaryText().contains("Exported") && !dialog->summaryText().contains("Needs attention"),
            "Copy all lists an Exported row or an empty Needs attention section");
    std::cerr << "status line: " << dialog->statusText().toStdString() << std::endl;
    require(!dialog->statusText().contains("failed"), "The status line says a page failed");
    require(dialog->statusText().contains("126 not up to date"),
            "The status line does not count the unprocessed pages");
    require(shownText(dialog->findChild<QLabel*>("stageCount6")).startsWith("0 / 126 · 126 not up to date"),
            "The Output row does not count the pages that are not up to date");
  }
  // The test project was not written by STA (its XML spacing differs), so a byte comparison sees a
  // change, exactly as the close prompt does. After one save, no change must show as none.
  require(Access::save(window, Access::session(window).projectFile()), "First save failed");
  waitUntil([&] { return !dialog->info().unsaved; }, 10s, "the Project info window to show the saved state");
  require(!dialog->info().unsaved, "Unsaved changes shown right after saving");
  require(!dialog->statusText().contains("Unsaved changes"), "The status line still says unsaved changes");
  if (!qEnvironmentVariable("STA_INFO_SHOT").isEmpty())
    dialog->grab().save(qEnvironmentVariable("STA_INFO_SHOT"));
  // Live: exclude a page from the page-size calculation; the window follows without Refresh.
  const PageId firstPage = Access::thumbnails(window).toPageSequence().pageAt(0).id();
  Access::session(window).stages()->pageLayoutFilter()->setUseForSize(
      firstPage, !Access::session(window).stages()->pageLayoutFilter()->useForSize(firstPage));
  Access::invalidateAllThumbnails(window);
  holdFor(1200ms, "the live Project Info update");
  const ProjectInfo second = dialog->info();
  std::cout << "after a change: size from " << second.sizeIncluded << "/" << second.sizeExcluded << ", unsaved "
            << second.unsaved << std::endl;
  require(second.sizeExcluded != first.sizeExcluded, "The window did not update after a change");
  require(second.unsaved, "A change did not show as unsaved");
  require(dialog->statusText().contains("Unsaved changes"), "The status line does not say unsaved changes");
  // Saving an older project does not add a begun date to its file.
  require(Access::save(window, Access::session(window).projectFile()), "Save failed");
  waitUntil([&] { return !dialog->info().unsaved; }, 10s, "the Project info window to show the saved state");
  {
    QFile f(path);
    f.open(QIODevice::ReadOnly);
    QDomDocument doc;
    doc.setContent(&f);
    require(!doc.documentElement().hasAttribute("created"),
            "An estimated begun date was written into the project file");
  }
  require(!dialog->info().unsaved, "Unsaved changes still shown after saving");
  // Copy all.
  const QString text = dialog->summaryText();
  require(text.contains(QFileInfo(path).completeBaseName()) && text.contains("Stage 6"), "Copy all text incomplete");
  {
    // Show in Explorer selects the project file. Before 1.0.39 the whole "/select,<path>" was
    // quoted for a path with spaces, and Explorer opened Documents instead.
    {
      // The Finder reveals a file with "open -R <path>"; the path is one argument, spaces and all.
      const QStringList reveal = explorer::finderRevealArguments("/Users/me/Big Book/x.ScanTailor");
      require(reveal.size() == 2 && reveal[0] == "-R" && reveal[1].endsWith("/Users/me/Big Book/x.ScanTailor"),
              "The Finder reveal arguments are not -R and the path");
    }
#ifdef Q_OS_WIN
    // Backslashes and a drive letter exist only there.
    require(explorer::selectArguments("D:/Scans/Magazines/Western/Big-Book Western v15 n04[1945-08]/x.ScanTailor")
                == "/select,\"D:\\Scans\\Magazines\\Western\\Big-Book Western v15 n04[1945-08]\\x.ScanTailor\"",
            "Explorer's /select arguments are not quoted as Explorer needs");
#endif
    QString program, arguments;
    explorer::setLaunchHookForChecks([&](const QString& p, const QString& a) {
      program = p;
      arguments = a;
    });
    QToolButton* show = nullptr;
    for (auto* b : dialog->findChildren<QToolButton*>()) {
      // "Show in Explorer" on Windows, "Show in Finder" on the Mac, "Show in File Manager" elsewhere.
      if (b->toolTip().startsWith("Show in ")) {
        show = b;
        break;
      }
    }
    require(show != nullptr, "Show in Explorer button missing");
    show->click();
    explorer::setLaunchHookForChecks(nullptr);
    std::cout << "Show in Explorer: " << program.toStdString() << " " << arguments.toStdString() << std::endl;
    require(explorer::isSelectLaunch(program, arguments, path), "Show in Explorer does not select the project file");
  }
  // Clear cache: editing caches go, thumbnails stay.
  const QString cache = Access::session(window).fileNames().outDir() + "/cache";
  QDir().mkpath(cache + "/fill-edit");
  QDir().mkpath(cache + "/thumbs");
  {
    QFile a(cache + "/fill-edit/probe.tif");
    a.open(QIODevice::WriteOnly);
    a.write("x");
    QFile b(cache + "/thumbs/probe.png");
    b.open(QIODevice::WriteOnly);
    b.write("x");
  }
  require(Access::clearEditingCache(window), "Clear cache refused");
  require(!QFileInfo::exists(cache + "/fill-edit/probe.tif") && QFileInfo::exists(cache + "/thumbs/probe.png"),
          "Clear cache removed the wrong files");
  // A recorded begun date survives a save and reopen, and a reopened project is not "changed".
  const QDateTime begun = QDateTime(QDate(2026, 11, 12), QTime(21, 14, 0)).toUTC();
  Access::session(window).setCreated(begun);
  require(Access::save(window, Access::session(window).projectFile()), "Second save failed");
  Access::closeWithoutSaving(window);
  settle();
  {
    MainWindow again;
    again.show();
    again.openProject(path);
    waitUntil([&] { return Access::isProjectLoaded(again); }, 10s, "the project to reopen");
    waitForIdle(again, 60s, "the page being processed");
    const ProjectInfo reopened = Access::projectInfo(again);
    std::cout << "reopened: begun " << reopened.created.toUTC().toString(Qt::ISODate).toStdString()
              << (reopened.createdEstimated ? " (estimated)" : "") << ", unsaved " << reopened.unsaved << std::endl;
    require(reopened.created.toUTC() == begun && !reopened.createdEstimated,
            "The begun date was not kept in the project file");
    require(!reopened.unsaved, "A reopened project with a begun date reported unsaved changes");
    // 1.0.90: a quick refresh reuses a known "unsaved" answer until the project is saved.
    require(!Access::projectInfo(again, false).unsaved, "Quick refresh of a saved project reported unsaved changes");
    // The quick refresh tells "saved again" by a newer file time: set the time back instead of waiting for the
    // clock to move on before the save below.
    {
      QFile projectFile(Access::session(again).projectFile());
      require(projectFile.open(QIODevice::ReadWrite), "Cannot open the project file to set its time");
      require(
          projectFile.setFileTime(QFileInfo(projectFile).lastModified().addSecs(-2), QFileDevice::FileModificationTime),
          "Cannot set the project file time back");
    }
    {
      const auto page = again.allPages().pageAt(0).id();
      auto settings = Access::session(again).stages()->outputFilter()->settings();
      auto params = settings->getParams(page);
      params.setOutputDpi(Dpi(params.outputDpi().horizontal() + 1, params.outputDpi().vertical() + 1));
      settings->setParams(page, params);
    }
    require(Access::projectInfo(again, false).unsaved, "Quick refresh missed a change");
    require(Access::projectInfo(again, false).unsaved && Access::projectInfo(again, true).unsaved,
            "Known unsaved answer was lost");
    require(Access::save(again, Access::session(again).projectFile()), "Save in quick-refresh test failed");
    require(!Access::projectInfo(again, false).unsaved, "Quick refresh kept unsaved after a save");
    std::cout << "quick unsaved refresh ok" << std::endl;
    Access::closeWithoutSaving(again);
  }
  std::cout << "project info check ok" << std::endl;
}

// A page task that is cancelled after it stored its output must still refresh the page's
// thumbnail (1.0.100). Its result is dropped, so the thumbnail kept its question mark while
// Project info, which asks the page itself, already counted the page as up to date.
void HomeScreenChecks::droppedTaskThumbnails(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  settle();
  if (auto* modal = QApplication::activeModalWidget())
    throw std::runtime_error("Blocked by modal dialog '" + modal->windowTitle().toStdString() + "'");
  auto idle = [&] { waitForIdle(window, 30s, "the page being processed"); };
  auto questionMarks = [&] {
    int count = 0;
    for (QGraphicsItem* item : child<QGraphicsView>(window, "thumbView")->scene()->items()) {
      if (dynamic_cast<IncompleteThumbnail*>(item))
        ++count;
    }
    return count;
  };
  auto expectAgreement = [&](const char* when) {
    const int marks = questionMarks();
    const int notCurrent = Access::comicExporter(window).countPagesNotCurrent();
    std::cout << when << ": " << marks << " question-mark thumbnails, " << notCurrent << " pages not up to date"
              << std::endl;
    if (marks != notCurrent)
      throw std::runtime_error(std::string(when) + ": the thumbnails and the page states disagree");
  };
  auto outputFiles = [&] {
    return int(QDir(Access::session(window).fileNames().outDir()).entryList({"*.tif"}, QDir::Files).size());
  };

  idle();
  Access::switchStage(window, 5);  // Margins first: Output needs the size of every page.
  idle();
  Access::startBatch(window);
  waitForBatchEnd(window, 60s, "the Margins batch");
  Access::switchStage(window, 6);
  idle();
  expectAgreement("Output opened");

  const PageId shown = Access::session(window).selectedPage().get(Access::currentView(window));
  std::vector<PageInfo> others;
  for (const PageInfo& page : window.allPages()) {
    if (page.id() != shown)
      others.push_back(page);
  }
  if (others.size() < 6)
    throw std::runtime_error("the test project needs more pages");
  const PageId left = others[0].id();
  const PageId next = others[1].id();
  const auto outputSettings = Access::session(window).stages()->outputFilter()->settings();
  if (outputSettings->getOutputParams(left))
    throw std::runtime_error("the page to leave is already processed");

  // Visit a page and let its task finish without handling events, so its result waits in the
  // queue. Then leave the page: that cancels the task, and the waiting result is dropped.
  Access::goToPage(window, left);
  QElapsedTimer timer;
  timer.start();
  while (!(outputSettings->getOutputParams(left)
           && QFileInfo::exists(Access::session(window).fileNames().filePathFor(left)))) {
    if (timer.elapsed() > 30000)
      throw std::runtime_error("the visited page was not processed");
    QThread::msleep(20);
  }
  QThread::msleep(500);
  Access::goToPage(window, next);
  idle();
  if (!outputSettings->getOutputParams(left))
    throw std::runtime_error("the cancelled task did not keep its output");
  expectAgreement("After leaving a page whose task had just written its output");

  // Stopping a batch cancels the tasks that are running; some still finish their output.
  const int filesBefore = outputFiles();
  Access::startBatch(window);
  waitUntil([&] { return outputFiles() > filesBefore || !Access::batchInProgress(window); }, 60s,
            "the first page of the Output batch");
  if (Access::batchInProgress(window))
    Access::stopBatch(window);
  int files = -1;
  QElapsedTimer quiet;
  quiet.start();
  timer.restart();
  while (quiet.elapsed() < 2000) {  // until no task writes any more
    if (timer.elapsed() > 60000)
      throw std::runtime_error("the stopped batch did not come to rest");
    holdFor(100ms, "no page is written for two seconds");
    if (outputFiles() != files) {
      files = outputFiles();
      quiet.restart();
    }
  }
  idle();
  std::cout << "the stopped batch left " << outputFiles() - filesBefore << " more pages written" << std::endl;
  expectAgreement("After stopping a batch");
  Access::closeWithoutSaving(window);
}

// Every page converts its paper to grayscale with a background image that is not there (required), or does not
// use a background image at all (not required: the cause is fixed). \p only limits a requirement to one page.
static void requireMissingPaperBackground(MainWindow& window,
                                          const QString& outDir,
                                          const bool required,
                                          const PageId& only = PageId()) {
  const auto settings = Access::session(window).stages()->outputFilter()->settings();
  for (const PageInfo& page : window.allPages()) {
    if (required && !only.isNull() && page.id() != only) {
      continue;
    }
    auto params = settings->getParams(page.id());
    auto color = params.colorParams();
    color.setColorMode(output::PAPER_GRAYSCALE);
    auto common = color.colorCommonOptions();
    auto restoration = common.paperRestoration();
    restoration.enabled = required;
    common.setPaperRestoration(restoration);
    auto texture = common.paperTexture();
    texture.enabled = required;
    texture.skip = !required;
    texture.first = outDir + "/missing-paper-background.png";
    common.setPaperTexture(texture);
    color.setColorCommonOptions(common);
    params.setColorParams(color);
    settings->setParams(page.id(), params);
    settings->setProjectBackgrounds(texture);
  }
}

// A page that fails keeps its error on screen and stops the batch at that page, even when the failure is
// reported by the Output stage and an older output file exists (audit F3). The failure here is a paper
// background that is required but gone.
void HomeScreenChecks::failedPageStopsBatch(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  settle();
  waitForIdle(window, 30s, "the first page");
  Access::switchStage(window, 5);  // Margins first: Output needs the size of every page.
  waitForIdle(window, 30s, "Margins");
  Access::startBatch(window);
  waitForBatchEnd(window, 60s, "the Margins batch");
  Access::switchStage(window, 6);
  waitForIdle(window, 30s, "Output");
  Access::startBatch(window);
  waitForBatchEnd(window, 120s, "the first Output batch");
  const auto settings = Access::session(window).stages()->outputFilter()->settings();
  const QString outDir = Access::session(window).fileNames().outDir();
  const int filesBefore = int(QDir(outDir).entryList({"*.tif"}, QDir::Files).size());
  require(filesBefore == int(window.allPages().numPages()), "the first Output batch did not write every page");

  requireMissingPaperBackground(window, outDir, true);
  // The batch stops at the first failed page: later pages that were running are dropped, not shown.
  int batchResults = 0;
  const auto counting = QObject::connect(&Access::scheduler(window), &PageJobScheduler::pageResult, &window,
                                         [&batchResults](const BackgroundTaskPtr& task, const FilterResultPtr&) {
                                           batchResults += task->type() == BackgroundTask::BATCH ? 1 : 0;
                                         });
  Access::startBatch(window);
  waitForBatchEnd(window, 120s, "the batch with a missing paper background");
  QObject::disconnect(counting);
  require(batchResults == 1,
          "the batch went on after a failed page: " + std::to_string(batchResults) + " pages reported");
  require(!Access::batchInProgress(window) && !Access::scheduler(window).batchRunning(),
          "the batch kept running after a failed page");
  bool errorShown = false;
  for (const QLabel* label : window.findChildren<QLabel*>()) {
    errorShown = errorShown || (label->isVisible() && label->text().contains("missing-paper-background"));
  }
  require(errorShown, "the error of the failed page is not on screen");
  require(int(QDir(outDir).entryList({"*.tif"}, QDir::Files).size()) == filesBefore, "an older output file was lost");

  // Project info: nothing to attend to once the cause is fixed and every page is processed. Then exactly one page
  // fails, is listed with its reason and fix, and the row is gone after the fix.
  const auto fixAndProcessAgain = [&] {
    requireMissingPaperBackground(window, outDir, false);
    Access::startBatch(window);
    waitForBatchEnd(window, 120s, "the batch after the paper background was no longer required");
  };
  fixAndProcessAgain();
  projectInfoAfterFix(window);
  requireMissingPaperBackground(window, outDir, true, window.allPages().pageAt(window.allPages().numPages() - 1).id());
  Access::startBatch(window);
  waitForBatchEnd(window, 120s, "the batch with one missing paper background");
  projectInfoListsFailedPage(window);
  fixAndProcessAgain();
  projectInfoAfterFix(window);
  Access::closeWithoutSaving(window);
}

static ProjectInfoDialog* openProjectInfo(MainWindow& window) {
  child<QAction>(window, "actionProjectInfo")->trigger();
  waitUntil(
      [&] {
        auto* shown = Access::projectInfoDialog(window);
        return shown && shown->isVisible();
      },
      10s, "the Project info window to open");
  auto* dialog = Access::projectInfoDialog(window);
  dialog->refreshAll();
  settle();  // rows that were replaced are deleted
  return dialog;
}

static RelinkingDialog* openedRelinkingDialog(MainWindow& window) {
  waitUntil(
      [&] {
        auto* dialog = window.findChild<RelinkingDialog*>();
        return dialog && dialog->isVisible();
      },
      10s, "the Relink window");
  return window.findChild<RelinkingDialog*>();
}

static bool anyLabelSays(const ProjectInfoDialog* dialog, const QString& text) {
  for (const QLabel* label : dialog->findChildren<QLabel*>()) {
    if (label->text().contains(text)) {
      return true;
    }
  }
  return false;
}

static int visibleProblemRows(const ProjectInfoDialog* dialog) {
  int rows = 0;
  for (const QWidget* row : dialog->findChildren<QWidget*>("problemRow")) {
    rows += row->isVisibleTo(dialog) ? 1 : 0;
  }
  return rows;
}

// After the first Output batch hit a missing paper background: the one page that failed is on the list.
void HomeScreenChecks::projectInfoListsFailedPage(MainWindow& window) {
  std::vector<PageId> order;
  for (const PageInfo& page : window.allPages()) {
    order.push_back(page.id());
  }
  const auto failed = Access::session(window).problems().sorted(order);
  require(failed.size() == 1, "expected one recorded failed page, got " + std::to_string(failed.size()));
  const PageProblem problem = failed.front();
  require(problem.failure.reason == PageFailureReason::PaperBackgroundMissing && problem.stage == 5
              && problem.failure.detail.contains("missing-paper-background.png"),
          "the failure is not recorded as a missing paper background at the Output stage");

  ProjectInfoDialog* dialog = openProjectInfo(window);
  std::cerr << "status line: " << dialog->statusText().toStdString() << std::endl;
  require(dialog->statusText().contains("1 page failed"), "the status line does not say that a page failed");
  const auto* attention = dialog->findChild<QFrame*>("projectInfoAttention");
  require(attention && attention->isVisibleTo(dialog), "the Needs attention section is not shown");
  require(visibleProblemRows(dialog) == 1, "the Needs attention section does not have exactly one failed page");
  const auto* title = dialog->findChild<QLabel*>("problemTitle");
  const auto* detail = dialog->findChild<QLabel*>("problemDetail");
  require(title && title->text().contains(QFileInfo(problem.page.imageId().filePath()).fileName())
              && title->text().contains("The paper background image is missing"),
          "the failed page row does not name the page and the reason");
  require(detail && detail->text().contains("Output") && detail->text().contains("missing-paper-background.png"),
          "the second line does not name the stage and the file");
  auto* fix = dialog->findChild<QPushButton*>("fix-page");
  require(fix && fix->text() == "Relink…", "the fix button of a missing paper background file is missing");
  const QString outputRow = shownText(dialog->findChild<QLabel*>("stageCount6"));
  std::cerr << "output row: " << outputRow.toStdString() << std::endl;
  require(outputRow.contains("· 1 failed"), "the Output row does not count the failed page");
  require(!anyLabelSays(dialog, "Exported"), "the Exported row is still there");
  if (!qEnvironmentVariable("STA_INFO_SHOT").isEmpty())
    dialog->grab().save(qEnvironmentVariable("STA_INFO_SHOT"));
  const QString copied = dialog->summaryText();
  require(copied.contains("Needs attention") && copied.contains(QFileInfo(problem.page.imageId().filePath()).fileName())
              && copied.contains("1 page failed") && !copied.contains("Exported"),
          "Copy all does not list the failed page");

  // The link selects the page and the stage where it failed, from anywhere.
  PageId elsewhere;
  for (const PageInfo& page : window.allPages()) {
    if (page.id() != problem.page) {
      elsewhere = page.id();
    }
  }
  Access::goToPage(window, elsewhere);
  Access::switchStage(window, 1);
  waitForIdle(window, 30s, "the page before the Project info link");
  require(Access::thumbnails(window).selectionLeader().id() == elsewhere && Access::currentStageIndex(window) == 0,
          "could not leave the failed page");
  emit dialog->findChild<QLabel*>("problemTitle")->linkActivated(QStringLiteral("p0"));
  waitForIdle(window, 30s, "the failed page");
  require(Access::thumbnails(window).selectionLeader().id() == problem.page, "the link did not select the failed page");
  require(Access::currentStageIndex(window) == 5, "the stage where the page failed is not shown");
  // The file is named but gone, so the button opens the Relink window (a background that is not set would open
  // the page instead).
  fix->click();
  openedRelinkingDialog(window)->reject();
  settle();
  std::cout << "Project info lists the failed page, the link opens it and the button offers Relink" << std::endl;
}

// After the cause is fixed and every page was processed again: nothing is left to attend to.
void HomeScreenChecks::projectInfoAfterFix(MainWindow& window) {
  require(Access::session(window).problems().empty(), "a good result did not clear the failed page");
  // The parameter changes of the check are unsaved changes, which the status line names first.
  require(Access::save(window, Access::session(window).projectFile()), "saving the project failed");
  ProjectInfoDialog* dialog = openProjectInfo(window);
  std::cerr << "status line after the fix: " << dialog->statusText().toStdString() << std::endl;
  require(!dialog->statusText().contains("failed"), "the status line still says that a page failed");
  require(dialog->statusText() == "All 6 pages up to date", "the status line does not say that all pages are done");
  const auto* attention = dialog->findChild<QFrame*>("projectInfoAttention");
  require(attention && !attention->isVisibleTo(dialog), "the Needs attention section is still shown");
  require(visibleProblemRows(dialog) == 0, "a failed page row is still shown");
  require(!shownText(dialog->findChild<QLabel*>("stageCount6")).contains("failed"),
          "the Output row still counts a failed page");
  require(shownText(dialog->findChild<QLabel*>("stageCount6")) == "6 / 6", "the Output row does not show 6 / 6");
  require(!anyLabelSays(dialog, "Exported"), "the Exported row is back");
  require(!dialog->summaryText().contains("Needs attention"), "Copy all lists a section that is not shown");
  std::cout << "Project info shows nothing to attend to after the fix" << std::endl;
}

// Closing a project empties the Preview render queue and stops the render in progress, and a queued page
// that has left the project does not hold back the pages behind it (audit F6).
void HomeScreenChecks::previewQueueOnProjectSwitch(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  settle();
  waitForIdle(window, 30s, "the first page");
  const auto pages = window.allPages();
  require(pages.numPages() >= 3, "the test project needs more pages");
  const PageId gone(ImageId(path + ".not-in-the-project.tif"));
  const PageId first = pages.pageAt(0).id();
  const PageId second = pages.pageAt(1).id();
  auto& scheduler = Access::scheduler(window);
  using Single = PageJobScheduler::SingleJob;

  Access::setPreviewPending(window, {gone, first, second});
  Access::startPreviewRender(window);
  require(scheduler.singleRunning(Single::PreviewRender) && scheduler.singlePage(Single::PreviewRender) == first,
          "a queued page that left the project blocked the next one");
  require(Access::previewPending(window) == std::vector<PageId>{second}, "the queue lost or kept a wrong page");

  Access::closeWithoutSaving(window);
  require(Access::previewPending(window).empty(), "the Preview queue survived the project switch");
  require(!scheduler.singleRunning(Single::PreviewRender), "a Preview render of the old project kept running");
  waitForIdle(window, 30s, "the closed project");
  require(!scheduler.singleRunning(Single::PreviewRender) && Access::previewPending(window).empty(),
          "a Preview render started for the old project");
}

// The files of the relink check: a paper background, two covers and the comic folder, all under one folder.
struct MovableFiles {
  QString folder;
  QString background;
  QString frontCover;
  QString backCover;
  QString comicFolder;
};

static MovableFiles movableFilesIn(const QString& folder) {
  return {folder, folder + "/paper/cream.png", folder + "/covers/front.jpg", folder + "/covers/back.jpg",
          folder + "/comics"};
}

static void writePicture(const QString& path, const char* format) {
  QDir().mkpath(QFileInfo(path).path());
  QImage picture(40, 40, QImage::Format_RGB32);
  picture.fill(Qt::lightGray);
  require(picture.save(path, format), "cannot write " + path.toStdString());
}

// Every page converts its paper to grayscale on this background, so Project info counts it as in use.
static void useProjectBackground(MainWindow& window, const QString& backgroundPath) {
  const auto settings = Access::session(window).stages()->outputFilter()->settings();
  output::PaperTextureOptions texture;
  texture.enabled = true;
  texture.first = backgroundPath;
  for (const PageInfo& page : window.allPages()) {
    auto params = settings->getParams(page.id());
    auto color = params.colorParams();
    color.setColorMode(output::PAPER_GRAYSCALE);
    auto common = color.colorCommonOptions();
    auto restoration = common.paperRestoration();
    restoration.enabled = true;
    common.setPaperRestoration(restoration);
    common.setPaperTexture(texture);
    color.setColorCommonOptions(common);
    params.setColorParams(color);
    settings->setParams(page.id(), params);
  }
  settings->setProjectBackgrounds(texture);
}

static void useComicFiles(MainWindow& window, const MovableFiles& files) {
  comic::Settings comicSettings;
  comicSettings.covers[comic::FC] = files.frontCover;
  comicSettings.covers[comic::BC] = files.backCover;
  comicSettings.folder = files.comicFolder;
  Access::session(window).setComicBook(comicSettings);
}

static QStringList relinkRows(RelinkingDialog& dialog) {
  QStringList rows;
  const auto* model = child<QListView>(dialog, "listView")->model();
  for (int row = 0; row < model->rowCount(); ++row) {
    rows << model->index(row, 0).data().toString();
  }
  return rows;
}

// True when exactly one row names \p path and starts with \p status ("Missing" or "Found").
static bool relinkRowSays(RelinkingDialog& dialog, const QString& path, const QString& status) {
  const QString shown = QDir::toNativeSeparators(path);
  int named = 0;
  int matching = 0;
  for (const QString& row : relinkRows(dialog)) {
    named += row.endsWith(shown) ? 1 : 0;
    matching += row.endsWith(shown) && row.startsWith(status) ? 1 : 0;
  }
  return named == 1 && matching == 1;
}

static bool allRelinkRowsSay(RelinkingDialog& dialog, const MovableFiles& files, const QString& status) {
  for (const QString& path : {files.background, files.frontCover, files.backCover, files.comicFolder}) {
    if (!relinkRowSays(dialog, path, status)) {
      return false;
    }
  }
  return true;
}

// A background and covers that moved: Project info offers Relink, the Relink window lists them as missing, one
// folder click finds them, and afterwards the settings point to the new place and nothing is reported missing.
void HomeScreenChecks::relinkBackgroundsAndCovers(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  settle();
  waitForIdle(window, 30s, "the project");
  QTemporaryDir root;
  require(root.isValid(), "cannot make the temporary folder");
  const QString base = QDir::cleanPath(root.path());
  const MovableFiles before = movableFilesIn(base + "/before");
  const MovableFiles after = movableFilesIn(base + "/after");
  writePicture(before.background, "PNG");
  writePicture(before.frontCover, "JPG");
  writePicture(before.backCover, "JPG");
  QDir().mkpath(before.comicFolder);
  useProjectBackground(window, before.background);
  useComicFiles(window, before);
  require(QDir().rename(before.folder, after.folder), "cannot move the files");

  ProjectInfoDialog* info = openProjectInfo(window);
  require(anyLabelSays(info, "Background image missing") && anyLabelSays(info, "cream.png"),
          "Project info does not report the moved background");
  require(info->findChild<QPushButton*>("fix-relink-project"), "the missing background warning has no Relink button");

  // A page that failed on the background: the file is named but gone, so Relink comes first.
  const PageId failedPage = window.allPages().pageAt(0).id();
  const PageFailure failure{PageFailureReason::PaperBackgroundMissing, QDir::toNativeSeparators(before.background)};
  Access::session(window).problems().record(failedPage, 5, failure, QDateTime::currentDateTime());
  info = openProjectInfo(window);
  auto* fix = info->findChild<QPushButton*>("fix-page");
  require(fix && fix->text() == "Relink…", "a missing background file does not offer Relink on the failed page");
  fix->click();

  auto* dialog = openedRelinkingDialog(window);
  waitUntil([&] { return allRelinkRowsSay(*dialog, before, "Missing"); }, 10s,
            "the Relink window to list the moved files as missing");
  RelinkAccess::relinkFolder(*dialog, before.folder, after.folder);
  waitUntil([&] { return allRelinkRowsSay(*dialog, after, "Found"); }, 10s, "the Relink window to find the new place");
  dialog->accept();
  settle();

  const auto settings = Access::session(window).stages()->outputFilter()->settings();
  require(settings->backgroundFiles() == QStringList{after.background}, "the background did not move");
  // The relinker also normalizes the scan paths, so the page is looked up again.
  require(settings->texturePath(window.allPages().pageAt(0).id()) == after.background,
          "the page does not use the moved background");
  const comic::Settings& comicSettings = Access::session(window).comicBook();
  require(comicSettings.covers[comic::FC] == after.frontCover && comicSettings.covers[comic::BC] == after.backCover
              && comicSettings.folder == after.comicFolder,
          "the covers or the comic folder did not move");
  require(Access::session(window).problems().empty(), "the failed page is still listed after the relink");
  info = openProjectInfo(window);
  require(!anyLabelSays(info, "Background image missing") && !anyLabelSays(info, "paper background image is missing"),
          "Project info still reports the background as missing");
  require(!info->findChild<QPushButton*>("fix-relink-project") && !info->findChild<QPushButton*>("fix-page"),
          "Project info still offers a fix");
  std::cout << "relink backgrounds and covers checks passed" << std::endl;
  Access::closeWithoutSaving(window);
}

// Runs \p open, which shows one of STA's own file choosers modally, and requires that chooser to use the plain
// icons. Closes it right away.
static void requirePlainIconChooser(const std::function<void()>& open, const std::string& name, bool foldersOnly) {
  bool seen = false;
  bool own = false;
  bool plain = false;
  bool dirsOnly = false;
  QTimer::singleShot(200, [&] {
    auto* chooser = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
    if (!chooser) {
      return;
    }
    seen = true;
    own = chooser->testOption(QFileDialog::DontUseNativeDialog);
    plain = chooser->iconProvider() == file_chooser::plainIcons();
    dirsOnly = chooser->testOption(QFileDialog::ShowDirsOnly);
    chooser->reject();
  });
  open();
  settle();
  require(seen, "the " + name + " chooser did not open");
  require(own, "the " + name + " chooser is not STA's own");
  require(plain, "the " + name + " chooser asks Windows for file icons");
  require(dirsOnly == foldersOnly,
          foldersOnly ? "the " + name + " chooser shows files" : "the " + name + " chooser hides files");
}

// STA's own file choosers never ask Windows for file icons. Those come from Explorer add-ons that load into
// STA, and one (SageThumbs) deadlocked while loading and froze the Relink folder chooser for good.
void HomeScreenChecks::fileChooserIcons(MainWindow& window, const QString& path) {
  const file_chooser::PlainIconProvider* icons = file_chooser::plainIcons();
  const qint64 fileKey = icons->icon(QAbstractFileIconProvider::File).cacheKey();
  const qint64 folderKey = icons->icon(QAbstractFileIconProvider::Folder).cacheKey();
  require(fileKey != folderKey, "files and folders get the same plain icon");
  require(icons->icon(QFileInfo(path)).cacheKey() == fileKey, "a file does not get the plain file icon");
  require(icons->icon(QFileInfo(QFileInfo(path).path())).cacheKey() == folderKey,
          "a folder does not get the plain folder icon");
  require(icons->icon(QDir::drives().front()).cacheKey() == folderKey, "a drive does not get the plain folder icon");

  window.show();
  window.openProject(path);
  settle();
  waitForIdle(window, 30s, "the project");
  requirePlainIconChooser([&] { Access::showInsertFileDialog(window); }, "Files to insert", false);

  RelinkingDialog relink(path);
  relink.pathCollector()(RelinkablePath(QFileInfo(path).path() + "/gone/missing.png", RelinkablePath::File));
  relink.show();
  waitUntil([&] { return RelinkAccess::missingCount(relink) != 0; }, 5s, "the Relinking dialog to find the file");
  auto* listView = child<QListView>(relink, "listView");
  listView->setCurrentIndex(listView->model()->index(0, 0));
  settle();
  requirePlainIconChooser([&] { child<QPushButton>(relink, "relinkFolderButton")->click(); }, "Relink folder", true);
  requirePlainIconChooser([&] { child<QPushButton>(relink, "relinkFileButton")->click(); }, "Relink file", false);
  relink.reject();
  std::cout << "file chooser icon checks passed" << std::endl;
  Access::closeWithoutSaving(window);
}

// The row of \p dialog whose text ends with \p path (native separators), or an empty string.
static QString relinkRowEndingWith(RelinkingDialog& dialog, const QString& path) {
  QAbstractItemModel* rows = child<QListView>(dialog, "listView")->model();
  for (int row = 0; row < rows->rowCount(); ++row) {
    const QString text = rows->index(row, 0).data().toString();
    if (text.endsWith(QDir::toNativeSeparators(path))) {
      return text;
    }
  }
  return QString();
}

// Relink folder in a moved project, the way people did it (1.0.118): the folder chooser lists folders only, and
// Choose with nothing picked takes the folder that is open. The output folder that did not move along is not
// "missing": inside a folder that exists it shows as "Will be created", and relinking creates it.
void HomeScreenChecks::relinkOutputFolder(const QString& dir) {
  const QString root = QDir::cleanPath(dir);
  QDir().mkpath(root + "/moved");
  QFile(root + "/moved/page.png").open(QIODevice::WriteOnly);
  RelinkingDialog relink(root + "/x.ScanTailor");
  relink.pathCollector()(RelinkablePath(root + "/gone/page.png", RelinkablePath::File));
  relink.addOutputFolder(root + "/gone/out");
  relink.show();
  waitUntil([&] { return RelinkAccess::missingCount(relink) == 2; }, 5s, "the scan and the output folder missing");

  auto* listView = child<QListView>(relink, "listView");
  for (int row = 0; row < listView->model()->rowCount(); ++row) {
    if (listView->model()->index(row, 0).data().toString().endsWith("page.png")) {
      listView->setCurrentIndex(listView->model()->index(row, 0));
    }
  }
  settle();
  bool chooseEnabled = false;
  QTimer::singleShot(200, [&] {
    auto* chooser = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
    if (!chooser) {
      return;
    }
    chooser->setDirectory(root + "/moved");
    settle();
    QPushButton* choose = child<QDialogButtonBox>(*chooser, "buttonBox")->button(QDialogButtonBox::Open);
    chooseEnabled = choose->isEnabled();
    if (chooseEnabled) {
      choose->click();
    } else {
      chooser->reject();
    }
  });
  child<QPushButton>(relink, "relinkFolderButton")->click();
  settle();
  require(chooseEnabled, "Choose is disabled inside the folder");
  waitUntil([&] { return RelinkAccess::missingCount(relink) == 0; }, 5s, "nothing missing after the relink");
  require(relinkRowEndingWith(relink, root + "/moved/page.png").startsWith("Found"), "the scan is not found");
  const QString outRow = relinkRowEndingWith(relink, root + "/moved/out");
  std::cout << "output folder row: " << outRow.toStdString() << std::endl;
  require(outRow.startsWith("Will be created"), "the moved output folder does not say it will be created");
  require(child<QLabel>(relink, "relinkSummary")->text().startsWith("All files were found."),
          "the summary still reports something missing");
  relink.reject();
  std::cout << "relink output folder checks passed" << std::endl;
}

// Where \p widget is, in \p window's coordinates.
static QRect rectIn(QWidget& window, QWidget& widget) {
  return QRect(widget.mapTo(&window, QPoint()), widget.size());
}

// On a laptop screen (1280 wide, from the screen file CTest gives this check) a maximized window must stay on the
// screen when a project opens, with the thumbnail panel in view. Panel widths remembered from a big monitor
// take at most two thirds of the window. Before 1.0.117 the window grew past the screen's edge.
void HomeScreenChecks::laptopPanels(MainWindow& window, const QString& path) {
  using side_panels::fitToWindow;
  const side_panels::Widths kept = fitToWindow({300, 200}, 1280);
  require(kept.filters == 300 && kept.thumbnails == 200, "widths that fit are changed");
  const side_panels::Widths shrunk = fitToWindow({450, 700}, 1280);
  require(shrunk.filters + shrunk.thumbnails <= 853 && shrunk.filters * 700 / 450 >= shrunk.thumbnails - 2,
          "widths that do not fit are not shrunk in proportion");
  const side_panels::Widths none = fitToWindow({0, 0}, 1280);
  require(none.filters == 0 && none.thumbnails == 0, "no remembered widths become widths");
  const QRect screen = window.screen()->availableGeometry();
  std::cout << "screen " << screen.width() << " x " << screen.height() << std::endl;
  require(screen.width() == 1280, "the check does not run on its 1280-pixel laptop screen");
  ApplicationSettings& settings = ApplicationSettings::getInstance();
  settings.setFiltersPanelWidth(450);
  settings.setThumbnailsPanelWidth(700);
  window.showMaximized();
  settle();
  window.openProject(path);
  settle();
  waitForIdle(window, 30s, "the project");
  // Remembered widths are applied again for a few seconds while the thumbnails load.
  QElapsedTimer clock;
  clock.start();
  while (clock.elapsed() < 1500) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
  }
  const QRect frame = window.frameGeometry();
  const QRect thumbnails = rectIn(window, *child<QDockWidget>(window, "thumbnailsDockWidget"));
  const QRect page = rectIn(window, *window.centralWidget());
  std::cout << "window " << frame.width() << ", thumbnails " << thumbnails.left() << ".." << thumbnails.right()
            << ", page " << page.width() << std::endl;
  require(frame.width() <= screen.width(), "the maximized window grew wider than the screen");
  require(thumbnails.right() < window.width(), "the thumbnail panel is cut off at the window's right edge");
  const int panels = thumbnails.width() + child<QDockWidget>(window, "filterDockWidget")->width();
  require(panels * 3 <= window.width() * 2 + 6, "the remembered panel widths take more than two thirds of the window");
  std::cout << "laptop panel checks passed" << std::endl;
  Access::closeWithoutSaving(window);
}

static int droppedTask(const QStringList&) {
  return scenario::runGuarded([] {
    const QString path = writeSyntheticProject(scenario::scratchFolder(), 12);
    MainWindow window;
    HomeScreenChecks::droppedTaskThumbnails(window, path);
    std::cout << "Dropped-task thumbnail checks passed" << std::endl;
  });
}

static int failedPage(const QStringList&) {
  return scenario::runGuarded([] {
    // STA_SCHEME=light gives the STA_INFO_SHOT screenshot in the light scheme; it is chosen before the window exists.
    if (qEnvironmentVariable("STA_SCHEME") == "light")
      ColorSchemeManager::instance().setColorScheme(LightColorScheme());
    const QString path = writeSyntheticProject(scenario::scratchFolder(), 6);
    MainWindow window;
    HomeScreenChecks::failedPageStopsBatch(window, path);
    std::cout << "Failed-page batch checks passed" << std::endl;
  });
}

static int previewQueue(const QStringList&) {
  return scenario::runGuarded([] {
    const QString path = writeSyntheticProject(scenario::scratchFolder(), 4);
    MainWindow window;
    HomeScreenChecks::previewQueueOnProjectSwitch(window, path);
    std::cout << "Preview queue checks passed" << std::endl;
  });
}

void scenario::registerProjectModes(std::vector<ScenarioMode>& modes) {
  modes.push_back({"--dropped-task", 0, 0, "", droppedTask});
  modes.push_back({"--failed-page", 0, 0, "", failedPage});
  modes.push_back({"--preview-queue", 0, 0, "", previewQueue});
  modes.push_back(pathMode("--shutdown-project", &HomeScreenChecks::shutdown));
  modes.push_back(pathMode("--window-project", &HomeScreenChecks::windowProject));
  modes.push_back(pathMode("--relink-output-folder", &HomeScreenChecks::relinkOutputFolder, "<folder>"));
  modes.push_back(pathMode("--project-info-project", &HomeScreenChecks::projectInfo));
  modes.push_back(windowMode("--relink-extras-project", &HomeScreenChecks::relinkBackgroundsAndCovers));
  modes.push_back(windowMode("--file-chooser-icons-project", &HomeScreenChecks::fileChooserIcons));
  modes.push_back(windowMode("--laptop-panels-project", &HomeScreenChecks::laptopPanels));
  modes.push_back(pathMode("--insert-order-project", &HomeScreenChecks::insertOrder));
}
