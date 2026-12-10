#include <QDoubleSpinBox>
#include <QStyleOptionSpinBox>
#include <QWheelEvent>
#include <QCheckBox>
#include <QMenu>
#include <QDialogButtonBox>
#include "filters/deskew/Params.h"
#include "filters/deskew/Filter.h"
#include "filters/select_content/ImageView.h"
#include "filters/select_content/ContentBoxFinder.h"
#include "FilterData.h"
#include "NullTaskStatus.h"
#include "DebugImages.h"
#include "AutoRemovingFile.h"
#include <QRegularExpression>
#include <GrayImage.h>
#include <BinaryImage.h>
#include "filters/deskew/ObliqueFinder.h"
#include <SkewFinder.h>
#include <BinaryThreshold.h>
#include <Transform.h>
#include "filters/deskew/FrameMath.h"
#include "filters/deskew/ImageView.h"
#include <QKeyEvent>
#include <QMouseEvent>
#include "TiffWriter.h"
#include "ProjectFilesDialog.h"
#include "RelinkingDialog.h"
#include "ProjectCreationContext.h"
#include "PdfImport.h"
#include "PdfImportDialog.h"
#include <QPdfWriter>
#include <QtPdf/QPdfDocument>
#include <QtPdf/QPdfDocumentRenderOptions>
#include <QPageSize>
#include <QDataStream>
#include <QListView>
#include <QPushButton>
#include "SettingsDialog.h"
#include "ApplicationSettings.h"
#include <QLineEdit>
#include <QTabWidget>
#include "ProcessingIndicationWidget.h"
#include <QStackedLayout>
#include <QPointer>
#include <QMap>
#include <QJsonArray>
#include "CompositeCacheDrivenTask.h"
#include "filters/output/CacheDrivenTask.h"
#include "filters/output/FillZoneComparator.h"
#include "filters/output/OutputParams.h"
#include "filters/output/LevelPresetOptions.h"
#include "filters/output/LevelPresetsWidget.h"
#include "filters/output/OutputApplyScope.h"
#include "filters/output/ColorParams.h"
#include "ImageLoader.h"
#include "RecentProjects.h"
#include <QScreen>
#include <QSettings>
#include "ThumbnailPixmapCache.h"
#include <QJsonDocument>
#include <QJsonObject>
#include "ThumbnailSequence.h"
#include <QScrollBar>
#include <QGraphicsView>
#include <QDomDocument>
#include "ProjectReader.h"
#include "ThumbnailDragDrop.h"
#include "ProjectWriter.h"
#include "ProcessingTaskQueue.h"
#include "StageSequence.h"
#include "XmlUnmarshaller.h"
#include "version.h"
#include "ProjectPages.h"
#include "filters/output/Settings.h"
#include "filters/output/FillColorProperty.h"
#include "filters/output/FillZoneEditor.h"
#include "SerializableSpline.h"
#include <QElapsedTimer>
#include "BasicImageView.h"
#include <QAction>
// SPDX-License-Identifier: GPL-3.0-or-later
#include "MainWindow.h"
#include "NewOpenProjectPanel.h"
#include "Application.h"
#include "ColorSchemeManager.h"
#include "DarkColorScheme.h"
#include "LightColorScheme.h"
#include "Accent.h"
#include "StageListView.h"
#include <QHeaderView>
#include <QStyleOptionButton>
#include "IconProvider.h"
#include "StyledIconPack.h"
#include <QTemporaryDir>
#include <QSettings>
#include <QLabel>
#include <QSpinBox>
#include <QWheelEvent>
#include "UnitsProvider.h"
#include <QLocale>
#include <QRadioButton>
#include <QComboBox>
#include <QTranslator>
#include <set>
#include <map>
#include <QMenuBar>
#include "filters/output/IsolatedSpot.h"
#include <QScrollArea>
#include <QToolTip>
#include <QHelpEvent>
#include <QStatusBar>
#include <QTabBar>
#include <QAbstractSlider>
#include <QGroupBox>
#include "FixDpiDialog.h"
#include "DefaultParamsDialog.h"
#include <QInputDialog>
#include <QWheelEvent>
#include "PagePreviewWindow.h"
#include "FilterOptionsWidget.h"
#include "CollapsibleGroupBox.h"
#include "filters/output/OutputSectionHeader.h"
#include <QFontDatabase>
#include <QFile>
#include <QDir>
#include <QTest>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QProcess>
#include <QTextStream>
#include <QStackedWidget>
#include <QToolButton>
#include <cstring>
#include <QImageReader>
#include <QImageWriter>
#include <QPainter>
#include "ComicBook.h"
#include "ComicBookDialog.h"
#include "ShowInExplorer.h"
#include <QMimeData>
#include <QMessageBox>
#include <iostream>
#ifdef Q_OS_WIN
#include <windows.h>
#include <csignal>
#include <crtdbg.h>
#include <dbghelp.h>
#endif
class HomeScreenChecks {
 public:
  static void sortedEndpoints(MainWindow& window, const QString& path) {
    window.show();
    window.activateWindow();
    window.openProject(path);
    window.switchFilter4();
    auto wait = [&] {
      QElapsedTimer timer;
      timer.start();
      do {
        QTest::qWait(10);
      } while (!window.m_interactiveQueue->allProcessed() && timer.elapsed() < 15000);
      if (!window.m_interactiveQueue->allProcessed()) {
        throw std::runtime_error("Sorted endpoint did not finish processing");
      }
    };
    wait();
    auto pageName = [](const PageInfo& page) {
      return QFileInfo(page.imageId().filePath()).completeBaseName().toStdString();
    };
    for (int order : {1, 2}) {
      window.sortOptions->setCurrentIndex(order);
      wait();
      for (bool thumbnailFocus : {false, true}) {
        window.goToPage(window.m_thumbSequence->toPageSequence().pageAt(10).id());
        wait();
        window.focusButton->setChecked(false);
        auto* view = window.findChild<ImageViewBase*>();
        if (!view) {
          throw std::runtime_error("Sorted endpoint test could not find the page view");
        }
        auto* focus = thumbnailFocus ? window.thumbView->viewport() : view->viewport();
        focus->setFocus();
        const auto expected = window.m_thumbSequence->lastPage();
        QTest::keyClick(focus, Qt::Key_End);
        const auto immediate = window.m_thumbSequence->selectionLeader();
        wait();
        const auto actual = window.m_thumbSequence->selectionLeader();
        const auto finalEnd = window.m_thumbSequence->lastPage();
        const auto rect = window.thumbView->viewportTransform().mapRect(window.m_thumbSequence->selectionLeaderSceneRect());
        const bool visible = window.thumbView->viewport()->rect().contains(rect.center().toPoint());
        std::cout << order << ' ' << thumbnailFocus << " expected " << pageName(expected)
                  << " immediate " << pageName(immediate) << " actual " << pageName(actual)
                  << " final end " << pageName(finalEnd) << " visible " << visible << std::endl;
        if (immediate.id() != expected.id() || actual.id() != expected.id() || !visible
            || window.focusButton->isChecked()) {
          throw std::runtime_error("End lost the selected thumbnail after sorting");
        }
      }
    }
    window.closeProjectWithoutSaving();
  }

  static void autoContent(MainWindow& window, const QString& path, const QStringList& names) {
    auto require = [](bool ok, const char* message) {
      if (!ok) {
        throw std::runtime_error(message);
      }
    };
    auto wait = [&](auto ready) {
      QElapsedTimer timer;
      timer.start();
      while (!ready() && timer.elapsed() < 15000) {
        QTest::qWait(10);
      }
      require(ready(), "Select Content did not finish");
    };
    auto childByAttribute = [](const QDomElement& parent, const QString& tag,
                               const QString& key, const QString& value) {
      for (auto child = parent.firstChildElement(tag); !child.isNull(); child = child.nextSiblingElement(tag)) {
        if (child.attribute(key) == value) {
          return child;
        }
      }
      return QDomElement();
    };

    window.show();
    window.openProject(path);
    window.switchFilter4();
    require(window.windowTitle().contains("ScanTailor Alternative " VERSION), "Unexpected window title");
    window.showAboutDialog();
    auto* about = window.findChild<QDialog*>("AboutDialog");
    require(about && about->windowTitle() == "ScanTailor Alternative", "Unexpected About title");
    auto* lead = about->findChild<QLabel*>("alternativeLeadName");
    auto* role = about->findChild<QLabel*>("alternativeLeadTitle");
    auto* version = about->findChild<QLabel*>("version");
    require(lead && lead->text() == "SAS" && role && role->text() == "Lead Developer of Alternative version",
            "Alternative author credit is missing");
    require(version && version->text() == "version " VERSION, "Unexpected About version");
    about->close();

    QTemporaryDir snapshots;
    require(snapshots.isValid(), "Cannot create an Auto Content test snapshot");
    const auto snapshot = snapshots.filePath("auto.ScanTailor");
    const auto pages = window.allPages();
    for (const auto& name : names) {
      PageInfo page;
      for (const auto& item : pages) {
        if (QFileInfo(item.imageId().filePath()).completeBaseName() == name) {
          page = item;
          break;
        }
      }
      require(!page.isNull(), "Auto Content fixture page not found");
      window.goToPage(page.id());
      auto* button = window.findChild<QPushButton*>("contentDetectAutoBtn");
      require(button, "Content Box Auto button is missing");
      wait([&] { return button->isEnabled() && window.m_interactiveQueue->allProcessed(); });
      require(!window.findChild<QObject*>("contentDetectorComparison"), "Comparison controls are still present");
      auto* pageOptions = window.findChild<QGroupBox*>("pageDetectOptions");
      auto* contentGroup = window.findChild<QGroupBox*>("contentBoxGroup");
      require(pageOptions && contentGroup, "Select Content groups are missing");
      const bool pageOptionsHidden = pageOptions->isHidden();
      const QRect contentGroupGeometry = contentGroup->geometry();
      button->click();
      QCoreApplication::sendPostedEvents(&window, QEvent::MetaCall);
      require(pageOptions->isHidden() == pageOptionsHidden && contentGroup->geometry() == contentGroupGeometry,
              "Content Box Auto moved the sidebar controls during refresh");
      wait([&] { return button->isEnabled() && window.m_interactiveQueue->allProcessed(); });
      require(pageOptions->isHidden() == pageOptionsHidden && contentGroup->geometry() == contentGroupGeometry,
              "Content Box Auto moved the sidebar controls after refresh");
      require(window.saveProjectWithFeedback(snapshot), "Cannot save the detected content box");

      QFile file(snapshot);
      QDomDocument doc;
      require(file.open(QIODevice::ReadOnly) && doc.setContent(&file), "Cannot read Auto Content snapshot");
      const auto root = doc.documentElement();
      const auto fileId = childByAttribute(root.firstChildElement("files"), "file", "name",
                                           QFileInfo(page.imageId().filePath()).fileName()).attribute("id");
      const auto imageId = childByAttribute(root.firstChildElement("images"), "image", "fileId", fileId).attribute("id");
      const auto pageId = childByAttribute(root.firstChildElement("pages"), "page", "imageId", imageId).attribute("id");
      const auto filter = root.firstChildElement("filters").firstChildElement("select-content");
      const auto params = childByAttribute(filter, "page", "id", pageId).firstChildElement("params");
      const auto box = XmlUnmarshaller::rectF(params.firstChildElement("content-rect"));
      require(params.attribute("contentDetectionMode") == "auto" && box.isValid(), "Auto Content did not save a box");
      std::cout << name.toStdString() << " Auto " << box.x() << ' ' << box.y() << ' '
                << box.width() << ' ' << box.height() << std::endl;
    }
    window.closeProjectWithoutSaving();
  }

  static void projectDrops(MainWindow& window,const QString& path) {
    std::cerr<<"project drop checks"<<std::endl;
    auto require=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
    auto bytes=[](const QString& name){QFile file(name);if(!file.open(QIODevice::ReadOnly))throw std::runtime_error("Drop fixture unreadable");return file.readAll();};
    {QTemporaryDir comparison;const auto a=comparison.filePath("a"),b=comparison.filePath("b");
      for(const auto& name:{a,b}){QFile file(name);require(file.open(QIODevice::WriteOnly),"Comparison fixture failed");file.write("equal");}
      require(window.compareFiles(a,b),"Equal files compare unequal");
      {QFile file(b);require(file.open(QIODevice::WriteOnly),"Comparison fixture update failed");file.write("other");}
      require(!window.compareFiles(a,b),"Same-length edits were treated as unchanged");
    }
    const auto alternate=QFileInfo(path).dir().filePath(QString::fromUtf8("Dropped project \xc3\xa9 & spaces.ScAnTaIlOr"));
    require(QFile::copy(path,alternate),"Cannot copy dropped project fixture");
    window.closeProjectWithoutSaving();
    auto drag=[&](const QList<QUrl>& urls,bool expected,bool finish=true,QWidget* target=nullptr){
      if(!target)target=&window;
      QMimeData mime;mime.setUrls(urls);
      QDragEnterEvent enter(QPoint(20,20),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
      QApplication::sendEvent(target,&enter);
      require(enter.isAccepted()==expected,"Project drag acceptance mismatch");
      if(enter.isAccepted()) {
        if(finish){QDropEvent drop(QPointF(20,20),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(target,&drop);require(drop.isAccepted()&&drop.dropAction()==Qt::CopyAction,"Project drop was not accepted as a copy");}
        else {QDragLeaveEvent leave;QApplication::sendEvent(target,&leave);}
      }
    };
    require(window.acceptDrops(),"Main window does not accept drops");
    drag({QUrl::fromLocalFile(QFileInfo(path).dir().filePath("page.png"))},false);
    drag({QUrl::fromLocalFile(path),QUrl::fromLocalFile(alternate)},false);
    drag({QUrl("https://example.invalid/test.ScanTailor")},false);
    drag({QUrl::fromLocalFile(QFileInfo(path).dir().filePath("missing.ScanTailor"))},false);
    drag({QUrl::fromLocalFile(QFileInfo(path).absolutePath())},false);
    window.m_batchQueue=std::make_unique<ProcessingTaskQueue>();
    drag({QUrl::fromLocalFile(alternate)},false);window.m_batchQueue.reset();
    drag({QUrl::fromLocalFile(alternate)},true,true,window.centralWidget());
    require(window.m_projectDropPending&&!window.isProjectLoaded(),"Drop opened project before event completion");
    drag({QUrl::fromLocalFile(path)},false);
    QTest::qWait(200);
    std::cerr<<"home drop opened"<<std::endl;
    require(window.m_projectFile==alternate&&window.allPages().numPages()==1&&!window.m_projectDropPending,"Project did not open from home drop");
    const auto page=window.allPages().pageAt(0).id();
    const bool editedReference=!window.m_stages->pageLayoutFilter()->useForSize(page);
    window.m_stages->pageLayoutFilter()->setUseForSize(page,editedReference);
    const auto unchanged=bytes(alternate);
    bool prompted=false;QMessageBox::StandardButton choice=QMessageBox::Cancel;
    QTimer answer;answer.setInterval(5);
    QObject::connect(&answer,&QTimer::timeout,&window,[&]{if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){std::cerr<<"drop prompt: "<<box->text().toStdString()<<std::endl;prompted=true;if(auto* button=box->button(choice))button->click();else box->reject();}});
    answer.start();drag({QUrl::fromLocalFile(path)},true,true,window.thumbView->viewport());QTest::qWait(150);answer.stop();
    std::cerr<<"cancel drop returned prompt="<<prompted<<" same="<<(window.m_projectFile==alternate)<<" reference="<<window.m_stages->pageLayoutFilter()->useForSize(page)<<" expected="<<editedReference<<" pending="<<window.m_projectDropPending<<std::endl;
    require(prompted&&window.m_projectFile==alternate&&window.m_stages->pageLayoutFilter()->useForSize(page)==editedReference&&!window.m_projectDropPending,"Cancel did not preserve dropped-over project edits");
    require(bytes(alternate)==unchanged,"Cancelled drop modified project file");
    prompted=false;choice=QMessageBox::No;answer.start();drag({QUrl::fromLocalFile(path)},true);QTest::qWait(200);answer.stop();
    std::cerr<<"discard drop returned"<<std::endl;
    require(prompted&&window.m_projectFile==path&&bytes(alternate)==unchanged,"Discard-and-open drop failed or saved discarded edits");
    const auto savePage=window.allPages().pageAt(0).id();
    PropertySet fillProperties;fillProperties.locateOrCreate<output::FillColorProperty>()->setColor(Qt::white);
    ZoneSet savedFills;savedFills.add(Zone(SerializableSpline(QPolygonF(QRectF(40,40,10,10))),fillProperties));
    window.m_stages->outputFilter()->m_settings->setFillZones(savePage,savedFills);
    const auto beforeSave=bytes(path);
    prompted=false;choice=QMessageBox::Yes;answer.start();drag({QUrl::fromLocalFile(alternate)},true);QTest::qWait(200);answer.stop();
    std::cerr<<"save drop returned prompt="<<prompted<<" same="<<(window.m_projectFile==alternate)<<" changed="<<(bytes(path)!=beforeSave)<<std::endl;
    require(prompted&&window.m_projectFile==alternate&&bytes(path)!=beforeSave,"Save-and-open project drop failed");
    window.closeProjectWithoutSaving();
    std::cout<<"Project drops: local file, mixed-case extension, Unicode/spaces, save/discard/cancel, batch and invalid-input guards passed"<<std::endl;
  }

  // Close path of the real app: delete a MainWindow whose thumbnail list is
  // scrolled away from the top with a page selected (main.cpp uses WA_DeleteOnClose).
  static void shutdown(const QString& path){
    auto* window=new MainWindow();window->resize(1000,700);window->show();window->openProject(path);QTest::qWait(500);
    const auto pages=window->allPages();if(pages.numPages()<10)throw std::runtime_error("Shutdown fixture too small");
    window->goToPage(pages.pageAt(pages.numPages()-1).id());QTest::qWait(500);
    auto* bar=window->thumbView->verticalScrollBar();bar->setValue(bar->maximum());QTest::qWait(100);
    if(bar->value()==0||window->m_thumbSequence->selectionLeaderSceneRect().isNull())throw std::runtime_error("Thumbnail list not scrolled or nothing selected");
    std::cout<<"thumb scroll value "<<bar->value()<<" of "<<bar->maximum()<<std::endl;
    // STA_SHUTDOWN_CLOSE_FIRST=1 follows the real close path (closeProjectInteractive ends in closeProjectWithoutSaving).
    if(qEnvironmentVariableIntValue("STA_SHUTDOWN_CLOSE_FIRST"))window->closeProjectWithoutSaving();
    delete window;std::cout<<"MainWindow destroyed with scrolled thumbnails: ok"<<std::endl;
  }

  // Mouse wheel and page display: a plain wheel over the page or the thumbnails turns pages (one
  // page per 120 units, small steps add up), Ctrl+wheel zooms without turning, Alt+wheel rotates
  // in Deskew, controls in the page area keep their wheel, and a new page is drawn sharp at once
  // (no quick preview that changes a moment later).
  static void wheel(MainWindow& window,const QString& path){
    window.show();window.openProject(path);QTest::qWait(50);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Wheel check blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<30000);if(!window.m_interactiveQueue->allProcessed())throw std::runtime_error("Wheel check timed out");
      QTest::qWait(150);}; // a new page view restores the saved zoom on a zero-delay timer; let it run first
    auto require=[](bool ok,const char* what){if(!ok)throw std::runtime_error(what);};
    auto pages=window.m_thumbSequence->toPageSequence();
    auto leader=[&]{return window.m_thumbSequence->selectionLeader().id();};
    auto view=[&]{auto* v=MainWindow::findPrimaryImageView(window.m_imageFrameLayout->currentWidget());if(!v)throw std::runtime_error("no page view");return v;};
    auto sendWheel=[&](QWidget* target,int dy,Qt::KeyboardModifiers mods){const QPoint pos=target->rect().center();
      QWheelEvent event(QPointF(pos),QPointF(target->mapToGlobal(pos)),QPoint(),QPoint(0,dy),Qt::NoButton,mods,Qt::NoScrollPhase,false);QApplication::sendEvent(target,&event);};
    wait();window.switchFilter4();wait();
    window.goToPage(pages.pageAt(10).id());wait();
    // A new page is drawn sharp at once: the first picture equals the one shown a moment later.
    // No settling pause here: the first picture must be grabbed as soon as the page is shown.
    window.goToPage(pages.pageAt(11).id());{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<30000);}
    const QImage first=view()->grab().toImage();QTest::qWait(500);const QImage later=view()->grab().toImage();
    require(first==later,"New page first appeared as a quick preview and changed afterwards");
    // The quick preview is no longer built on every visit; it must still be available on demand.
    require(!view()->downscaledPixmap().isNull(),"The quick preview cannot be built on demand");
    require(leader()==pages.pageAt(11).id(),"Navigation to the start page failed");
    sendWheel(view()->viewport(),-120,Qt::NoModifier);wait();
    require(leader()==pages.pageAt(12).id(),"Wheel down over the page did not go to the next page");
    sendWheel(view()->viewport(),120,Qt::NoModifier);wait();
    require(leader()==pages.pageAt(11).id(),"Wheel up over the page did not go to the previous page");
    sendWheel(view()->viewport(),-60,Qt::NoModifier);wait();
    require(leader()==pages.pageAt(11).id(),"Half a wheel step turned the page");
    sendWheel(view()->viewport(),-60,Qt::NoModifier);wait();
    require(leader()==pages.pageAt(12).id(),"Two half wheel steps did not turn one page");
    sendWheel(window.thumbView->viewport(),-120,Qt::NoModifier);wait();
    require(leader()==pages.pageAt(13).id(),"Wheel over the thumbnails did not go to the next page");
    QPointer<ImageViewBase> zoomView=view();const double zoomBefore=zoomView->zoomLevel();
    sendWheel(zoomView->viewport(),120,Qt::ControlModifier);wait();
    std::cout<<"zoom: same view "<<(zoomView&&zoomView==view())<<" before "<<zoomBefore<<" after "<<(zoomView?zoomView->zoomLevel():-1)<<" current "<<view()->zoomLevel()<<" captured "<<(zoomView?zoomView->interactionState().captured():-1)<<std::endl;
    require(leader()==pages.pageAt(13).id(),"Ctrl+wheel turned the page");
    require(zoomView&&zoomView->zoomLevel()>zoomBefore,"Ctrl+wheel did not zoom in");
    {QSpinBox spin(window.imageViewFrame);require(!window.wheelTurnsPage(&spin),"A spin box in the page area lost its wheel");
     QLabel label(window.imageViewFrame);require(window.wheelTurnsPage(&label),"A label in the page area does not turn pages");}
    window.switchFilter3();wait();
    auto* angle=window.findChild<QDoubleSpinBox*>("angleSpinBox");require(angle&&angle->isVisible(),"Deskew angle box missing");
    const double angleBefore=angle->value();
    sendWheel(view()->viewport(),120,Qt::ControlModifier);wait();
    require(angle->value()==angleBefore,"Ctrl+wheel rotated in Deskew");
    require(leader()==pages.pageAt(13).id(),"Ctrl+wheel turned the page in Deskew");
    sendWheel(view()->viewport(),120,Qt::AltModifier);wait();
    require(std::abs(angle->value()-angleBefore)>0.05,"Alt+wheel did not rotate in Deskew");
    require(leader()==pages.pageAt(13).id(),"Alt+wheel turned the page in Deskew");
    std::cout<<"wheel check ok"<<std::endl;
    window.closeProjectWithoutSaving();
  }
  // Fill Zones with background replacement: the output blends the background over solid fills,
  // so a white fill shows background paper. The editor's quick thumbnail (and view) must show the
  // same; a white-filled thumbnail stayed in the thumbnail list even after leaving Fill Zones.
  static void fillBackground(MainWindow& window,const QString& path){
    window.show();window.openProject(path);QTest::qWait(50);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Check blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<60000);if(!window.m_interactiveQueue->allProcessed())throw std::runtime_error("Check timed out");QTest::qWait(300);};
    auto require=[](bool ok,const std::string& what){if(!ok)throw std::runtime_error(what);};
    auto settings=window.m_stages->outputFilter()->m_settings;
    PageInfo page;for(const auto& p:window.allPages()){bool solid=false;for(const auto& zone:settings->fillZonesForPage(p.id()))solid|=!zone.properties().locateOrDefault<output::FillColorProperty>()->textureEnabled();if(solid){page=p;break;}}
    require(!page.isNull(),"No page with a solid fill zone");
    window.switchFilter6();wait();window.goToPage(page.id());wait();
    window.activateWindow();QTest::keyClick(&window,Qt::Key_3,Qt::AltModifier);wait();
    require(window.m_stages->outputFilter()->fillZoneTabActive(),"Did not enter Fill Zones");
    auto* box=window.findChild<QCheckBox*>("paperTextureEnabled");require(box!=nullptr,"Background replacement box missing");
    require(box->isChecked(),"The test project should have background replacement on");
    box->click();wait();box->click();wait();QTest::qWait(1500);wait();
    const QString out=window.m_outFileNameGen.filePathFor(page.id());
    auto compare=[&](const char* when){
      QPixmap pixmap;window.m_thumbnailCache->loadRequest(ImageId(out),pixmap,std::weak_ptr<ThumbnailPixmapCache::CompletionHandler>());
      require(!pixmap.isNull(),std::string(when)+": no thumbnail in memory");
      const QImage thumb=pixmap.toImage().convertToFormat(QImage::Format_Grayscale8);
      const QImage file=ImageLoader::load(out).convertToFormat(QImage::Format_Grayscale8).scaled(thumb.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
      // Pixels white in the thumbnail but clearly darker (background paper) in the output.
      int wrong=0;for(int y=0;y<thumb.height();++y)for(int x=0;x<thumb.width();++x)if(thumb.constScanLine(y)[x]>=254&&file.constScanLine(y)[x]<=251)++wrong;
      const double share=100.0*wrong/(thumb.width()*thumb.height());
      std::cout<<when<<": "<<share<<"% of the thumbnail is white where the output shows background paper"<<std::endl;
      require(share<1.0,std::string(when)+": the thumbnail shows white fills where the output has background paper");
    };
    compare("Fill zones");
    if(!qEnvironmentVariable("STA_FILL_BACKGROUND_SHOT").isEmpty())if(auto* editor=window.findChild<output::FillZoneEditor*>())editor->grab().save(qEnvironmentVariable("STA_FILL_BACKGROUND_SHOT"));
    QTest::keyClick(&window,Qt::Key_1,Qt::AltModifier);wait();
    compare("Output tab");
    std::cout<<"fill background check ok"<<std::endl;
    window.closeProjectWithoutSaving();
  }
  // Window and recent projects: one entry per project however its path is spelled; opening a
  // project does not widen the window (side panels take their room from the page area); a
  // restored window that sticks out of the screen is moved in; the home screen fits 900 pixels.
  static void windowProject(const QString& path){
    auto require=[](bool ok,const std::string& what){if(!ok)throw std::runtime_error(what);};
    {
      QSettings settings;settings.remove("project/recent");settings.beginWriteArray("project/recent");
      const QStringList spellings{"C:\\Scans\\Frontier\\a.ScanTailor","C:/Scans/Frontier/a.ScanTailor","c:/scans/frontier/A.ScanTailor","C:/Scans/Frontier/./b.ScanTailor","C:/Scans/Frontier/b.ScanTailor"};
      for(int i=0;i<spellings.size();++i){settings.setArrayIndex(i);settings.setValue("path",spellings[i]);}
      settings.endArray();
    }
    RecentProjects recent;recent.read();int count=0;recent.enumerate([&](const QString&){++count;});
    require(count==2,"Recent projects kept "+std::to_string(count)+" entries for 2 projects");
    recent.setMostRecent("C:\\Scans\\Frontier\\b.ScanTailor");count=0;QString first;recent.enumerate([&](const QString& p){if(count++==0)first=p;});
    require(count==2&&first=="C:/Scans/Frontier/b.ScanTailor","Reopening a project under another spelling added a duplicate");
    MainWindow window;window.show();QTest::qWait(300);
    require(window.minimumSizeHint().width()<=900,"The home screen needs "+std::to_string(window.minimumSizeHint().width())+" pixels");
    if(!qEnvironmentVariable("STA_HOME_SHOT").isEmpty()){window.resize(900,700);QTest::qWait(300);window.grab().save(qEnvironmentVariable("STA_HOME_SHOT"));}
    const int width=std::max(1100,window.minimumSizeHint().width()+50);window.resize(width,800);QTest::qWait(300);
    window.openProject(path);QTest::qWait(1500);
    std::cout<<"width before "<<width<<", after opening the project "<<window.width()<<std::endl;
    require(window.width()==width,"Opening a project changed the window width");
    // The thumbnail panel can be made as narrow as its widest thumbnail (portrait pages fill only
    // part of the thumbnail size setting).
    QTest::qWait(2500);window.updateThumbViewMinWidth();
    const double widest=window.m_thumbSequence->widestItemWidth(),box=window.m_maxLogicalThumbSize.width();
    const int before=window.thumbnailsDockWidget->width();
    // Dragging the panel edge must never show a horizontal scroll bar under the thumbnails.
    for(int w:{380,340,300,260,220,190,240,320}){window.resizeDocks({window.thumbnailsDockWidget},{w},Qt::Horizontal);QApplication::processEvents();
      require(!window.thumbView->horizontalScrollBar()->isVisible(),"A horizontal scroll bar appeared while resizing the thumbnail panel");QTest::qWait(10);
      require(!window.thumbView->horizontalScrollBar()->isVisible(),"A horizontal scroll bar appeared while resizing the thumbnail panel");}
    QTest::qWait(200);
    window.resizeDocks({window.thumbnailsDockWidget},{60},Qt::Horizontal);QTest::qWait(300);
    const int narrowest=window.thumbnailsDockWidget->width();
    std::cout<<"thumbnails: size setting "<<box<<", widest thumbnail "<<widest<<"; panel "<<before<<" -> narrowest "<<narrowest<<std::endl;
    require(widest>0&&widest<box,"The test project should have thumbnails narrower than the size setting");
    // Before 1.0.31 the panel could not get narrower than the size setting plus the icon column.
    require(narrowest<box,"The thumbnail panel cannot be made narrower than the thumbnail size setting");
    std::cout<<"thumbnail list width "<<window.thumbView->viewport()->width()<<" (scroll bar "<<(window.thumbView->verticalScrollBar()->isVisible()?"shown":"hidden")<<")"<<std::endl;
    require(window.thumbView->viewport()->width()+1>=widest,"The narrowest thumbnail panel cuts off thumbnails");
    // Equal dark margins left and right of the thumbnails (the scroll bar must not eat the right one).
    window.m_thumbSequence->updateSceneItemsPos();QTest::qWait(300);
    {const QImage list=window.thumbView->viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32);
     const QRgb background=list.pixel(0,list.height()/2);int left=list.width(),right=list.width();
     for(int y=0;y<list.height();++y){int first=-1,last=-1;for(int x=0;x<list.width();++x)if(list.pixel(x,y)!=background){if(first<0)first=x;last=x;}
       if(first>=0){left=std::min(left,first);right=std::min(right,list.width()-1-last);}}
     std::cout<<"dark margin left "<<left<<" px, right "<<right<<" px"<<std::endl;
     require(std::abs(left-right)<=3,"The thumbnails are not centered in the list");}
    if(!qEnvironmentVariable("STA_THUMB_SHOT").isEmpty())window.grab().save(qEnvironmentVariable("STA_THUMB_SHOT"));
    const QRect available=window.screen()->availableGeometry();
    window.resize(window.minimumSizeHint().width(),std::min(600,available.height()-80));QTest::qWait(200);
    if(available.width()>=window.frameGeometry().width()&&available.height()>=window.frameGeometry().height()){
      window.move(available.right()-window.frameGeometry().width()/2,available.top()+10);QTest::qWait(200);
      window.keepOnScreen();QTest::qWait(200);
      std::cout<<"screen "<<available.width()<<"x"<<available.height()<<", frame after keepOnScreen x "<<window.frameGeometry().x()<<".."<<window.frameGeometry().right()<<std::endl;
      require(available.contains(window.frameGeometry()),"A window sticking out of the screen was not moved in");
    }else std::cout<<"screen "<<available.width()<<"x"<<available.height()<<" is smaller than the window; move-in part skipped"<<std::endl;
    // Panel widths survive a restart (a new main window reading the same settings).
    window.resize(1100,800);QTest::qWait(200);
    window.resizeDocks({window.thumbnailsDockWidget,window.filterDockWidget},{230,300},Qt::Horizontal);QTest::qWait(300);
    const int thumbsSet=window.thumbnailsDockWidget->width(),filtersSet=window.filterDockWidget->width();
    window.closeProjectWithoutSaving();QTest::qWait(300);
    {
      MainWindow again;again.show();again.resize(1100,800);QTest::qWait(300);again.openProject(path);QTest::qWait(3000);
      std::cout<<"panels set to thumbnails "<<thumbsSet<<", filters "<<filtersSet<<"; after restart "<<again.thumbnailsDockWidget->width()<<", "<<again.filterDockWidget->width()<<std::endl;
      require(std::abs(again.thumbnailsDockWidget->width()-thumbsSet)<=3,"The thumbnail panel width was not kept across a restart");
      require(std::abs(again.filterDockWidget->width()-filtersSet)<=3,"The filter panel width was not kept across a restart");
      again.closeProjectWithoutSaving();
    }
    std::cout<<"window check ok"<<std::endl;
  }
  // Project info window: facts, live update, unsaved changes, begun date kept across a save and
  // reopen (and never added to an older project's file), Clear cache keeps thumbnails, Copy all.
  // Tools > Create comic book file: cover rules and names, drops on the cover slots, a CBR and a
  // CBZ checked with WinRAR's own tools and with Windows' tar (libarchive), JPG only, cancel, and
  // the settings kept in the project file. Pages and covers are made here; nothing outside the
  // folder of the project copy is written.
  // Teal accents and rounded controls (1.0.40), in the dark and the light scheme, measured in the
  // window itself: the Go pill, the selected stage, the thumbnail outline, section titles and
  // chevrons, checked boxes, no old blue, and no "Apply to…" cut off however narrow the panel.
  // Screenshots for the manual, off screen, driven by a JSON file of scenes (Light scheme unless a
  // scene says "scheme":"dark"). The file: {"scenes":[{...}, ...]}. Each scene:
  //   "name": output file name without .png
  //   "stage": 1..6, "page": "page-003" (image file name) or a 1-based number in thumbnail order
  //   "tab": "Output" | "Picture zones" | "Fill zones" | "Dewarping" | "Despeckling" (Output stage)
  //   "size": [w, h] the window in logical pixels (default 1517 x 864 = 1896 x 1080 at 125%)
  //   "actions": run before the grab, in order:
  //     {"click": "<objectName>", "times": n}       a button
  //     {"check": "<objectName>", "value": true}    a check box or checkable button
  //     {"combo": "<objectName>", "text": "..."}    a drop-down list entry
  //     {"spin": "<objectName>", "value": 12.5}     a number field
  //     {"text": "<objectName>", "value": "..."}    a text field
  //     {"expand": "<section title>"} / {"collapse": "<section title>"}
  //     {"key": "Alt+3"}                            a key on the main window
  //     {"thumbs": "top" | "selected"}              scroll the thumbnails
  //     {"wait": 500}
  //   "grab": "window" | "stages" | "row" | "box:<title>" | "widget:<objectName>" | "view" (the
  //           page area with its tabs)
  //   "include": ["widget:<objectName>", "box:<title>", ...] also inside the picture
  //   "pad": n logical pixels around the grabbed area
  //   "annotate": [{"rect": "<target as in grab/include>", "pad": 4}]  red rectangles
  //   "after": actions run after the grab (to put the state back)
  //   More actions: {"trigger": "<QAction objectName>"} (menu items, e.g. actionSettings),
  //     {"clickText": "Solid"} (a visible button by its text), {"tabText": "Processing"} (a tab),
  //     {"dock": "thumbnails" | "filters", "width": 360}
  //   "grab": "dialog" pictures the dialog the actions open, after its "dialogActions";
  //     "toplevel:<objectName>" a separate window (Project info, comic book window)
  //   "dialogAnswer": "accept" | "cancel" for dialogs that open (default: a question box is
  //     accepted, e.g. "Convert and continue"; other dialogs are cancelled)
  //   "crop": [x, y, w, h] in logical pixels from the grabbed area's corner; "scale": 0.8
  // Every target or action that is not found is reported and the scene is still saved.
  static void scenes(const QString& path, const QString& scenesFile, const QString& outDir) {
    QFile f(scenesFile);
    if (!f.open(QIODevice::ReadOnly)) throw std::runtime_error("cannot read " + scenesFile.toStdString());
    const QJsonArray list = QJsonDocument::fromJson(f.readAll()).object().value("scenes").toArray();
    if (list.isEmpty()) throw std::runtime_error("no scenes in " + scenesFile.toStdString());
    ColorSchemeManager::instance().setColorScheme(LightColorScheme());
    QDir().mkpath(outDir);
    MainWindow window;
    window.resize(1517, 864);
    window.show();
    window.openProject(path);
    auto wait = [&] {
      QElapsedTimer t;
      t.start();
      do QTest::qWait(20);
      while (!window.m_interactiveQueue->allProcessed() && t.elapsed() < 120000);
      QTest::qWait(300);
    };
    wait();
    auto visibleNamed = [&](const QString& name) -> QWidget* {
      QWidget* any = nullptr;
      for (QWidget* w : window.findChildren<QWidget*>(name)) {
        if (w->isVisible()) return w;
        if (!any) any = w;
      }
      return any;
    };
    auto sectionShell = [&](const QString& title) -> QWidget* {
      for (QLabel* l : window.findChildren<QLabel*>("outputSectionTitle")) {
        if (l->isVisible() && l->text() == title) return l->parentWidget()->parentWidget();
      }
      for (QGroupBox* g : window.findChildren<QGroupBox*>()) {
        if (g->isVisible() && g->title() == title) return g;
      }
      return nullptr;
    };
    auto collapsible = [&](const QString& title) -> CollapsibleGroupBox* {
      for (QLabel* l : window.findChildren<QLabel*>("outputSectionTitle")) {
        if (l->text() == title) {
          if (auto* g = l->parentWidget()->parentWidget()->findChild<CollapsibleGroupBox*>()) return g;
        }
      }
      for (CollapsibleGroupBox* g : window.findChildren<CollapsibleGroupBox*>()) {
        if (g->title() == title) return g;
      }
      return nullptr;
    };
    auto rectOf = [&](const QString& spec) -> QRect {  // in window coordinates
      QWidget* w = nullptr;
      if (spec == "window") return window.rect();
      if (spec == "stages") w = window.filterList;
      else if (spec == "view") w = window.findChild<QWidget*>("imageViewFrame") ? window.findChild<QWidget*>("imageViewFrame")->parentWidget() : nullptr;
      else if (spec.startsWith("box:")) w = sectionShell(spec.mid(4));
      else if (spec.startsWith("widget:")) w = visibleNamed(spec.mid(7));
      if (spec == "row") {
        const QModelIndexList picked = window.filterList->selectionModel()->selectedRows(0);
        const int row = picked.isEmpty() ? 0 : picked.front().row();
        QHeaderView* h = window.filterList->verticalHeader();
        const QPoint top = window.filterList->viewport()->mapTo(&window, QPoint(0, h->sectionViewportPosition(row)));
        return QRect(QPoint(window.filterList->mapTo(&window, QPoint(0, 0)).x(), top.y()), QSize(window.filterList->width(), h->sectionSize(row)));
      }
      if (!w || !w->isVisible()) return QRect();
      return QRect(w->mapTo(&window, QPoint(0, 0)), w->size());
    };
    auto runActions = [&](const QString& scene, const QJsonArray& actions) {
      for (const QJsonValue& v : actions) {
        const QJsonObject a = v.toObject();
        auto report = [&](const QString& what) { std::cout << scene.toStdString() << ": " << what.toStdString() << std::endl; };
        if (a.contains("click")) {
          auto* b = qobject_cast<QAbstractButton*>(visibleNamed(a.value("click").toString()));
          if (!b) { report("no button " + a.value("click").toString()); continue; }
          for (int i = 0; i < std::max(1, a.value("times").toInt(1)); ++i) { b->click(); wait(); }
        } else if (a.contains("check")) {
          auto* b = qobject_cast<QAbstractButton*>(visibleNamed(a.value("check").toString()));
          if (!b) { report("no check box " + a.value("check").toString()); continue; }
          if (b->isChecked() != a.value("value").toBool(true)) b->click();
          wait();
        } else if (a.contains("combo")) {
          auto* c = qobject_cast<QComboBox*>(visibleNamed(a.value("combo").toString()));
          const int i = c ? c->findText(a.value("text").toString()) : -1;
          if (i < 0) { report("no combo or entry " + a.value("combo").toString() + " = " + a.value("text").toString()); continue; }
          c->setCurrentIndex(i);
          emit c->activated(i);
          wait();
        } else if (a.contains("spin")) {
          QWidget* w = visibleNamed(a.value("spin").toString());
          if (auto* d = qobject_cast<QDoubleSpinBox*>(w)) { d->setValue(a.value("value").toDouble()); emit d->editingFinished(); }
          else if (auto* s = qobject_cast<QSpinBox*>(w)) { s->setValue(a.value("value").toInt()); emit s->editingFinished(); }
          else { report("no number field " + a.value("spin").toString()); continue; }
          wait();
        } else if (a.contains("text")) {
          auto* e = qobject_cast<QLineEdit*>(visibleNamed(a.value("text").toString()));
          if (!e) { report("no text field " + a.value("text").toString()); continue; }
          e->setText(a.value("value").toString());
          emit e->textEdited(e->text());
          emit e->editingFinished();
          wait();
        } else if (a.contains("expand") || a.contains("collapse")) {
          const bool open = a.contains("expand");
          CollapsibleGroupBox* g = collapsible(a.value(open ? "expand" : "collapse").toString());
          if (!g) { report("no section " + a.value(open ? "expand" : "collapse").toString()); continue; }
          g->setCollapsed(!open);
          wait();
        } else if (a.contains("key")) {
          const QKeySequence k(a.value("key").toString());
          if (k.isEmpty()) { report("bad key " + a.value("key").toString()); continue; }
          window.activateWindow();
          QTest::keySequence(&window, k);
          wait();
        } else if (a.contains("thumbs")) {
          if (a.value("thumbs").toString() == "top") window.thumbView->verticalScrollBar()->setValue(0);
          else window.thumbView->ensureVisible(window.m_thumbSequence->selectionLeaderSceneRect());
          QTest::qWait(200);
        } else if (a.contains("trigger")) {
          QAction* act = nullptr;
          for (QAction* x : window.findChildren<QAction*>(a.value("trigger").toString())) { act = x; break; }
          if (!act) { report("no menu action " + a.value("trigger").toString()); continue; }
          act->trigger();
          wait();
        } else if (a.contains("clickText")) {
          const QString want = a.value("clickText").toString();
          QAbstractButton* hit = nullptr;
          for (QAbstractButton* b : window.findChildren<QAbstractButton*>()) {
            if (b->isVisible() && QString(b->text()).remove('&') == want) { hit = b; break; }
          }
          if (!hit) { report("no button with text " + want); continue; }
          hit->click();
          wait();
        } else if (a.contains("tabText")) {
          bool found = false;
          for (QTabWidget* t : window.findChildren<QTabWidget*>()) {
            if (!t->isVisible()) continue;
            for (int i = 0; i < t->count(); ++i) {
              if (QString(t->tabText(i)).remove('&') == a.value("tabText").toString()) { t->setCurrentIndex(i); found = true; }
            }
          }
          if (!found) report("no tab " + a.value("tabText").toString());
          QTest::qWait(200);
        } else if (a.contains("dock")) {
          QDockWidget* d = a.value("dock").toString() == "filters" ? window.filterDockWidget : window.thumbnailsDockWidget;
          window.resizeDocks({d}, {a.value("width").toInt()}, Qt::Horizontal);
          QTest::qWait(300);
        } else if (a.contains("wait")) {
          QTest::qWait(a.value("wait").toInt());
        } else {
          report("unknown action");
        }
      }
    };
    const QStringList tabs{"Output", "Picture zones", "Fill zones", "Dewarping", "Despeckling"};
    int saved = 0;
    // The final picture: "crop":[x,y,w,h] (logical, from the grabbed area's corner), "scale": f.
    auto finish = [](QPixmap shot, const QJsonObject& s) {
      const QJsonArray crop = s.value("crop").toArray();
      if (crop.size() == 4) {
        const qreal d = shot.devicePixelRatio();
        shot = shot.copy(QRectF(crop[0].toDouble() * d, crop[1].toDouble() * d, crop[2].toDouble() * d, crop[3].toDouble() * d).toRect());
      }
      const double scale = s.value("scale").toDouble(1.0);
      if (scale > 0 && std::abs(scale - 1.0) > 1e-6) {
        shot = shot.scaled((QSizeF(shot.size()) * scale).toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
      }
      return shot;
    };
    // Questions and dialogs: a scene with "grab":"dialog" pictures the dialog its actions open
    // (after its "dialogActions"); every dialog is then answered: "dialogAnswer" "accept" or
    // "cancel" (default: a question box gets its accept button, other dialogs are cancelled).
    QJsonObject current;
    QString currentName;
    bool dialogGrabbed = false;
    QTimer watch;
    watch.setInterval(100);
    QObject::connect(&watch, &QTimer::timeout, [&] {
      QWidget* m = QApplication::activeModalWidget();
      if (!m || m->property("staSceneSeen").toBool()) return;
      m->setProperty("staSceneSeen", true);
      QPointer<QWidget> guard(m);
      QTimer::singleShot(500, m, [&, guard] {
        if (!guard) return;
        QWidget* dlg = guard.data();
        const QString title = dlg->windowTitle();
        if (current.value("grab").toString() == "dialog" && !dialogGrabbed) {
          runActions(currentName + " (dialog)", current.value("dialogActions").toArray());
          QTest::qWait(300);
          if (guard) {
            const QPixmap shot = finish(dlg->grab(), current);
            shot.save(outDir + "/" + currentName + ".png");
            std::cout << currentName.toStdString() << ": dialog '" << title.toStdString() << "' " << shot.width() << "x" << shot.height() << std::endl;
            dialogGrabbed = true;
          }
        } else {
          std::cout << currentName.toStdString() << ": answered dialog '" << title.toStdString() << "'" << std::endl;
        }
        if (!guard) return;
        const QString answer = current.value("dialogAnswer").toString();
        if (auto* box = qobject_cast<QMessageBox*>(dlg)) {
          QAbstractButton* yes = nullptr;
          for (QAbstractButton* b : box->buttons()) {
            const auto role = box->buttonRole(b);
            if (role == QMessageBox::AcceptRole || role == QMessageBox::YesRole) { yes = b; break; }
          }
          if (answer != "cancel" && yes) yes->click();
          else box->reject();
        } else if (auto* d = qobject_cast<QDialog*>(dlg)) {
          if (answer == "accept") d->accept();
          else d->reject();
        } else {
          dlg->close();
        }
      });
    });
    watch.start();
    for (const QJsonValue& value : list) {
      const QJsonObject s = value.toObject();
      const QString name = s.value("name").toString();
      if (name.isEmpty()) continue;
      const QJsonArray size = s.value("size").toArray();
      window.resize(size.size() == 2 ? QSize(size[0].toInt(), size[1].toInt()) : QSize(1517, 864));
      const int stage = s.value("stage").toInt(6);
      switch (stage) {
        case 1: window.switchFilter1(); break;
        case 2: window.switchFilter2(); break;
        case 3: window.switchFilter3(); break;
        case 4: window.switchFilter4(); break;
        case 5: window.switchFilter5(); break;
        default: window.switchFilter6(); break;
      }
      wait();
      const QJsonValue page = s.value("page");
      PageInfo target;
      const PageSequence seq = window.m_thumbSequence->toPageSequence();
      if (page.isString()) {
        for (const PageInfo& p : seq) {
          if (QFileInfo(p.imageId().filePath()).completeBaseName() == page.toString()) { target = p; break; }
        }
      } else if (page.isDouble() && page.toInt() >= 1 && size_t(page.toInt()) <= seq.numPages()) {
        target = seq.pageAt(size_t(page.toInt() - 1));
      }
      if (!target.isNull()) window.goToPage(target.id());
      else if (!page.isUndefined()) std::cout << name.toStdString() << ": no page " << page.toVariant().toString().toStdString() << std::endl;
      wait();
      const int tab = tabs.indexOf(s.value("tab").toString());
      if (stage == 6 && tab >= 0) {
        window.activateWindow();
        QTest::keyClick(&window, Qt::Key(Qt::Key_1 + tab), Qt::AltModifier);
        wait();
        QTest::qWait(600);
      }
      current = s;
      currentName = name;
      dialogGrabbed = false;
      runActions(name, s.value("actions").toArray());
      QTest::qWait(300);
      if (s.value("grab").toString() == "dialog") {
        QElapsedTimer t;
        t.start();
        while (!dialogGrabbed && t.elapsed() < 10000) QTest::qWait(50);
        if (dialogGrabbed) ++saved;
        else std::cout << name.toStdString() << ": no dialog opened" << std::endl;
        runActions(name + " (after)", s.value("after").toArray());
        continue;
      }
      if (s.value("grab").toString().startsWith("toplevel:")) {
        QWidget* top = nullptr;
        for (QWidget* w : QApplication::topLevelWidgets()) {
          if (w->isVisible() && w->objectName() == s.value("grab").toString().mid(9)) top = w;
        }
        if (!top) {
          std::cout << name.toStdString() << ": no window " << s.value("grab").toString().mid(9).toStdString() << std::endl;
        } else {
          const QPixmap shot = finish(top->grab(), s);
          shot.save(outDir + "/" + name + ".png");
          std::cout << name.toStdString() << ": " << shot.width() << "x" << shot.height() << std::endl;
          ++saved;
        }
        runActions(name + " (after)", s.value("after").toArray());
        continue;
      }
      QRect area = rectOf(s.value("grab").toString("window"));
      if (area.isNull()) {
        std::cout << name.toStdString() << ": grab target not found: " << s.value("grab").toString().toStdString() << std::endl;
        area = window.rect();
      }
      for (const QJsonValue& inc : s.value("include").toArray()) {
        const QRect r = rectOf(inc.toString());
        if (r.isNull()) std::cout << name.toStdString() << ": include not found: " << inc.toString().toStdString() << std::endl;
        else area = area.united(r);
      }
      const int pad = s.value("pad").toInt(0);
      area = area.adjusted(-pad, -pad, pad, pad).intersected(window.rect());
      QPixmap shot = window.grab(area);
      const QJsonArray notes = s.value("annotate").toArray();
      if (!notes.isEmpty()) {
        QPainter p(&shot);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(220, 30, 30), 3));
        for (const QJsonValue& n : notes) {
          const QJsonObject o = n.toObject();
          const QRect r = rectOf(o.value("rect").toString());
          if (r.isNull()) { std::cout << name.toStdString() << ": annotate target not found" << std::endl; continue; }
          const int np = o.value("pad").toInt(4);
          p.drawRect(QRectF(r.adjusted(-np, -np, np, np).translated(-area.topLeft())));
        }
      }
      shot = finish(shot, s);
      shot.save(outDir + "/" + name + ".png");
      std::cout << name.toStdString() << ": " << shot.width() << "x" << shot.height() << std::endl;
      ++saved;
      runActions(name + " (after)", s.value("after").toArray());
    }
    watch.stop();
    window.closeProjectWithoutSaving();
    std::cout << saved << " scenes saved" << std::endl;
  }
  static void theme(const QString& path) {
    auto require = [](bool ok, const std::string& what) {
      if (!ok) throw std::runtime_error(what);
    };
    auto nearColor = [](QRgb a, const QColor& b, int tol) {
      return std::abs(qRed(a) - b.red()) <= tol && std::abs(qGreen(a) - b.green()) <= tol && std::abs(qBlue(a) - b.blue()) <= tol;
    };
    auto share = [&](const QImage& img, const QRect& r, const QColor& c, int tol) {
      int hit = 0, all = 0;
      for (int y = std::max(0, r.top()); y <= std::min(img.height() - 1, r.bottom()); ++y) {
        for (int x = std::max(0, r.left()); x <= std::min(img.width() - 1, r.right()); ++x) {
          ++all;
          if (nearColor(img.pixel(x, y), c, tol)) ++hit;
        }
      }
      return all ? double(hit) / all : 0.0;
    };
    const QString shots = qEnvironmentVariable("STA_THEME_SHOTS");
    for (const bool darkScheme : {true, false}) {
      const char* name = darkScheme ? "dark" : "light";
      if (darkScheme) ColorSchemeManager::instance().setColorScheme(DarkColorScheme());
      else ColorSchemeManager::instance().setColorScheme(LightColorScheme());
      const QColor mark = accent::mark(), text = accent::text();
      require(mark == (darkScheme ? QColor("#46B3B8") : QColor("#23767B")), std::string(name) + ": accent colour not from the scheme");
      MainWindow window;
      window.resize(1500, 950);
      window.show();
      window.openProject(path);
      auto wait = [&] {
        QElapsedTimer t;
        t.start();
        do QTest::qWait(20);
        while (!window.m_interactiveQueue->allProcessed() && t.elapsed() < 60000);
        QTest::qWait(300);
      };
      wait();
      window.switchFilter6();
      wait();
      window.goToPage(window.m_thumbSequence->toPageSequence().pageAt(4).id());
      wait();
      QTest::qWait(500);
      const qreal dpr = window.devicePixelRatioF();
      const QImage shot = window.grab().toImage().convertToFormat(QImage::Format_RGB32);
      if (!shots.isEmpty()) {
        QDir().mkpath(shots);
        shot.save(shots + QString("/window-%1.png").arg(name));
      }
      auto toShot = [&](QWidget* w, const QRect& r) {
        const QPoint at = w->mapTo(&window, r.topLeft());
        return QRect(QPointF(at * dpr).toPoint(), (QSizeF(r.size()) * dpr).toSize());
      };
      std::cout << name << ":";

      // Old blues gone (hover and focus borders, text selection, progress bars).
      int blue = 0;
      for (int y = 0; y < shot.height(); ++y) {
        for (int x = 0; x < shot.width(); ++x) {
          const QRgb p = shot.pixel(x, y);
          if (nearColor(p, QColor("#0f64d2"), 6) || nearColor(p, QColor("#1e76e3"), 6) || nearColor(p, QColor("#3399ff"), 6)) ++blue;
        }
      }
      std::cout << " old-blue pixels " << blue;
      require(blue < 20, std::string(name) + ": the old blue is still drawn");

      // The Go button: a teal pill at the end of the selected stage.
      QWidget* go = window.filterList->findChild<QWidget*>("stageLaunchButton");
      require(go && go->isVisible() && go->size() == accent::goButtonSize(), std::string(name) + ": Go button missing or not a pill");
      const double goShare = share(shot, toShot(go, go->rect()), mark, 12);
      std::cout << ", Go pill teal " << int(goShare * 100) << "%";
      require(goShare > 0.45, std::string(name) + ": the Go button is not teal");

      // The selected stage: its number section with a teal bar at the left.
      QHeaderView* numbers = window.filterList->verticalHeader();
      const QModelIndexList picked = window.filterList->selectionModel()->selectedRows(0);
      const int row = picked.isEmpty() ? -1 : picked.front().row();
      require(row == window.m_stages->outputFilterIdx(), std::string(name) + ": Output is not the selected stage");
      const QRect section(0, numbers->sectionViewportPosition(row), numbers->width(), numbers->sectionSize(row));
      const QRect bar = toShot(numbers->viewport(), QRect(section.left(), section.top() + 2, 3, section.height() - 4));
      const double barShare = share(shot, bar, mark, 12);
      std::cout << ", stage bar " << int(barShare * 100) << "%";
      require(barShare > 0.8, std::string(name) + ": no teal bar on the selected stage");
      const QRect otherBar = toShot(numbers->viewport(), QRect(0, numbers->sectionViewportPosition(0) + 2, 3, numbers->sectionSize(0) - 4));
      require(share(shot, otherBar, mark, 12) < 0.1, std::string(name) + ": an unselected stage has the teal bar");

      // The thumbnail of the page in the editor: a teal outline.
      const QRectF leaderScene = window.m_thumbSequence->selectionLeaderSceneRect();
      const QRect leader = window.thumbView->mapFromScene(leaderScene).boundingRect();
      const QRect leftEdge = toShot(window.thumbView->viewport(), QRect(leader.left(), leader.center().y() - 20, 2, 40));
      const double outline = share(shot, leftEdge, mark, 30);
      std::cout << ", thumbnail outline " << int(outline * 100) << "%";
      require(outline > 0.5, std::string(name) + ": the selected thumbnail has no teal outline");

      // Section titles and chevrons in the Output panel.
      const auto titles = window.findChildren<QLabel*>("outputSectionTitle");
      int shownTitles = 0;
      for (QLabel* t : titles) {
        if (!t->isVisible()) continue;
        ++shownTitles;
        const QColor shown = t->palette().color(QPalette::Active, t->foregroundRole());
        if (t->isEnabled()) require(shown == text, std::string(name) + ": section title '" + t->text().toStdString() + "' not in the accent");
        else require(t->palette().color(QPalette::Disabled, t->foregroundRole()) != text, std::string(name) + ": unavailable section title '" + t->text().toStdString() + "' still in the accent");
      }
      require(shownTitles >= 4, std::string(name) + ": section titles missing");
      for (QToolButton* b : window.findChildren<QToolButton*>("collapseButton")) {
        if (b->isVisible()) require(b->text().isEmpty() && !b->icon().isNull(), std::string(name) + ": a section toggle still shows - or +");
      }
      std::cout << ", " << shownTitles << " teal section titles";

      // A checked box is teal.
      QCheckBox* checked = nullptr;
      for (QCheckBox* c : window.filterOptions->findChildren<QCheckBox*>()) {
        if (c->isVisible() && c->isChecked() && c->isEnabled()) { checked = c; break; }
      }
      require(checked != nullptr, std::string(name) + ": no checked box to look at");
      QStyleOptionButton option;
      option.initFrom(checked);
      const QRect indicator = checked->style()->subElementRect(QStyle::SE_CheckBoxIndicator, &option, checked);
      const double box = share(shot, toShot(checked, indicator), mark, 16);
      std::cout << ", checked box teal " << int(box * 100) << "%";
      require(box > 0.3, std::string(name) + ": a checked box is not teal");

      // No "Apply to…" cut off, even with the panel squeezed.
      auto applyClipped = [&] {
        int clipped = 0, seen = 0;
        const QRect view = window.scrollArea->viewport()->rect();
        for (QPushButton* b : window.filterOptions->findChildren<QPushButton*>()) {
          if (!b->isVisible() || !b->text().startsWith("Apply to")) continue;
          ++seen;
          const QRect r(b->mapTo(window.scrollArea->viewport(), QPoint(0, 0)), b->size());
          if (r.right() > view.right() || b->width() < b->sizeHint().width()) ++clipped;
        }
        return std::make_pair(seen, clipped);
      };
      auto before = applyClipped();
      window.resizeDocks({window.filterDockWidget}, {150}, Qt::Horizontal);
      QTest::qWait(300);
      auto after = applyClipped();
      std::cout << ", Apply to buttons " << before.first << " (cut off " << before.second << "; squeezed to " << window.filterDockWidget->width()
                << " px: cut off " << after.second << ")" << std::endl;
      require(before.first >= 4 && before.second == 0 && after.second == 0, std::string(name) + ": an Apply to… button is cut off");
      // Another stage's panel (plain group boxes, option buttons), for looking at.
      window.switchFilter3();
      wait();
      if (!shots.isEmpty()) window.filterDockWidget->grab().save(shots + QString("/deskew-panel-%1.png").arg(name));
      window.closeProjectWithoutSaving();
    }
    ColorSchemeManager::instance().setColorScheme(DarkColorScheme());
    std::cout << "theme check ok" << std::endl;
  }
  static void comicBook(const QString& path) {
    auto require = [](bool ok, const std::string& what) {
      if (!ok) throw std::runtime_error(what);
    };
    const QString root = QFileInfo(path).absolutePath();
    const QString work = root + "/comic-check";
    QDir(work).removeRecursively();
    QDir().mkpath(work + "/covers");

    // 1. Rules, without the window.
    using comic::BC;
    using comic::FC;
    using comic::IBC;
    using comic::IFC;
    require(comic::slotFromName("Frontier 1948 fc.jpg") == FC, "fc in a name");
    require(comic::slotFromName("Front cover.jpg") == FC, "front in a name");
    require(comic::slotFromName("inside front.psd") == IFC, "inside front");
    require(comic::slotFromName("Front Inner.tif") == IFC, "front inner");
    require(comic::slotFromName("IBC.tif") == IBC, "ibc");
    require(comic::slotFromName("inner back cover.jpg") == IBC, "inner back");
    require(comic::slotFromName("Back.jpg") == BC, "back");
    require(comic::slotFromName("scan 0001.jpg") == -1, "no telling word");
    require(comic::slotFromName("background.psd") == -1, "background is not back");
    const std::array<QString, comic::kSlots> none{};
    {
      const auto one = comic::assignCovers({"c/scan 2.jpg"}, none);
      require(one.covers[FC] == "c/scan 2.jpg" && one.covers[BC].isEmpty(), "one file: front cover");
      const auto two = comic::assignCovers({"c/scan 10.jpg", "c/scan 2.jpg"}, none);
      require(two.covers[FC] == "c/scan 2.jpg" && two.covers[BC] == "c/scan 10.jpg" && two.covers[IFC].isEmpty(), "two files: front and back, natural order");
      const auto three = comic::assignCovers({"c/a.jpg", "c/b.jpg", "c/c.jpg"}, none);
      require(three.covers[FC] == "c/a.jpg" && three.covers[IFC] == "c/b.jpg" && three.covers[IBC].isEmpty() && three.covers[BC] == "c/c.jpg", "three files");
      const auto four = comic::assignCovers({"c/d.jpg", "c/c.jpg", "c/b.jpg", "c/a.jpg"}, none);
      require(four.covers[FC] == "c/a.jpg" && four.covers[IFC] == "c/b.jpg" && four.covers[IBC] == "c/c.jpg" && four.covers[BC] == "c/d.jpg", "four files");
      const auto mixed = comic::assignCovers({"c/x back.jpg", "c/y.jpg", "c/z.jpg"}, none);
      require(mixed.covers[BC] == "c/x back.jpg" && mixed.covers[FC] == "c/y.jpg" && mixed.covers[IFC] == "c/z.jpg", "names first, then order");
      // 1.0.57: several files dropped on a slot fill that slot and the empty slots after it.
      const auto onFront = comic::assignCovers({"c/page-002.jpg", "c/page-001.tiff"}, none, FC);
      require(onFront.covers[FC] == "c/page-001.tiff" && onFront.covers[IFC] == "c/page-002.jpg" && onFront.covers[BC].isEmpty(), "two files on the front cover: front and inner front");
      std::array<QString, comic::kSlots> withIbc{};withIbc[IBC] = "c/ad.jpg";
      const auto skip = comic::assignCovers({"c/a.jpg", "c/b.jpg", "c/c.jpg"}, withIbc, FC);
      require(skip.covers[FC] == "c/a.jpg" && skip.covers[IFC] == "c/b.jpg" && skip.covers[IBC] == "c/ad.jpg" && skip.covers[BC] == "c/c.jpg", "filled slots are skipped");
      const auto onInnerBack = comic::assignCovers({"c/a.jpg", "c/b.jpg", "c/c.jpg"}, none, IBC);
      require(onInnerBack.covers[IBC] == "c/a.jpg" && onInnerBack.covers[BC] == "c/b.jpg" && onInnerBack.covers[FC] == "c/c.jpg", "after the last slot, earlier empty slots");
      const auto namedOnSlot = comic::assignCovers({"c/x back.jpg", "c/y.jpg"}, none, IFC);
      require(namedOnSlot.covers[BC] == "c/x back.jpg" && namedOnSlot.covers[IFC] == "c/y.jpg", "names still win on a slot drop");
      const auto replace = comic::assignCovers({"c/new1.jpg", "c/new2.jpg"}, four.covers, FC);
      require(replace.covers[FC] == "c/new1.jpg" && replace.unplaced == QStringList{"c/new2.jpg"}, "the drop slot is replaced, no free slot for the rest");
      const auto full = comic::assignCovers({"c/e.jpg"}, four.covers);
      require(full.unplaced.size() == 1 && full.covers == four.covers, "a fifth file finds no slot");
      comic::Settings s;
      require(comic::entryName(s, "TRS", 1, FC) == "TRS 001 fc.jpg", "first name");
      require(comic::entryName(s, "TRS", 3, -1) == "TRS 003.jpg", "page name");
      s.labels[BC] = "back";
      s.digits = 4;
      require(comic::entryName(s, "TRS", 130, BC) == "TRS 0130 back.jpg", "label and digits");
      s.pattern = "{project}: {n}{cover}?";
      require(comic::entryName(s, "TRS", 2, -1) == "TRS_ 0002.jpg", "characters Windows does not allow");
      comic::Settings info;
      comic::fillInfoFromName(info, "Frontier Stories v17 n02 [1948-Spring]");
      require(info.series == "Frontier Stories" && info.volume == "17" && info.number == "2" && info.year == "1948", "ComicInfo from the project name");
      require(comic::Settings().isDefault(), "default settings");
      // Name patterns with the issue details (1.0.41).
      comic::Settings bb;
      comic::fillInfoFromName(bb, "Big-Book Western v15 n04[1945-08]");
      require(bb.series == "Big-Book Western" && bb.volume == "15" && bb.number == "4" && bb.year == "1945" && bb.month == "08",
              "issue details from Big-Book Western v15 n04[1945-08]");
      const QString filePattern = "{series} v{volume} n{number:2} [{year}-{month}]";
      auto expand = [&](comic::Settings x, const QString& p) { return comic::expandPattern(p, x, "Big-Book Western v15 n04[1945-08]", false); };
      require(expand(bb, filePattern).text == "Big-Book Western v15 n04 [1945-08]" && expand(bb, filePattern).warnings.isEmpty(), "full pattern");
      comic::Settings noVolume = bb;
      noVolume.volume.clear();
      const auto nv = expand(noVolume, filePattern);
      require(nv.text == "Big-Book Western n04 [1945-08]" && nv.warnings.size() == 1 && nv.warnings[0].contains("{volume}"), "an empty code takes its letters along");
      comic::Settings noMonth = bb;
      noMonth.month.clear();
      require(expand(noMonth, filePattern).text == "Big-Book Western v15 n04 [1945]", "an empty month leaves [1945]");
      noMonth.year.clear();
      require(expand(noMonth, filePattern).text == "Big-Book Western v15 n04", "empty brackets go");
      const auto unknown = expand(bb, "{series} {pubisher}");
      require(unknown.text == "Big-Book Western" && unknown.warnings.size() == 1 && unknown.warnings[0].contains("{pubisher}"), "an unknown code is named");
      require(expand(bb, "{project} {n}").warnings.size() == 1, "{n} only inside the comic");
      require(comic::expandPattern("{publisher} {series} p{n}{cover}", bb, "x", true, "003", QString()).text == "Big-Book Western p003" &&
                  comic::expandPattern("{publisher} {series} p{n}{cover}", bb, "x", true, "001", "fc").text == "Big-Book Western p001 fc",
              "pages and covers inside the comic");
      bb.filePattern = "  ";
      require(comic::comicFileName(bb, "Big-Book Western v15 n04[1945-08]") == "Big-Book Western v15 n04[1945-08]", "an empty file pattern uses the project name");
      require(comic::comicInfoXml(bb, {}).contains("<Month>8</Month>"), "ComicInfo.xml month");
      // A day for weeklies, one pattern for both (1.0.93).
      {
        require(bb.day.isEmpty() && !comic::comicInfoXml(bb, {}).contains("<Day>"), "a monthly has no day");
        const QString both = "{series} v{volume:2} n{number:2} [{year}-{month}-{day}] (sas)";
        const auto monthly = comic::expandPattern(both, bb, "x", false);
        require(monthly.text == "Big-Book Western v15 n04 [1945-08] (sas)" && monthly.warnings.isEmpty(), "an empty {day} goes with its dash, without a note");
        comic::Settings love;
        comic::fillInfoFromName(love, "Love Story Magazine v128 n01 [1936-10-03]");
        require(love.month == "10" && love.day == "03", "day from Love Story Magazine v128 n01 [1936-10-03]");
        require(comic::expandPattern(both, love, "x", false).text == "Love Story Magazine v128 n01 [1936-10-03] (sas)", "weekly name");
        const QByteArray xml = comic::comicInfoXml(love, {});
        require(xml.contains("<Month>10</Month>") && xml.contains("<Day>3</Day>") && xml.indexOf("<Month>") < xml.indexOf("<Day>") &&
                    xml.indexOf("<Day>") < xml.indexOf("<PageCount>"),
                "ComicInfo.xml month and day, in schema order");
        comic::Settings typed = love;  // before 1.0.93 the day went into the Month field
        typed.month = "10-03";
        typed.day.clear();
        const QByteArray old = comic::comicInfoXml(typed, {});
        require(old.contains("<Month>10</Month>") && old.contains("<Day>3</Day>") && comic::comicInfoWarnings(typed).isEmpty(), "Month 10-03 is month 10, day 3");
        typed.month = "Oct";
        require(!comic::comicInfoXml(typed, {}).contains("<Month>") && comic::comicInfoWarnings(typed).size() == 1, "an unusable month is named, not dropped silently");
      }
      std::cout << "patterns: " << expand(bb, filePattern).text.toStdString() << " | " << nv.text.toStdString() << std::endl;
    }
    std::cout << "comic rules ok" << std::endl;

    // 2. Fixtures: covers in JPG, TIFF and PSD.
    auto paint = [](int w, int h, const QColor& top, const QColor& bottom, const QString& text) {
      QImage image(w, h, QImage::Format_RGB32);
      QPainter p(&image);
      QLinearGradient gradient(0, 0, w, h);
      gradient.setColorAt(0, top);
      gradient.setColorAt(1, bottom);
      p.fillRect(image.rect(), gradient);
      p.setPen(Qt::black);
      QFont font = p.font();
      font.setPixelSize(h / 14);
      p.setFont(font);
      p.drawText(QRect(w / 12, h / 20, w, h / 6), Qt::AlignLeft | Qt::AlignVCenter, text);
      for (int line = 0; line < 28; ++line) p.fillRect(w / 12, h / 4 + line * (h / 40), w / 2 + (line * 37) % (w / 4), h / 120 + 1, QColor(25, 25, 25));
      p.end();
      image.setDotsPerMeterX(11811);
      image.setDotsPerMeterY(11811);
      return image;
    };
    const QString front = work + "/covers/Front cover.jpg", inside = work + "/covers/inside front.tif";
    const QString scan = work + "/covers/scan 0007.psd", back = work + "/covers/Back.jpg";
    {
      QImageWriter jpg(front, "jpg");
      jpg.setQuality(92);
      require(jpg.write(paint(700, 1000, QColor(240, 200, 60), QColor(160, 30, 30), "FRONT")), "front cover fixture");
      require(TiffWriter::writeImage(inside, paint(700, 1000, QColor(230, 230, 210), QColor(90, 120, 160), "INSIDE FRONT")), "inside cover fixture");
      const QImage psd = paint(700, 1000, QColor(200, 230, 200), QColor(40, 90, 50), "PSD");
      QFile f(scan);
      require(f.open(QIODevice::WriteOnly), "PSD fixture");
      QDataStream s(&f);
      s.setByteOrder(QDataStream::BigEndian);
      f.write("8BPS", 4);
      s << quint16(1);
      f.write(QByteArray(6, 0));
      s << quint16(3) << quint32(psd.height()) << quint32(psd.width()) << quint16(8) << quint16(3);
      s << quint32(0) << quint32(0) << quint32(0) << quint16(0);
      for (int c = 0; c < 3; ++c) {
        for (int y = 0; y < psd.height(); ++y) {
          QByteArray row(psd.width(), 0);
          const auto* line = reinterpret_cast<const QRgb*>(psd.constScanLine(y));
          for (int x = 0; x < psd.width(); ++x) row[x] = char(c == 0 ? qRed(line[x]) : c == 1 ? qGreen(line[x]) : qBlue(line[x]));
          f.write(row);
        }
      }
      QImageWriter backJpg(back, "jpg");
      require(backJpg.write(paint(700, 1000, QColor(60, 60, 90), QColor(10, 10, 20), "BACK")), "back cover fixture");
    }

    // 3. The window and the dialog.
    MainWindow window;
    window.resize(1200, 900);
    window.show();
    window.openProject(path);
    QTest::qWait(300);
    {
      QElapsedTimer t;
      t.start();
      do QTest::qWait(5);
      while (!window.m_interactiveQueue->allProcessed() && t.elapsed() < 60000);
    }
    require(window.m_comicBookAction && window.m_comicBookAction->isEnabled(), "Tools > Create comic book file missing or disabled");
    require(window.m_comicBook.isDefault(), "a project without comic settings read some");
    // An existing project gets no <comic-book> element while nothing is set.
    require(window.saveProjectWithFeedback(window.m_projectFile), "first save failed");
    auto projectXml = [&] {
      QFile f(path);
      f.open(QIODevice::ReadOnly);
      QDomDocument doc;
      doc.setContent(&f);
      return doc;
    };
    require(projectXml().documentElement().namedItem("comic-book").isNull(), "a comic-book element was written with default settings");

    require(window.m_comicBookAction->shortcut() == QKeySequence("Ctrl+B"), "Ctrl+B is not the comic book shortcut");
    window.activateWindow();
    QTest::qWait(100);
    QTest::keyClick(&window, Qt::Key_B, Qt::ControlModifier);  // Ctrl+B opens the window (1.0.44)
    std::cout << "Ctrl+B opened the comic book window: " << (window.m_comicBookDialog && window.m_comicBookDialog->isVisible() ? "yes" : "no (key not delivered off screen)") << std::endl;
    QTest::qWait(300);
    if (!window.m_comicBookDialog || !window.m_comicBookDialog->isVisible()) window.m_comicBookAction->trigger();  // offscreen focus can swallow keys
    QTest::qWait(300);
    ComicBookDialog* dialog = window.m_comicBookDialog.data();
    require(dialog && dialog->isVisible(), "the comic book window did not open");
    const QStringList pages = window.finishedPageFiles();
    require(pages.size() == 126, "the comic does not see 126 pages");
    require(dialog->m_warning->isVisible() && dialog->m_warningText->text().contains("no finished file"), "no warning about pages without a finished file");
    // Finished pages: gray, colour and black-and-white TIFF at 300 dpi, where the Output stage puts them.
    QVector<QRgb> grays;
    for (int g = 0; g < 256; ++g) grays << qRgb(g, g, g);
    for (int i = 0; i < pages.size(); ++i) {
      const QImage rgb = paint(900, 1350, i % 3 == 1 ? QColor(250, 236, 210) : QColor(245, 245, 245), i % 3 == 1 ? QColor(120, 40, 30) : QColor(70, 70, 70), QString("Page %1").arg(i + 1));
      QImage page;
      if (i % 3 == 0) {
        const QImage gray = rgb.convertToFormat(QImage::Format_Grayscale8);
        page = QImage(gray.size(), QImage::Format_Indexed8);
        page.setColorTable(grays);
        for (int y = 0; y < gray.height(); ++y) memcpy(page.scanLine(y), gray.constScanLine(y), size_t(gray.width()));
      } else if (i % 3 == 1) {
        page = rgb;
      } else {
        page = rgb.convertToFormat(QImage::Format_Mono, Qt::ThresholdDither);
      }
      page.setDotsPerMeterX(11811);
      page.setDotsPerMeterY(11811);
      QDir().mkpath(QFileInfo(pages[i]).absolutePath());
      require(TiffWriter::writeImage(pages[i], page), "page fixture");
    }
    dialog->refreshPagesState();
    std::cout << "warning after the pages exist: " << dialog->m_warningText->text().toStdString() << std::endl;
    require(!dialog->m_warningText->text().contains("no finished file"), "pages still reported missing");

    // Drops: several files on the row, Undo, several on one slot, tiles dragged onto each other.
    auto dropFiles = [&](QWidget* target, const QStringList& files) {
      QMimeData mime;
      QList<QUrl> urls;
      for (const QString& f : files) urls << QUrl::fromLocalFile(f);
      mime.setUrls(urls);
      const QPoint at = target->rect().center();
      QDragEnterEvent enter(at, Qt::CopyAction | Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(target, &enter);
      require(enter.isAccepted(), "a cover drop was refused");
      QDropEvent drop(QPointF(at), Qt::CopyAction | Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(target, &drop);
    };
    auto dragTile = [&](int from, QWidget* target) {
      QMimeData mime;
      mime.setData("application/x-sta-comic-cover-slot", QByteArray::number(from));
      const QPoint at = target->rect().center();
      QDragEnterEvent enter(at, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(target, &enter);
      require(enter.isAccepted(), "a cover tile drag was refused");
      QDropEvent drop(QPointF(at), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(target, &drop);
    };
    auto tile = [&](const char* code) {
      QWidget* w = dialog->findChild<QWidget*>(QString("coverTile-") + code);
      require(w, "cover tile missing");
      return w;
    };
    QWidget* row = dialog->findChild<QWidget*>("comicCoverRow");
    require(row, "cover row missing");
    const std::array<QString, comic::kSlots> expected{front, inside, scan, back};
    auto covers = [&] { return dialog->settings().covers; };
    dropFiles(row, {back, scan, inside, front});
    std::cout << "assigned: " << dialog->assignmentText().toStdString() << std::endl;
    require(covers() == expected, "four files dropped on the row went to the wrong slots");
    require(dialog->m_assigned->isVisible(), "the assignment note is not shown");
    dialog->undoCovers();
    require(covers() == none, "Undo did not restore the empty slots");
    dropFiles(tile("ibc"), {front, back, inside, scan});
    require(covers() == expected, "several files dropped on one slot were not sorted by name");
    dragTile(BC, tile("ibc"));
    require(covers()[IBC] == back && covers()[BC] == scan, "dragging a cover onto another did not swap them");
    dragTile(IBC, tile("bc"));
    require(covers() == expected, "swapping back failed");
    dialog->setCoverFile(IBC, QString());
    dragTile(BC, tile("ibc"));
    require(covers()[IBC] == back && covers()[BC].isEmpty(), "dragging a cover onto an empty slot did not move it");
    dragTile(IBC, tile("bc"));
    dropFiles(tile("ibc"), {scan});
    require(covers() == expected, "one file dropped on a slot did not go into that slot");
    {
      // 1.0.57: two unnamed files dropped on the front cover fill front and inner front, not front and back.
      const QString second = QFileInfo(scan).dir().filePath("page-002.jpg");
      QFile::remove(second);
      require(QFile::copy(back, second), "second cover fixture");  // a real JPG under a name without a telling word
      for (int s = 0; s < comic::kSlots; ++s) dialog->setCoverFile(s, QString());
      dropFiles(tile("fc"), {second, scan});
      std::cout << "two files on the front cover: " << dialog->assignmentText().toStdString() << std::endl;
      require(covers()[FC] == second && covers()[IFC] == scan && covers()[IBC].isEmpty() && covers()[BC].isEmpty(),
              "two files dropped on the front cover did not fill front and inner front");
      for (int s = 0; s < comic::kSlots; ++s) dialog->setCoverFile(s, expected[size_t(s)]);
      require(covers() == expected, "covers not restored");
    }
    require(window.m_comicBook.covers == expected, "the project does not hold the covers");
    const QString shots = qEnvironmentVariable("STA_COMIC_SHOTS");

    // Double-click opens a cover in its program; holding the mouse button shows it large.
    {
      QStringList opened;
      dialog->m_openFile = [&](const QString& file) { opened << file; };
      QTest::mouseDClick(tile("fc"), Qt::LeftButton, Qt::NoModifier, tile("fc")->rect().center());
      QTest::qWait(50);
      require(opened == QStringList{front}, "double-click did not open the front cover");
      QTest::mousePress(tile("ibc"), Qt::LeftButton, Qt::NoModifier, tile("ibc")->rect().center());
      QTest::qWait(600);
      QLabel* big = dialog->m_coverPreview;
      require(big && big->isVisible(), "holding the mouse button on a cover shows no preview");
      const QSize shown = big->pixmap().deviceIndependentSize().toSize();
      std::cout << "cover preview " << shown.width() << "x" << shown.height() << " on a screen of " << big->screen()->availableGeometry().height() << " px" << std::endl;
      require(shown.height() > 300 && shown.height() <= big->screen()->availableGeometry().height(), "the cover preview has the wrong size");
      QTest::mouseRelease(tile("ibc"), Qt::LeftButton, Qt::NoModifier, tile("ibc")->rect().center());
      QTest::qWait(50);
      require(!big->isVisible(), "the cover preview stays after the mouse button is released");
      require(covers() == expected, "holding a cover changed the covers");
      dialog->m_openFile = nullptr;
    }

    // A large cover fills most of the screen while held (1.0.40 cut it at two thirds).
    {
      const QString bigCover = work + "/covers/big front.jpg";
      require(paint(1600, 2400, QColor(240, 200, 60), QColor(160, 30, 30), "BIG").save(bigCover, "jpg", 85), "big cover fixture");
      dialog->setCoverFile(FC, bigCover);
      QTest::mousePress(tile("fc"), Qt::LeftButton, Qt::NoModifier, tile("fc")->rect().center());
      QTest::qWait(600);
      QLabel* big = dialog->m_coverPreview;
      const int screenH = big->screen()->availableGeometry().height();
      const QSize picture = big->pixmap().deviceIndependentSize().toSize();
      std::cout << "large cover preview: window " << big->width() << "x" << big->height() << ", picture " << picture.width() << "x" << picture.height()
                << ", screen " << screenH << " px" << std::endl;
      require(big->isVisible() && picture.height() > screenH * 2 / 3 + 10 && big->height() >= picture.height() && big->width() >= picture.width(),
              "a large cover preview is cut off or smaller than two thirds of the screen");
      QTest::mouseRelease(tile("fc"), Qt::LeftButton, Qt::NoModifier, tile("fc")->rect().center());
      QTest::qWait(50);
      dialog->setCoverFile(FC, front);
      require(covers() == expected, "restoring the front cover failed");
    }

    // The comic book file: a name pattern and a folder; the project's own folder is stored as empty.
    {
      require(dialog->m_filePattern->text() == "{project}" && dialog->m_filePreview->text() == "trs.cbr", "default comic file name");
      dialog->m_filePattern->setText("My comic");
      emit dialog->m_filePattern->textEdited("My comic");
      require(dialog->settings().filePattern == "My comic" && dialog->archivePath() == root + "/My comic.cbr", "a typed file name is not used");
      const QString longFolder = QDir::toNativeSeparators(work + "/A long folder name to show the elided display/and another long folder/Big-Book Western v15 n04[1945-08]");
      dialog->m_folder->setPath(longFolder);
      dialog->m_folder->edited(longFolder);
      require(dialog->settings().folder == QDir::fromNativeSeparators(longFolder) && dialog->archivePath() == QDir::fromNativeSeparators(longFolder) + "/My comic.cbr",
              "a typed folder is not used");
      std::cout << "folder shown as: " << dialog->m_folder->text().toStdString() << std::endl;
      require(dialog->m_folder->text().contains(QChar(0x2026)) && dialog->m_folder->path() == longFolder && dialog->m_folder->toolTip() == longFolder,
              "a long folder is not shown shortened in the middle");
      dialog->m_folder->edited(QDir::toNativeSeparators(root));
      require(dialog->settings().folder.isEmpty(), "the project's own folder is not stored as the default");
      // Codes ▾ lists the codes with their values and adds one; an unknown code is named; Reset.
      QMenu* codesMenu = dialog->m_fileCodes->menu();
      emit codesMenu->aboutToShow();
      QAction* seriesCode = nullptr;
      QStringList shownCodes;
      for (QAction* a : codesMenu->actions()) {
        shownCodes << a->text().section('\t', 0, 0);
        if (a->text().startsWith("{series}\t")) seriesCode = a;
      }
      std::cout << "codes: " << shownCodes.join(" ").toStdString() << "; {series} shows " << (seriesCode ? seriesCode->text().section('\t', 1).toStdString() : std::string("?")) << std::endl;
      require(seriesCode && seriesCode->text().endsWith("\ttrs") && shownCodes.contains("{number:2}") && !shownCodes.contains("{n}"),
              "the Codes menu of the file name is wrong");
      dialog->m_filePattern->setCursorPosition(dialog->m_filePattern->text().size());
      dialog->m_filePattern->insert(" - ");
      emit dialog->m_filePattern->textEdited(dialog->m_filePattern->text());
      seriesCode->trigger();
      require(dialog->settings().filePattern == "My comic - {series}" && dialog->m_filePreview->text() == "My comic - trs.cbr", "a code from the menu is not added");
      dialog->m_filePattern->setText("{project} {pubisher}");
      emit dialog->m_filePattern->textEdited(dialog->m_filePattern->text());
      require(dialog->m_fileWarnings->isVisible() && dialog->m_fileWarnings->text().contains("{pubisher}"), "an unknown code is not named");
      for (QToolButton* b : dialog->findChildren<QToolButton*>()) {
        if (b->text() == "Reset" && b->parentWidget() == dialog->m_filePattern->parentWidget() && dialog->m_filePattern->geometry().top() - 6 < b->geometry().top()
            && b->geometry().top() < dialog->m_filePattern->geometry().bottom()) {
          b->click();
        }
      }
      require(dialog->settings().filePattern == "{project}" && !dialog->m_fileWarnings->isVisible(), "Reset did not bring back the file name pattern");
      emit dialog->m_innerCodes->menu()->aboutToShow();
      bool innerHasN = false;
      for (QAction* a : dialog->m_innerCodes->menu()->actions()) innerHasN |= a->text().startsWith("{n}\t");
      require(innerHasN, "the Codes menu of the files inside lacks {n}");
    }

    // Defaults for new projects: save, STA's original, back to mine.
    {
      QLineEdit* publisher = dialog->findChild<QLineEdit*>("comicInfoPublisher");
      require(publisher != nullptr, "publisher field missing");
      publisher->setText("Popular Publications");
      emit publisher->textEdited(publisher->text());
      dialog->m_filePattern->setText("{series} v{volume} n{number:2} [{year}-{month}]");
      emit dialog->m_filePattern->textEdited(dialog->m_filePattern->text());
      const QList<QAction*> actions = dialog->m_defaults->menu()->actions();
      require(actions.size() == 4, "Defaults menu");
      actions[0]->trigger();
      const comic::Settings mine = comic::loadDefaults();
      require(mine.filePattern == "{series} v{volume} n{number:2} [{year}-{month}]" && mine.publisher == "Popular Publications" && mine.pattern == dialog->settings().pattern,
              "Save as default did not store the patterns and publisher");
      actions[3]->trigger();
      require(dialog->settings().filePattern == "{project}" && dialog->settings().pattern == "{project} {n}{cover}" && dialog->settings().covers == expected,
              "STA's original settings are wrong or touched the covers");
      actions[1]->trigger();
      require(dialog->settings().filePattern == mine.filePattern && dialog->settings().covers == expected, "Reset to my defaults is wrong");
      const comic::Settings fresh = comic::withDefaults(comic::Settings(), comic::loadDefaults());
      require(fresh.filePattern == mine.filePattern && fresh.publisher == "Popular Publications" && fresh.covers == comic::Settings().covers,
              "a new project does not start with the defaults");
      std::cout << "defaults ok; file name with them: " << dialog->m_filePreview->text().toStdString() << std::endl;
      // 1.0.42: three-digit padding, Folder above Name, Edit to the image editor, readable hints.
      comic::Settings many;
      many.volume = "7";
      many.number = "112";
      require(comic::expandPattern("v{volume:3} n{number:3}", many, "x", false).text == "v007 n112", "padding with three digits");
      require(dialog->m_folder->mapTo(dialog, QPoint(0, 0)).y() < dialog->m_filePattern->mapTo(dialog, QPoint(0, 0)).y(), "Folder is not above Name");
      QStringList edited;
      dialog->m_editFile = [&](const QString& file) { edited << file; };
      dialog->editCover(BC);
      dialog->m_editFile = nullptr;
      require(edited == QStringList{back}, "Edit does not open the back cover");
      const QColor hint = QApplication::palette().color(QPalette::PlaceholderText);
      std::cout << "placeholder text " << hint.name().toStdString() << std::endl;
      require(hint.lightness() > 120, "placeholder text is too dark on the dark scheme");

      // 1.0.43: spaces in the files inside, and covers converted to the project's DPI.
      comic::Settings sp;
      sp.spaces = 1;
      require(comic::entryName(sp, "Big Book", 1, FC) == "BigBook001fc.jpg", "spaces removed");
      sp.spaces = 2;
      require(comic::entryName(sp, "Big Book", 1, FC) == "Big_Book_001_fc.jpg", "spaces as _");
      sp.spaces = 3;
      sp.pattern = "{project} - {n}";
      require(comic::entryName(sp, "Big Book", 3, -1) == "Big-Book-003.jpg", "spaces as - without doubled separators");
      dialog->m_spaces->setCurrentIndex(2);
      emit dialog->m_spaces->activated(2);
      require(dialog->settings().spaces == 2 && !dialog->m_preview->text().contains(' '), "the Spaces choice does not reach the preview");
      std::cout << "spaces as _: " << dialog->m_preview->text().section('\n', 0, 0).toStdString() << std::endl;
      dialog->m_spaces->setCurrentIndex(0);
      emit dialog->m_spaces->activated(0);
      const int projectDpi = window.m_comicBookDialog && dialog->m_ctx.projectDpi ? dialog->m_ctx.projectDpi() : 0;
      std::cout << "project DPI " << projectDpi << std::endl;
      require(projectDpi > 0, "no project DPI");
      QImage hi = paint(1200, 1800, QColor(200, 60, 60), QColor(40, 40, 120), "600 DPI");
      const int dpm600 = int(std::lround(600 / 0.0254));
      hi.setDotsPerMeterX(dpm600);
      hi.setDotsPerMeterY(dpm600);
      const QString hiTif = work + "/covers/hi front.tif", hiJpg = work + "/covers/hi back.jpg";
      require(TiffWriter::writeImage(hiTif, hi) && hi.save(hiJpg, "jpg", 90), "600 dpi cover fixtures");
      require(comic::statedDpi(hiTif) == 600 && comic::statedDpi(hiJpg) == 600, "fixture DPI not read back");
      dialog->setCoverFile(FC, hiJpg);
      dialog->m_projectDpi->setChecked(true);
      {
        QString error;
        const ComicExportJob dpiJob = dialog->buildJob(true, &error);
        require(error.isEmpty() && dpiJob.projectDpi == projectDpi && !dpiJob.entries[0].copyAsIs && dpiJob.entries[0].source == hiJpg,
                "a 600 dpi JPG cover is copied as is although it must be converted");
      }
      dialog->m_projectDpi->setChecked(false);
      {
        QString error;
        require(dialog->buildJob(true, &error).entries[0].copyAsIs, "with the option off a JPG cover is copied as is");
      }
      dialog->setCoverFile(FC, front);
      require(covers() == expected, "restoring the front cover after the DPI check failed");
      ComicExportJob dpiJob;
      dpiJob.makeArchive = false;
      dpiJob.jpgFolder = work + "/dpi";
      dpiJob.projectDpi = 300;
      dpiJob.jpeg.toProjectDpi = true;
      for (const auto& [source, name] : std::vector<std::pair<QString, QString>>{{hiTif, "tif.jpg"}, {hiJpg, "jpg.jpg"}}) {
        ComicExportJob::Entry e;
        e.source = source;
        e.name = name;
        e.slot = FC;
        dpiJob.entries.push_back(e);
      }
      std::atomic<bool> stop{false};
      const ComicExportResult dr = ComicBookExport::run(dpiJob, stop, [](int, int, int, const QString&) {});
      require(dr.ok, "DPI conversion export failed: " + dr.error.toStdString());
      for (const char* n : {"tif.jpg", "jpg.jpg"}) {
        const QImage out(work + "/dpi/" + n);
        QFile jf(work + "/dpi/" + n);
        jf.open(QIODevice::ReadOnly);
        const QByteArray bytes = jf.readAll();
        const int density = (uchar(bytes[14]) << 8) | uchar(bytes[15]);
        std::cout << "600 dpi " << n << " -> " << out.width() << "x" << out.height() << " at " << density << " dpi" << std::endl;
        require(out.width() == 600 && out.height() == 900 && density == 300, std::string("a 600 dpi cover was not converted to 300 dpi: ") + n);
      }
      // Back to STA's original for the rest of the check, and no saved defaults left behind.
      actions[3]->trigger();
      publisher->setText(QString());
      emit publisher->textEdited(QString());
      QSettings().remove("comicBook/defaults");
    }

    // The window cannot get smaller than its content: no horizontal scrolling, no clipping.
    {
      dialog->resize(300, 200);
      QTest::qWait(150);
      const int contentMin = dialog->m_content->layout()->totalMinimumSize().width();
      if (!shots.isEmpty() && QDir().mkpath(shots)) dialog->grab().save(shots + "/comic-minimum.png");
      std::cout << "window " << dialog->width() << "x" << dialog->height() << ", minimum " << dialog->minimumWidth() << "x" << dialog->minimumHeight()
                << ", content needs " << contentMin << " wide, viewport " << dialog->m_scroll->viewport()->width() << std::endl;
      require(dialog->m_scroll->horizontalScrollBarPolicy() == Qt::ScrollBarAlwaysOff, "horizontal scrolling");
      require(dialog->m_scroll->viewport()->width() >= contentMin, "the content is clipped at the right");
      const int before = dialog->minimumHeight();
      dialog->m_more->setChecked(true);
      QTest::qWait(150);
      const int screenH = dialog->screen()->availableGeometry().height();
      std::cout << "with More options: minimum height " << before << " -> " << dialog->minimumHeight() << " (screen " << screenH << ")" << std::endl;
      require(dialog->minimumHeight() > before || dialog->minimumHeight() >= screenH - 200, "the window does not grow with More options");
      require(dialog->height() >= dialog->minimumHeight(), "the window is smaller than its minimum");
      dialog->m_more->setChecked(false);
      dialog->resize(800, 700);
      QTest::qWait(100);
    }

    // Names with characters outside Latin-1 (an en dash) and inside it (u umlaut).
    comic::Settings named = window.m_comicBook;
    named.pattern = QString::fromUtf8("{project} \u2013 {n}{cover}");
    named.labels[BC] = QString::fromUtf8("r\u00fcck");
    named.keepJpg = true;
    window.m_comicBook = named;
    dialog->hide();
    dialog->show();
    QTest::qWait(200);
    std::cout << "preview:\n" << dialog->previewText().toStdString() << std::endl;
    if (!shots.isEmpty()) {
      QDir().mkpath(shots);
      dialog->grab().save(shots + "/comic-setup.png");
    }
    QStringList names;
    {
      QString error;
      const ComicExportJob job = dialog->buildJob(true, &error);
      require(error.isEmpty(), "buildJob: " + error.toStdString());
      for (const auto& e : job.entries) names << e.name;
      require(names.size() == 130, "130 files expected");
      require(names.first() == QString::fromUtf8("trs \u2013 001 fc.jpg") && names[1] == QString::fromUtf8("trs \u2013 002 ifc.jpg"), "cover names");
      require(names[2] == QString::fromUtf8("trs \u2013 003.jpg") && names[127] == QString::fromUtf8("trs \u2013 128.jpg"), "page names");
      require(names[128] == QString::fromUtf8("trs \u2013 129 ibc.jpg") && names[129] == QString::fromUtf8("trs \u2013 130 r\u00fcck.jpg"), "back cover names");
      require(job.entries[0].copyAsIs && !job.entries[1].copyAsIs && !job.entries[128].copyAsIs && job.entries[129].copyAsIs, "JPG covers copied, others converted");
    }

    // Answers the questions the export asks (pages not up to date, replace) with Yes.
    QStringList questions, warnings;
    QTimer answer;
    QObject::connect(&answer, &QTimer::timeout, [&] {
      auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      if (!box) return;
      if (QAbstractButton* yes = box->button(QMessageBox::Yes)) {
        questions << box->text();
        yes->click();
      } else {
        warnings << box->text();
        box->accept();
      }
    });
    answer.start(30);
    auto exportNow = [&](bool archive) {
      dialog->startExport(archive);
      if (!shots.isEmpty() && !QFileInfo::exists(shots + "/comic-progress.png")) dialog->grab().save(shots + "/comic-progress.png");
      QElapsedTimer t;
      t.start();
      while (dialog->exportRunning() && t.elapsed() < 120000) QTest::qWait(20);
      QTest::qWait(100);
      require(!dialog->exportRunning(), "the export did not finish");
      require(warnings.isEmpty(), "export warning: " + warnings.join(" | ").toStdString());
      require(dialog->m_stack->currentIndex() == 2, "the finished page is not shown");
      if (!shots.isEmpty() && !QFileInfo::exists(shots + "/comic-done.png")) dialog->grab().save(shots + "/comic-done.png");
      {
        // Show in Explorer selects the file (1.0.45; 1.0.39 to 1.0.44 opened Documents for paths with spaces).
        QString program, arguments;
        explorer::setLaunchHookForChecks([&](const QString& p, const QString& a) { program = p; arguments = a; });
        dialog->findChild<QPushButton*>("comicShowInExplorer")->click();
        explorer::setLaunchHookForChecks(nullptr);
        const QString done = dialog->m_donePathValue;
        if (QFileInfo(done).isFile()) require(program == "explorer.exe" && arguments == explorer::selectArguments(done), "Show in Explorer does not select the comic book file");
        else require(program.isEmpty() && arguments == QUrl::fromLocalFile(done).toString(), "Show in Explorer does not open the JPG folder");
      }
      std::cout << dialog->m_doneTitle->text().toStdString() << ": " << dialog->m_doneDetails->text().replace('\n', " | ").toStdString() << std::endl;
      return dialog->m_donePathValue;
    };
    auto run = [&](const QString& exe, const QStringList& args) {
      QProcess process;
      process.setProcessChannelMode(QProcess::MergedChannels);
      process.start(exe, args);
      if (!process.waitForFinished(180000)) return std::make_pair(-1, QString("did not finish"));
      return std::make_pair(process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -2, QString::fromLocal8Bit(process.readAll()));
    };
    auto readAll = [](const QString& file) {
      QFile f(file);
      f.open(QIODevice::ReadOnly);
      return f.readAll();
    };
    auto sameFiles = [&](const QString& folder, const QStringList& wanted, const QString& reference, const char* what) {
      QStringList found = QDir(folder).entryList(QDir::Files, QDir::Name);
      QStringList sortedWanted = wanted;
      sortedWanted.sort();
      found.sort();
      if (found != sortedWanted) {
        std::cout << what << ": " << found.size() << " files, first " << (found.isEmpty() ? std::string() : found.first().toStdString()) << std::endl;
        require(false, std::string(what) + ": names differ");
      }
      for (const QString& name : wanted) {
        if (name == "ComicInfo.xml") continue;
        require(readAll(folder + "/" + name) == readAll(reference + "/" + name), std::string(what) + ": bytes differ in " + name.toStdString());
      }
    };
    struct JpegInfo {
      int components = 0, sampling = 0, unit = -1, density = 0;
      bool progressive = false;
    };
    auto jpegInfo = [](const QByteArray& b) {
      JpegInfo j;
      if (b.size() > 18 && b.mid(6, 4) == "JFIF") {
        j.unit = uchar(b[13]);
        j.density = (uchar(b[14]) << 8) | uchar(b[15]);
      }
      for (int i = 2; i + 12 < b.size();) {
        if (uchar(b[i]) != 0xFF) { ++i; continue; }
        const int marker = uchar(b[i + 1]);
        if (marker == 0xC0 || marker == 0xC1 || marker == 0xC2) {
          j.progressive = marker == 0xC2;
          j.components = uchar(b[i + 9]);
          j.sampling = uchar(b[i + 11]);
          break;
        }
        i += 2 + ((uchar(b[i + 2]) << 8) | uchar(b[i + 3]));
      }
      return j;
    };
    const QString rarExe = "C:/Program Files/WinRAR/Rar.exe", unrarExe = "C:/Program Files/WinRAR/UnRAR.exe", tarExe = "C:/Windows/System32/tar.exe";

    // CBR, JPG files kept.
    const QString cbr = exportNow(true);
    require(cbr == root + "/trs.cbr", "the CBR is not next to the project, named after it: " + cbr.toStdString());
    require(!questions.isEmpty() && questions.first().contains("not up to date"), "no question about pages that are not up to date");
    const QString kept = root + "/trs jpg";
    require(QDir(kept).entryList(QDir::Files).size() == 130, "the kept JPG folder does not hold 130 files");
    require(readAll(cbr).startsWith(QByteArray("Rar!\x1a\x07\x00", 7)), "not a RAR 4 file");
    require(readAll(kept + "/" + names[0]) == readAll(front) && readAll(kept + "/" + names[129]) == readAll(back), "JPG covers were not copied byte for byte");
    {
      const JpegInfo gray = jpegInfo(readAll(kept + "/" + names[2])), color = jpegInfo(readAll(kept + "/" + names[3])), mono = jpegInfo(readAll(kept + "/" + names[4]));
      const JpegInfo tiffCover = jpegInfo(readAll(kept + "/" + names[1])), psdCover = jpegInfo(readAll(kept + "/" + names[128]));
      std::cout << "JPG components gray " << gray.components << ", colour " << color.components << " sampling 0x" << std::hex << color.sampling << std::dec
                << ", black-and-white " << mono.components << ", TIFF cover " << tiffCover.components << ", PSD cover " << psdCover.components
                << "; dpi " << gray.density << " unit " << gray.unit << ", progressive " << color.progressive << std::endl;
      require(gray.components == 1 && mono.components == 1, "grayscale pages are not grayscale JPG");
      require(color.components == 3 && color.sampling == 0x22 && !color.progressive, "colour pages are not 4:2:0 baseline (Reading copy)");
      require(tiffCover.components == 3 && psdCover.components == 3, "TIFF or PSD cover not converted to colour JPG");
      require(gray.unit == 1 && gray.density == 300, "the DPI was not kept");
      require(psdCover.unit == 0, "a PSD without a resolution got a made-up DPI (Qt's 96 dpi default)");
      const QImage decoded(kept + "/" + names[3]);
      require(decoded.width() == 900 && decoded.height() == 1350, "converted page has the wrong size");
    }
    {
      const auto test = run(rarExe, {"t", "-idq", QDir::toNativeSeparators(cbr)});
      std::cout << "Rar.exe t: exit " << test.first << " " << test.second.trimmed().toStdString() << std::endl;
      require(test.first == 0, "WinRAR's test of the CBR failed");
      const QString out = work + "/unrar";
      QDir().mkpath(out);
      const auto x = run(unrarExe, {"x", "-y", "-idq", QDir::toNativeSeparators(cbr), QDir::toNativeSeparators(out) + "\\"});
      require(x.first == 0, "UnRAR could not extract the CBR: " + x.second.toStdString());
      sameFiles(out, names, kept, "UnRAR");
      const QString viaTar = work + "/tar-cbr";
      QDir().mkpath(viaTar);
      const auto t = run(tarExe, {"-xf", QDir::toNativeSeparators(cbr), "-C", QDir::toNativeSeparators(viaTar)});
      require(t.first == 0, "tar (libarchive) could not extract the CBR: " + t.second.toStdString());
      sameFiles(viaTar, names, kept, "tar on the CBR");
    }
    std::cout << "CBR checked with Rar.exe t, UnRAR and tar" << std::endl;

    // Huffman tables are fitted to the image (not libjpeg's standard ones), and the files match
    // IrfanView's at the same settings byte for byte (when IrfanView is installed; it runs with
    // its own settings file in the check folder, never the user's).
    {
      auto standardAcLuma = [](const QByteArray& b) {
        static const QByteArray standard("\x00\x02\x01\x03\x03\x02\x04\x03\x05\x05\x04\x04\x00\x00\x01\x7d", 16);
        for (int i = 2; i + 4 < b.size();) {
          if (uchar(b[i]) != 0xFF) return false;
          const int marker = uchar(b[i + 1]), length = (uchar(b[i + 2]) << 8) | uchar(b[i + 3]);
          if (marker == 0xDA) return false;
          if (marker == 0xC4) {
            for (int j = i + 4; j + 17 <= i + 2 + length;) {
              const QByteArray bits = b.mid(j + 1, 16);
              int count = 0;
              for (char c : bits) count += uchar(c);
              if (uchar(b[j]) == 0x10) return bits == standard;
              j += 17 + count;
            }
          }
          i += 2 + length;
        }
        return false;
      };
      require(!standardAcLuma(readAll(kept + "/" + names[2])) && !standardAcLuma(readAll(kept + "/" + names[3])), "JPG files use libjpeg's standard Huffman tables");
      const QString irfan = "C:/Program Files/IrfanView/i_view64.exe";
      if (!QFileInfo::exists(irfan)) {
        std::cout << "IrfanView not installed: byte comparison skipped" << std::endl;
      } else {
        const QString ini = work + "/irfan-ini", out = work + "/irfan";
        QDir().mkpath(ini);
        QDir().mkpath(out);
        {
          QFile f(ini + "/i_view64.ini");
          require(f.open(QIODevice::WriteOnly), "IrfanView settings file");
          f.write("[JPEG]\r\nSave Quality=80\r\nSave Progressive=0\r\nSave Grayscale=0\r\nNoSampling=0\r\n");
        }
        const std::vector<std::pair<QString, int>> sources{{pages[0], 2}, {pages[1], 3}, {pages[2], 4}, {inside, 1}, {scan, 128}};
        for (const auto& [source, entry] : sources) {
          const QString target = out + "/" + QFileInfo(names[entry]).completeBaseName() + ".jpg";
          QProcess process;
          process.setProgram(irfan);
          process.setNativeArguments(QString("\"%1\" /ini=\"%2\\\" /jpgq=80 /convert=\"%3\"")
                                         .arg(QDir::toNativeSeparators(source), QDir::toNativeSeparators(ini), QDir::toNativeSeparators(target)));
          process.start();
          require(process.waitForFinished(60000) && QFileInfo::exists(target), "IrfanView did not convert " + QFileInfo(source).fileName().toStdString());
          // IrfanView copies "Exif" from some TIFFs (for STA's 1-bit pages: 2 KB from the start of
          // the file, image data, as the TIFF has no EXIF). Compare without APP1..APP15 and COM.
          auto withoutMetadata = [](const QByteArray& b) {
            QByteArray out = b.left(2);
            int i = 2;
            while (i + 4 <= b.size() && uchar(b[i]) == 0xFF) {
              const int marker = uchar(b[i + 1]), length = (uchar(b[i + 2]) << 8) | uchar(b[i + 3]);
              if (marker == 0xDA) break;
              if (!((marker >= 0xE1 && marker <= 0xEF) || marker == 0xFE)) out += b.mid(i, 2 + length);
              i += 2 + length;
            }
            return out + b.mid(i);
          };
          const QByteArray ours = readAll(kept + "/" + names[entry]), theirs = readAll(target);
          const bool identical = ours == theirs, sameCoding = withoutMetadata(ours) == withoutMetadata(theirs);
          std::cout << "IrfanView " << QFileInfo(source).fileName().toStdString() << ": STA " << ours.size() << " bytes, IrfanView " << theirs.size()
                    << (identical ? ", identical" : sameCoding ? ", identical apart from IrfanView's metadata block" : ", DIFFERENT") << std::endl;
          require(withoutMetadata(ours) == ours, "STA's JPG holds a metadata block");
          require(sameCoding, "STA's JPG differs from IrfanView's for " + QFileInfo(source).fileName().toStdString());
        }
      }
    }

    // CBZ with ComicInfo.xml, no JPG files kept.
    dialog->m_stack->setCurrentIndex(0);
    dialog->m_cbz->click();
    dialog->m_keepJpg->setChecked(false);
    dialog->m_comicInfo->setChecked(true);
    require(dialog->settings().cbz && !dialog->settings().keepJpg && dialog->settings().comicInfo, "the CBZ settings did not apply");
    require(QDir().rename(kept, work + "/kept-from-cbr"), "could not move the kept JPG folder aside");
    const QString keptCbr = work + "/kept-from-cbr";
    const QString cbz = exportNow(true);
    require(cbz == root + "/trs.cbz" && readAll(cbz).startsWith("PK\x03\x04"), "not a ZIP file next to the project");
    require(!QFileInfo::exists(kept), "JPG files were kept although Keep was off");
    require(QDir(root).entryList({".sta-comic-*"}, QDir::Dirs | QDir::Hidden).isEmpty(), "the temporary JPG folder was left behind");
    {
      const QString viaTar = work + "/tar-cbz";
      QDir().mkpath(viaTar);
      const auto t = run(tarExe, {"-xf", QDir::toNativeSeparators(cbz), "-C", QDir::toNativeSeparators(viaTar)});
      require(t.first == 0, "tar could not extract the CBZ: " + t.second.toStdString());
      QStringList withInfo = names;
      withInfo << "ComicInfo.xml";
      sameFiles(viaTar, withInfo, keptCbr, "tar on the CBZ");
      QFile info(viaTar + "/ComicInfo.xml");
      info.open(QIODevice::ReadOnly);
      QDomDocument doc;
      require(bool(doc.setContent(&info)), "ComicInfo.xml is not XML");
      const QDomElement top = doc.documentElement();
      require(top.tagName() == "ComicInfo" && top.firstChildElement("PageCount").text() == "130", "ComicInfo.xml page count");
      QStringList types;
      for (QDomElement p = top.firstChildElement("Pages").firstChildElement("Page"); !p.isNull(); p = p.nextSiblingElement("Page")) types << p.attribute("Image") + ":" + p.attribute("Type");
      std::cout << "ComicInfo pages: " << types.join(", ").toStdString() << ", series " << top.firstChildElement("Series").text().toStdString() << std::endl;
      require(types == QStringList({"0:FrontCover", "1:InnerCover", "128:InnerCover", "129:BackCover"}), "ComicInfo.xml cover pages");
      const QString shellOut = work + "/dotnet-cbz";
      const auto z = run("powershell.exe", {"-NoProfile", "-Command", QString("Add-Type -AssemblyName System.IO.Compression.FileSystem; [IO.Compression.ZipFile]::ExtractToDirectory('%1','%2')").arg(QDir::toNativeSeparators(cbz), QDir::toNativeSeparators(shellOut))});
      require(z.first == 0, ".NET could not extract the CBZ: " + z.second.toStdString());
      sameFiles(shellOut, withInfo, keptCbr, ".NET ZipFile on the CBZ");
    }
    std::cout << "CBZ checked with tar and .NET ZipFile" << std::endl;

    // Convert to JPG only: a folder, no comic file.
    dialog->m_stack->setCurrentIndex(0);
    const QString jpgOnly = exportNow(false);
    require(jpgOnly == root + "/trs jpg" && QDir(jpgOnly).entryList(QDir::Files).size() == 130, "Convert to JPG only did not make the folder");
    sameFiles(jpgOnly, names, keptCbr, "JPG only");

    // Cancel: nothing half-written stays.
    dialog->m_stack->setCurrentIndex(0);
    comic::Settings cancelled = dialog->settings();
    cancelled.folder = work;
    cancelled.filePattern = "cancelled";
    cancelled.cbz = false;
    window.m_comicBook = cancelled;
    dialog->hide();
    dialog->show();
    QTest::qWait(100);
    dialog->startExport(true);
    QTest::qWait(1);
    dialog->m_export->cancel();
    {
      QElapsedTimer t;
      t.start();
      while (dialog->exportRunning() && t.elapsed() < 60000) QTest::qWait(20);
      QTest::qWait(100);
    }
    const bool finishedAnyway = dialog->m_stack->currentIndex() == 2;
    std::cout << "cancel: " << (finishedAnyway ? "finished before the cancel arrived" : "stopped") << std::endl;
    if (!finishedAnyway) {
      require(!QFileInfo::exists(work + "/cancelled.cbr") && !QFileInfo::exists(work + "/cancelled.cbr.part"), "a cancelled export left a file");
      require(QDir(work).entryList({".sta-comic-*"}, QDir::Dirs | QDir::Hidden).isEmpty(), "a cancelled export left its temporary folder");
    }
    answer.stop();
    if (!shots.isEmpty()) {
      dialog->m_stack->setCurrentIndex(0);
      dialog->m_more->setChecked(true);
      QTest::qWait(100);
      dialog->grab().save(shots + "/comic-setup-cbz.png");
    }

    // The settings are kept in the project file and come back on reopening.
    const comic::Settings saved = window.m_comicBook;
    require(window.saveProjectWithFeedback(window.m_projectFile), "save failed");
    {
      const QDomDocument doc = projectXml();  // the element needs its document alive
      const QDomElement el = doc.documentElement().namedItem("comic-book").toElement();
      require(!el.isNull(), "no comic-book element in the project file");
      QString text;
      QTextStream stream(&text);
      el.save(stream, 1);
      std::cout << text.toStdString();
    }
    window.closeProjectWithoutSaving();
    QTest::qWait(200);
    {
      MainWindow again;
      again.show();
      again.openProject(path);
      QTest::qWait(300);
      require(again.m_comicBook == saved, "the comic settings did not come back from the project file");
      require(!again.collectProjectInfo().unsaved, "a reopened project with comic settings reports unsaved changes");
      {
        // 1.0.59: Process pages runs in the background and the comic book window stays open.
        again.m_comicBookAction->trigger();
        QTest::qWait(300);
        ComicBookDialog* box = again.m_comicBookDialog.data();
        require(box && box->isVisible(), "the comic book window did not open again");
        box->refreshPagesState();
        const int before = box->m_notCurrent;
        require(before > 2 && box->m_warning->isVisible(), "no pages to process for the background check");
        auto* process = box->findChild<QPushButton*>("comicProcessPages");
        require(process, "Process pages button missing");
        process->click();
        QTest::qWait(50);
        require(box->isVisible() && box->processingRunning(), "Process pages closed the window or did not start");
        require(!box->m_create->isEnabled() && !box->m_jpgOnly->isEnabled(), "export buttons stay on while pages are processed");
        require(!again.isBatchProcessingInProgress(), "Process pages started the batch in the main window");
        QElapsedTimer timer;
        timer.start();
        while (again.m_comicDone < 2 && timer.elapsed() < 180000) QTest::qWait(50);
        require(again.m_comicDone >= 2, "background processing made no progress");
        std::cout << "background processing: " << box->m_warningText->text().toStdString() << std::endl;
        require(box->m_warningText->text().contains(QString(" of %1 done").arg(before)), "no progress in the warning");
        process->click();  // Stop
        timer.restart();
        while (box->processingRunning() && timer.elapsed() < 120000) QTest::qWait(50);
        require(!box->processingRunning() && box->isVisible(), "Stop did not end the processing");
        require(box->m_notCurrent <= before - 2 && box->m_notCurrent >= 0, "processed pages still count as not up to date");
        require(box->m_create->isEnabled(), "export buttons stay off after processing");
        std::cout << "after Stop: " << box->m_notCurrent << " of " << before << " pages still not up to date; window open" << std::endl;
        box->close();
      }
      again.closeProjectWithoutSaving();
    }
    std::cout << "comic book check ok" << std::endl;
  }
  // Inserting several files before or after a page keeps them in name order (1.0.46: two files
  // inserted before a page came out as page-002, page-001).
  // Drag and drop in the thumbnails (1.0.81). The drag itself cannot run off screen, so the
  // drag events are sent to the list as Qt would: a thumbnail dropped in a gap moves its scan,
  // image files dropped in a gap are inserted there, a drop on a thumbnail or in a sorted list
  // is refused, and the saved project keeps the new order.
  static void thumbnailDragDrop(MainWindow& window,const QString& path){
    auto require=[](bool ok,const std::string& what){if(!ok)throw std::runtime_error(what);};
    const QString dir=QFileInfo(path).absolutePath()+"/dnd-files";QDir(dir).removeRecursively();QDir().mkpath(dir);
    auto make=[&](const QString& name){QImage img(400,600,QImage::Format_RGB32);img.fill(Qt::white);img.setDotsPerMeterX(11811);img.setDotsPerMeterY(11811);require(img.save(dir+"/"+name),"cannot write "+name.toStdString());return dir+"/"+name;};
    const QString f1=make("dnd-001.png"),f2=make("dnd-002.png");
    require(QFileInfo::exists(path),"project file not found: "+path.toStdString());
    window.resize(1200,900);window.show();window.openProject(path);QTest::qWait(300);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer t;t.start();do{QTest::qWait(5);}while(!window.m_interactiveQueue->allProcessed()&&t.elapsed()<30000);QTest::qWait(200);};
    wait();QTest::keyClick(&window,Qt::Key_4,Qt::ControlModifier);wait();
    auto* dd=window.m_thumbDragDrop;require(dd!=nullptr,"drag and drop not set up");
    auto* viewport=window.thumbView->viewport();require(viewport->acceptDrops(),"thumbnail list does not accept drops");
    auto names=[&]{QStringList out;for(const PageInfo& p:window.m_pages->toPageSequence(IMAGE_VIEW))out<<QFileInfo(p.imageId().filePath()).completeBaseName();return out;};
    auto rects=[&]{return window.m_thumbSequence->itemSceneRects();};
    auto toView=[&](const QPointF& scene){window.thumbView->ensureVisible(QRectF(scene,QSizeF(1,1)),0,40);QTest::qWait(20);return QPointF(window.thumbView->mapFromScene(scene));};
    // A point in the gap in front of thumbnail i (single column: between i-1 and i).
    auto gapBefore=[&](int i){const auto r=rects();return QPointF(r[size_t(i)].second.center().x(),(r[size_t(i-1)].second.bottom()+r[size_t(i)].second.top())/2);};
    auto onThumb=[&](int i){return rects()[size_t(i)].second.center();};
    // Gap detection.
    require(!dd->gapAt(onThumb(3)).valid,"a thumbnail counts as a drop place");
    {auto g=dd->gapAt(gapBefore(3));require(g.valid&&g.index==3,"the gap in front of the fourth thumbnail was not found");}
    // 1.0.84: the outer quarter of a thumbnail counts as the gap next to it.
    {const QRectF r=rects()[3].second;
     auto top=dd->gapAt(QPointF(r.center().x(),r.top()+r.height()*0.1));require(top.valid&&top.index==3,"the top edge of a thumbnail does not count as the gap in front of it");
     auto bottom=dd->gapAt(QPointF(r.center().x(),r.bottom()-r.height()*0.1));require(bottom.valid&&bottom.index==4,"the bottom edge of a thumbnail does not count as the gap after it");
     require(!dd->gapAt(QPointF(r.center().x(),r.top()+r.height()*0.4)).valid,"the middle of a thumbnail accepts a drop");
     std::cout<<"edge bands: thumbnail "<<r.height()<<" px tall, top and bottom bands accepted, middle refused"<<std::endl;}
    // 1.0.85: in front of the first thumbnail too.
    {const QRectF r=rects()[0].second;auto g=dd->gapAt(QPointF(r.center().x(),r.top()+r.height()*0.1));
     require(g.valid&&g.index==0,"the top edge of the first thumbnail does not count as the place in front of it");}
    // Send a drag with these data at a scene point; returns whether the move/drop was accepted.
    auto send=[&](QMimeData* mime,const QPointF& scene,Qt::DropAction action,bool drop){
      const QPointF at=toView(scene);
      QDragEnterEvent enter(at.toPoint(),action,mime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(viewport,&enter);
      QDragMoveEvent move(at.toPoint(),action,mime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(viewport,&move);
      bool ok=move.isAccepted();
      if(drop){QDropEvent d(at,action,mime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(viewport,&d);ok=d.isAccepted();}
      else{QDragLeaveEvent leave;QApplication::sendEvent(viewport,&leave);}
      QTest::qWait(300);return ok;};
    // External files: refused on a thumbnail, accepted in a gap.
    const QStringList start=names();
    {QMimeData mime;mime.setUrls({QUrl::fromLocalFile(f2),QUrl::fromLocalFile(f1)});
     require(!send(&mime,onThumb(3),Qt::CopyAction,true),"files dropped on a thumbnail were accepted");
     require(names()==start,"a refused drop changed the pages");
     require(send(&mime,gapBefore(3),Qt::CopyAction,true),"files dropped in a gap were refused");}
    {const QStringList got=names();std::cout<<"after file drop: "<<got.mid(1,5).join(", ").toStdString()<<std::endl;
     require(got.size()==start.size()+2&&got.mid(3,2)==QStringList({"dnd-001","dnd-002"})&&got[2]==start[2]&&got[5]==start[3],"dropped files are not in the gap, in name order");}
    {QMimeData mime;mime.setUrls({QUrl::fromLocalFile(f1)});require(!send(&mime,gapBefore(2),Qt::CopyAction,false),"a file already in the project was accepted");}
    // Moving: the scan of thumbnail 8 into the gap in front of thumbnail 1.
    const QStringList beforeMove=names();const PageInfo moving=rects()[8].first;
    dd->setDraggingForTest({moving.imageId()});
    {auto* mime=new QMimeData;mime->setData("application/x-scantailor-alternative-thumbnail-move","1");
     require(!send(mime,onThumb(4),Qt::MoveAction,false),"a thumbnail could be dropped on a thumbnail");
     require(send(mime,gapBefore(1),Qt::MoveAction,true),"a thumbnail dropped in a gap was refused");delete mime;}
    dd->setDraggingForTest({});wait();
    {QStringList want=beforeMove;want.removeAt(8);want.insert(1,beforeMove[8]);const QStringList got=names();
     std::cout<<"after move: "<<got.mid(0,4).join(", ").toStdString()<<std::endl;
     require(got==want,"the moved scan is not in the gap");
     QStringList shown;for(const auto& r:rects())shown<<QFileInfo(r.first.imageId().filePath()).completeBaseName();
     QStringList unique;for(const auto& s:shown)if(unique.isEmpty()||unique.back()!=s)unique<<s;
     require(unique==want,"the thumbnails do not show the new order");}
    // 1.0.85: a page dropped on the top edge of the first thumbnail becomes the first page.
    {const QStringList before=names();const PageInfo last=rects()[6].first;dd->setDraggingForTest({last.imageId()});
     auto* mime=new QMimeData;mime->setData("application/x-scantailor-alternative-thumbnail-move","1");
     const QRectF first=rects()[0].second;
     require(send(mime,QPointF(first.center().x(),first.top()+first.height()*0.1),Qt::MoveAction,true),"a drop in front of the first page was refused");delete mime;
     dd->setDraggingForTest({});wait();
     const QStringList got=names();std::cout<<"move to the front: "<<got.mid(0,3).join(", ").toStdString()<<std::endl;
     require(got.first()==QFileInfo(last.imageId().filePath()).completeBaseName(),"the page did not become the first page");}
    // The saved project keeps the order.
    {ProjectWriter writer(window.m_pages,window.m_selectedPage,window.m_outFileNameGen);const QByteArray bytes=writer.toBytes(window.m_projectFile,window.m_stages->filters());
     QDomDocument doc;require(bool(doc.setContent(bytes)),"saved project is not XML");
     ProjectReader reader(doc,window.m_projectFile);require(reader.success(),"saved project cannot be read");
     QStringList saved;for(const PageInfo& p:reader.pages()->toPageSequence(IMAGE_VIEW))saved<<QFileInfo(p.imageId().filePath()).completeBaseName();
     require(saved==names(),"the saved project does not keep the new order");}
    // A sorted list refuses both.
    if(window.sortOptions->count()>1){window.sortOptions->setCurrentIndex(1);wait();
      QMimeData mime;mime.setUrls({QUrl::fromLocalFile(make("dnd-003.png"))});require(!send(&mime,gapBefore(2),Qt::CopyAction,true),"a drop in a sorted list was accepted");
      window.sortOptions->setCurrentIndex(0);wait();}
    // 1.0.82: the Create comic book window counts again after a change, and a page dropped on a
    // cover slot becomes that cover and leaves the project.
    {window.showComicBookDialog();QTest::qWait(300);auto* comic=window.m_comicBookDialog.data();require(comic&&comic->isVisible(),"comic book window did not open");
     const int pagesBefore=int(comic->m_pageFiles.size());
     const PageInfo cover=rects()[2].first;const QString coverFile=cover.imageId().filePath();
     require(ThumbnailDragDrop::pageFromMimeData(ThumbnailDragDrop::pageMimeData(cover.id()))==cover.id(),"page drag data does not round-trip");
     require(comic->pageToCover(1,ThumbnailDragDrop::pageMimeData(cover.id())),"a dropped page did not become the cover");
     wait();
     std::cout<<"cover drop: inner front cover "<<QFileInfo(comic->m_s.covers[1]).fileName().toStdString()<<", pages "<<pagesBefore<<" -> "<<comic->m_pageFiles.size()<<std::endl;
     require(comic->m_s.covers[1]==coverFile,"the cover is not the page's scan file");
     require(!names().contains(QFileInfo(coverFile).completeBaseName()),"the page is still in the project");
     require(int(comic->m_pageFiles.size())==pagesBefore-1,"the comic still counts the page");
     // 1.0.85: two selected pages onto the inner back cover fill it and the empty back cover after it.
     {std::vector<PageInfo> jpgs;for(const auto& r:rects())if(r.first.imageId().filePath().endsWith(".jpg",Qt::CaseInsensitive)&&jpgs.size()<2)jpgs.push_back(r.first);
      require(jpgs.size()==2,"no two JPG pages");const PageInfo a=jpgs[0],b=jpgs[1];const QString fa=a.imageId().filePath(),fb=b.imageId().filePath();
      require(comic->m_s.covers[2].isEmpty()&&comic->m_s.covers[3].isEmpty(),"test expects empty back covers");
      const bool placed=comic->pageToCover(2,ThumbnailDragDrop::pageMimeData(a.id())+"\n\n"+ThumbnailDragDrop::pageMimeData(b.id()));
      for(auto* w:QApplication::topLevelWidgets())if(qobject_cast<QMessageBox*>(w)&&w->isVisible())w->close();
      std::cout<<"cover notes: "<<comic->m_coverProblems.join(" / ").toStdString()<<std::endl;
      require(placed,"two dropped pages did not become covers");wait();
      std::cout<<"two pages to covers: "<<QFileInfo(comic->m_s.covers[2]).fileName().toStdString()<<", "<<QFileInfo(comic->m_s.covers[3]).fileName().toStdString()<<std::endl;
      require(comic->m_s.covers[2]==fa&&comic->m_s.covers[3]==fb,"the second page did not go onto the next empty cover slot");
      require(!names().contains(QFileInfo(fa).completeBaseName())&&!names().contains(QFileInfo(fb).completeBaseName()),"the pages are still in the project");}
     // A move refreshes the window's count by itself.
     comic->m_notCurrent=-99;
     dd->setDraggingForTest({rects()[5].first.imageId()});
     {auto* mime=new QMimeData;mime->setData("application/x-scantailor-alternative-thumbnail-move","1");require(send(mime,gapBefore(1),Qt::MoveAction,true),"move refused");delete mime;}
     dd->setDraggingForTest({});wait();QTest::qWait(1200);
     std::cout<<"comic window not-up-to-date count after a move: "<<comic->m_notCurrent<<std::endl;
     require(comic->m_notCurrent!=-99,"the comic book window did not count again after a change");
     comic->close();QTest::qWait(100);}
    std::cout<<"thumbnail drag and drop checks passed"<<std::endl;
    window.closeProjectWithoutSaving();
  }

  // 1.0.83: the New project dialog's progress bar shows only while files load (UI-027); the
  // Relinking dialog says what to do, shows each row's status in words and icon, and has Relink
  // folder… / Relink file… buttons (UI-025).
  static void dialogsUx(const QString& dir){
    auto require=[](bool ok,const std::string& what){if(!ok)throw std::runtime_error(what);};
    {ProjectFilesDialog files;files.show();QTest::qWait(100);
     require(!files.progressBar->isVisible(),"the New project progress bar shows before any files load");}
    QDir().mkpath(dir);const QString present=dir+"/present.png";
    {QImage img(10,10,QImage::Format_RGB32);img.fill(Qt::white);require(img.save(present),"cannot write test file");}
    RelinkingDialog relink(dir+"/x.ScanTailor");
    auto collect=relink.pathCollector();
    collect(RelinkablePath(present,RelinkablePath::File));
    collect(RelinkablePath(dir+"/gone/missing.png",RelinkablePath::File));
    relink.show();
    QElapsedTimer t;t.start();while(relink.m_model.missingCount()==0&&t.elapsed()<5000)QTest::qWait(50);
    QTest::qWait(200);
    const QString summary=relink.m_summary->text();
    std::cout<<"relink summary: "<<summary.left(60).toStdString()<<std::endl;
    require(summary.startsWith("1 file or folder is missing."),"Relinking summary does not count the missing file");
    QStringList rows;for(int i=0;i<relink.ui.listView->model()->rowCount();++i)rows<<relink.ui.listView->model()->index(i,0).data().toString();
    std::cout<<"relink rows: "<<rows.join(" | ").toStdString()<<std::endl;
    require(rows.size()==2&&std::any_of(rows.begin(),rows.end(),[](const QString& r){return r.startsWith("Missing");})&&std::any_of(rows.begin(),rows.end(),[](const QString& r){return r.startsWith("Found");}),"rows do not say Found / Missing");
    require(!relink.m_relinkFolder->isEnabled()&&!relink.m_relinkFile->isEnabled(),"relink buttons enabled without a selection");
    relink.ui.listView->setCurrentIndex(relink.ui.listView->model()->index(0,0));QTest::qWait(50);
    require(relink.m_relinkFolder->isEnabled()&&relink.m_relinkFile->isEnabled(),"relink buttons disabled with a file selected");
    std::cout<<"dialog UX checks passed"<<std::endl;
  }

  // 1.0.86: on a page processed before, the Deskew panel shows the stored values at once, not "?"
  // and disabled buttons until processing is done.
  // 1.0.91: the side panel right after a stage switch must already look as it will after
  // processing: same values, same enabled state, same positions. Prints every difference.
  static std::map<QString,QString> panelState(MainWindow& window){
    std::map<QString,QString> state;QWidget* panel=window.m_optionsWidget;if(!panel)return state;state["panel size"]=QString("%1x%2").arg(panel->width()).arg(panel->height());if(auto* outer=panel->parentWidget())state["panel parent size"]=QString("%1x%2 %3").arg(outer->width()).arg(outer->height()).arg(outer->metaObject()->className());
    int n=0;for(QWidget* w:panel->findChildren<QWidget*>()){if(!w->isVisibleTo(panel))continue;
      QString kind,value;
      if(auto* b=qobject_cast<QAbstractButton*>(w)){kind="button";value=b->text()+(b->isChecked()?" [on]":"");}
      else if(auto* sb=qobject_cast<QAbstractSpinBox*>(w)){kind="field";value=sb->text();}
      else if(auto* c=qobject_cast<QComboBox*>(w)){kind="combo";value=c->currentText();}
      else if(auto* l=qobject_cast<QLabel*>(w)){kind="label";value=l->text().left(40);}
      else continue;
      const QPoint at=w->mapTo(panel,QPoint(0,0));
      const QString key=kind+" "+(w->objectName().isEmpty()?QString("#%1").arg(n):w->objectName());++n;
      state[key]=QString("%1 | %2 | at %3,%4 %5x%6").arg(value,w->isEnabled()?"enabled":"DISABLED").arg(at.x()).arg(at.y()).arg(w->width()).arg(w->height());}
    return state;}
  static void panelSteady(MainWindow& window,const QString& path,int pageIndex){
    window.resize(1400,qEnvironmentVariableIsSet("STA_PANEL_WINDOW_HEIGHT")?qEnvironmentVariableIntValue("STA_PANEL_WINDOW_HEIGHT"):900);window.show();window.openProject(path);QTest::qWait(100);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer t;t.start();do{QTest::qWait(1);}while(!window.m_interactiveQueue->allProcessed()&&t.elapsed()<60000);};
    wait();window.goToPage(window.allPages().pageAt(pageIndex).id());wait();
    int differences=0;
    std::vector<Qt::Key> order{Qt::Key_1,Qt::Key_2,Qt::Key_3,Qt::Key_4,Qt::Key_5,Qt::Key_6};if(qEnvironmentVariableIsSet("STA_PANEL_ORDER")){order.clear();for(const auto& part:qEnvironmentVariable("STA_PANEL_ORDER").split(','))order.push_back(Qt::Key(Qt::Key_0+part.toInt()));}
    for(int round=0;round<2;++round)for(Qt::Key k:order){
      QTest::keyClick(&window,k,Qt::ControlModifier);
      // Straight after the switch, before Qt runs any posted layout (1.0.92): what the first paint shows.
      const auto before=panelState(window);const bool doneAlready=window.m_interactiveQueue->allProcessed();wait();QTest::qWait(30);const auto after=panelState(window);
      int stageDiff=0;for(const auto& [key,value]:after){auto it=before.find(key);const QString was=it==before.end()?"(not shown)":it->second;
        if(was!=value){++stageDiff;std::cout<<"  "<<(round?"again":"first")<<" stage "<<(k-Qt::Key_0)<<" "<<key.toStdString()<<": "<<was.toStdString()<<"  ->  "<<value.toStdString()<<std::endl;}}
      for(const auto& [key,value]:before)if(!after.count(key)){++stageDiff;std::cout<<"  "<<(round?"again":"first")<<" stage "<<(k-Qt::Key_0)<<" "<<key.toStdString()<<": "<<value.toStdString()<<"  ->  (hidden)"<<std::endl;}
      {std::cout<<(round?"again":"first")<<" stage "<<(k-Qt::Key_0)<<": "<<stageDiff<<" differences ("<<before.size()<<" controls"<<(doneAlready?", already processed at the snapshot":"")<<")"<<std::endl;differences+=stageDiff;}
    }
    window.closeProjectWithoutSaving();
    if(differences)throw std::runtime_error(std::to_string(differences)+" panel differences between a stage switch and its result");
    std::cout<<"panel steady ok"<<std::endl;
  }
  // Tab order (1.0.93): in every stage panel Tab follows reading order (rows top to bottom, left to
  // right), the panel's stops sit together in the window's chain, and the thumbnails come after it.
  static void tabOrder(MainWindow& window,const QString& path,int pageIndex){
    window.resize(1400,900);window.show();window.openProject(path);QTest::qWait(100);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer t;t.start();do{QTest::qWait(1);}while(!window.m_interactiveQueue->allProcessed()&&t.elapsed()<60000);QTest::qWait(50);};
    wait();window.goToPage(window.allPages().pageAt(pageIndex).id());wait();
    auto composite=[](QWidget* w,QWidget* root){for(QWidget* p=w->parentWidget();p&&p!=root;p=p->parentWidget())if(qobject_cast<QAbstractItemView*>(p)||qobject_cast<QAbstractSpinBox*>(p)||qobject_cast<QComboBox*>(p))return true;return false;};
    int problems=0;
    for(int stage=1;stage<=6;++stage){
      QTest::keyClick(&window,Qt::Key(Qt::Key_0+stage),Qt::ControlModifier);wait();
      QWidget* panel=window.m_optionsWidget;if(!panel)throw std::runtime_error("no panel in stage "+std::to_string(stage));
      // The window's chain from the stage list, as Tab walks it.
      std::vector<QWidget*> chain;QWidget* w=window.filterList;
      for(int n=0;n<5000;++n){w=w->nextInFocusChain();if(!w||w==window.filterList)break;
        if(!(w->focusPolicy()&Qt::TabFocus)||!w->isVisibleTo(&window))continue;chain.push_back(w);}
      std::vector<QWidget*> stops;int firstPanel=-1,lastPanel=-1,firstThumb=-1;
      for(int i=0;i<int(chain.size());++i){QWidget* c=chain[i];
        if(panel->isAncestorOf(c)&&!composite(c,panel)){if(firstPanel<0)firstPanel=i;lastPanel=i;stops.push_back(c);}
        else if(firstThumb<0&&window.thumbView&&(c==window.thumbView||window.thumbnailsDockWidget->isAncestorOf(c)))firstThumb=i;}
      int stageProblems=0;
      for(int i=firstPanel;i>=0&&i<=lastPanel;++i)if(!panel->isAncestorOf(chain[i])){++stageProblems;std::cout<<"  stage "<<stage<<": "<<chain[i]->metaObject()->className()<<" '"<<chain[i]->objectName().toStdString()<<"' sits between the panel's stops"<<std::endl;}
      if(firstThumb>=0&&firstThumb<firstPanel){++stageProblems;std::cout<<"  stage "<<stage<<": thumbnails come before the panel"<<std::endl;}
      const int tolerance=std::max(4,panel->fontMetrics().height()/2);
      auto at=[&](QWidget* c){const QPoint p=c->mapTo(panel,QPoint(0,0));return QPoint(p.x(),p.y()+c->height()/2);};
      auto name=[](QWidget* c){const QString text=qobject_cast<QAbstractButton*>(c)?qobject_cast<QAbstractButton*>(c)->text():QString();return (c->objectName().isEmpty()?QString(c->metaObject()->className()):c->objectName())+(text.isEmpty()?QString():" \""+text+"\"");};
      QStringList walk;for(QWidget* c:stops)walk<<name(c);
      for(size_t i=1;i<stops.size();++i){const QPoint a=at(stops[i-1]),b=at(stops[i]);
        const bool backwards=b.y()<a.y()-tolerance||(std::abs(b.y()-a.y())<=tolerance&&b.x()<a.x());
        if(backwards){++stageProblems;std::cout<<"  stage "<<stage<<": "<<name(stops[i-1]).toStdString()<<" -> "<<name(stops[i]).toStdString()<<" goes back"<<std::endl;}}
      std::cout<<"stage "<<stage<<": "<<stops.size()<<" stops, "<<stageProblems<<" problems"<<std::endl;
      if(qEnvironmentVariableIsSet("STA_TAB_ORDER_LIST"))std::cout<<"  "<<walk.join(" | ").toStdString()<<std::endl;
      problems+=stageProblems;
    }
    window.closeProjectWithoutSaving();
    if(problems)throw std::runtime_error(std::to_string(problems)+" tab order problems");
    std::cout<<"tab order ok"<<std::endl;
  }
  static void deskewPanelInstant(MainWindow& window,const QString& path){
    auto require=[](bool ok,const std::string& what){if(!ok)throw std::runtime_error(what);};
    window.show();window.openProject(path);QTest::qWait(50);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer t;t.start();do{QTest::qWait(5);}while(!window.m_interactiveQueue->allProcessed()&&t.elapsed()<30000);QTest::qWait(200);};
    wait();QTest::keyClick(&window,Qt::Key_3,Qt::ControlModifier);wait();
    QWidget* panel=window.m_stages->deskewFilter()->optionsPanel();require(panel,"no Deskew panel");
    auto* angle=panel->findChild<QDoubleSpinBox*>("angleSpinBox");auto* autoBtn=panel->findChild<QAbstractButton*>("autoBtn");
    require(angle&&autoBtn,"Deskew controls not found");
    const auto pages=window.allPages();int checked=0;
    for(int n:{10,11,12,40}){
      const PageInfo page=pages.pageAt(n);window.goToPage(page.id());
      // No waiting: this is what the panel shows the moment the page opens.
      const bool known=angle->isEnabled()&&autoBtn->isEnabled()&&angle->specialValueText().isEmpty()==true&&angle->text()!=QStringLiteral("?");
      const QString shown=angle->text();
      wait();
      std::cout<<"page "<<n+1<<": at once '"<<shown.toStdString()<<"', after processing '"<<angle->text().toStdString()<<"'"<<std::endl;
      require(known,"the Deskew panel was not filled at once");
      require(shown==angle->text(),"the value shown at once differs from the processed one");
      ++checked;
    }
    std::cout<<"deskew panel checks passed ("<<checked<<" pages)"<<std::endl;
    // 1.0.87: Auto is measured once. A stored Auto angle stays on later visits (it used to be
    // measured again on every visit); a page marked for re-measuring is measured exactly once.
    {const auto settings=window.m_stages->deskewFilter()->settings();const PageInfo page=pages.pageAt(12),other=pages.pageAt(14);
     window.goToPage(page.id());wait();
     const auto measured=settings->getPageParams(page.id());require(measured&&measured->mode()==MODE_AUTO,"page 13 is not on Auto");
     const double real=measured->deskewAngle();
     settings->setPageParams(page.id(),deskew::Params(real+2.5,measured->obliqueAngle(),measured->dependencies(),MODE_AUTO,measured->obliqueMode()));
     window.goToPage(other.id());wait();window.goToPage(page.id());wait();
     const double kept=settings->getPageParams(page.id())->deskewAngle();
     settings->markForRemeasure(page.id());
     window.goToPage(other.id());wait();window.goToPage(page.id());wait();
     const double again=settings->getPageParams(page.id())->deskewAngle();
     std::cout<<"auto once: measured "<<real<<", stored "<<real+2.5<<" kept on revisit "<<kept<<", after re-measure "<<again<<std::endl;
     require(std::abs(kept-(real+2.5))<1e-9,"an Auto page was measured again on a revisit");
     require(std::abs(again-real)<1e-9,"a page marked for re-measuring was not measured again");}
    window.closeProjectWithoutSaving();
  }

  // Timing (1.0.87): stage switches, page visits in Margins and a full thumbnail rebuild, for
  // before/after comparisons. Prints the numbers; fails only if the project does not open.
  static void perfTimings(MainWindow& window,const QString& path){
    window.resize(1400,900);window.show();window.openProject(path);QTest::qWait(100);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer t;t.start();do{QTest::qWait(1);}while(!window.m_interactiveQueue->allProcessed()&&t.elapsed()<60000);};
    wait();QTest::qWait(500);
    auto timed=[&](const std::function<void()>& step){QElapsedTimer t;t.start();step();wait();return t.nsecsElapsed()/1e6;};
    const auto pages=window.allPages();window.goToPage(pages.pageAt(20).id());wait();
    std::vector<double> stage;
    for(int round=0;round<2;++round)for(Qt::Key k:{Qt::Key_3,Qt::Key_4,Qt::Key_5,Qt::Key_6,Qt::Key_4})stage.push_back(timed([&]{QTest::keyClick(&window,k,Qt::ControlModifier);}));
    QTest::keyClick(&window,Qt::Key_5,Qt::ControlModifier);wait();
    std::vector<double> visits;for(int n=21;n<=30;++n)visits.push_back(timed([&]{window.goToPage(pages.pageAt(n).id());}));
    std::vector<double> resets;for(int i=0;i<5;++i){QElapsedTimer t;t.start();window.resetThumbSequence(window.currentPageOrderProvider(),ThumbnailSequence::KEEP_SELECTION);resets.push_back(t.nsecsElapsed()/1e6);QTest::qWait(50);}
    auto line=[](const char* name,const std::vector<double>& v){double sum=0;std::cout<<name<<":";for(double x:v){std::cout<<" "<<int(x+0.5);sum+=x;}std::cout<<"  (total "<<int(sum+0.5)<<" ms)"<<std::endl;};
    line("stage switches 3,4,5,6,4 x2",stage);line("Margins page visits 22-31",visits);line("thumbnail rebuild",resets);
    std::vector<double> info,stale;for(int i=0;i<3;++i){QElapsedTimer t;t.start();window.collectProjectInfo();info.push_back(t.nsecsElapsed()/1e6);t.restart();window.countPagesNotCurrent();stale.push_back(t.nsecsElapsed()/1e6);}
    line("project info refresh",info);std::vector<double> quick;for(int i=0;i<3;++i){QElapsedTimer t;t.start();window.collectProjectInfo(false);quick.push_back(t.nsecsElapsed()/1e6);}line("project info quick refresh",quick);std::vector<double> ser,cmp;for(int i=0;i<3;++i){QElapsedTimer t;t.start();ProjectWriter writer(window.m_pages,window.m_selectedPage,window.m_outFileNameGen);writer.setCreated(window.m_projectCreated);writer.setComicBook(window.m_comicBook);const auto bytes=writer.toBytes(window.m_projectFile,window.m_stages->filters());ser.push_back(t.nsecsElapsed()/1e6);t.restart();QFile f(window.m_projectFile);f.open(QIODevice::ReadOnly);volatile bool same=f.readAll()==bytes;(void)same;cmp.push_back(t.nsecsElapsed()/1e6);}line("  project serialize",ser);line("  read and compare",cmp);line("comic not-current count",stale);
    window.closeProjectWithoutSaving();
  }

  static void insertOrder(const QString& path) {
    auto require = [](bool ok, const std::string& what) {
      if (!ok) throw std::runtime_error(what);
    };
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
    const QString f1 = make("ins-001.png"), f2 = make("ins-002.png"), f3 = make("ins-003.png"),
                  f4 = make("ins-004.png");

    MainWindow window;
    window.resize(1000, 700);
    window.show();
    window.openProject(path);
    QTest::qWait(300);
    auto names = [&](const PageSequence& seq) {
      QStringList out;
      for (const PageInfo& p : seq) out << QFileInfo(p.imageId().filePath()).completeBaseName();
      return out;
    };
    const PageSequence before = window.m_pages->toPageSequence(IMAGE_VIEW);
    require(before.numPages() > 8, "project too small");
    const ImageId target = before.pageAt(5).imageId();
    const QString targetName = QFileInfo(target.filePath()).completeBaseName();

    // Selected in reverse on purpose: the dialog's order is platform dependent.
    window.insertFiles(BEFORE, target, {f2, f1});
    QTest::qWait(200);
    window.insertFiles(AFTER, target, {f4, f3});
    QTest::qWait(200);

    const QStringList want{"ins-001", "ins-002", targetName, "ins-003", "ins-004"};
    for (const QStringList& got : {names(window.m_pages->toPageSequence(IMAGE_VIEW)),
                                   names(window.m_thumbSequence->toPageSequence())}) {
      require(got.size() == before.numPages() + 4, "four pages added");
      const QStringList around = got.mid(5, 5);
      std::cerr << "insert order: " << around.join(", ").toStdString() << std::endl;
      require(around == want, "insert order is " + around.join(", ").toStdString());
    }
    window.closeProjectWithoutSaving();
    QTest::qWait(100);
    std::cerr << "insert order checks passed" << std::endl;
  }

  // Import PDF (1.0.48): a made-up PDF with a colour, a grey and a black-and-white page
  // (2 x 3 in, 300 DPI scans) comes back as three TIFF files at 300 DPI with the same pixels,
  // and New project opens with them. Nothing is overwritten; a cancel leaves no files.
  // Experimental Level presets: the levels math against SFS's Photoshop pages (when the
  // examples folder is given), blank pages, the Settings switch and the Output panel on a
  // real page: the TIFF written with the panel on equals the page without it, mapped.
  static void levelPresetsProject(MainWindow& window,const QString& path,const QString& examples){
    using namespace output;
    auto require=[](bool ok,const std::string& what){if(!ok)throw std::runtime_error(what);};
    // Math.
    require(levels::lut(0,185,1.0)[128]==176&&levels::lut(0,215,1.0)[128]==152&&levels::lut(0,195,1.0)[200]==255,"Lighten step differs from Photoshop Levels");
    require(std::abs(levels::midtoneGamma(75)-2.266)<0.01&&levels::midtoneGamma(0)==1.0,"Midtone gamma wrong");
    {
      LevelPresetOptions on;on.enabled=true;on.lighten=40;on.autoContrast=false;on.midtones=50;on.darkenInk=75;
      QDomDocument doc;auto root=doc.createElement("c");doc.appendChild(root);on.appendXml(doc,root);
      const LevelPresetOptions back(root.namedItem("level-presets").toElement());
      require(back==on&&back.lighten==40&&!back.autoContrast&&back.midtones==50&&back.darkenInk==75,"Level presets did not survive XML");
      QDomDocument doc2;auto root2=doc2.createElement("c");doc2.appendChild(root2);LevelPresetOptions().appendXml(doc2,root2);
      require(!root2.hasChildNodes(),"Level presets off still wrote XML");
      ColorCommonOptions common;common.setLevelPresets(on);QDomDocument doc3;auto el=common.toXml(doc3,"color-common");
      require(ColorCommonOptions(el).levelPresets()==on,"Color options lost the level presets");
      ColorParams target;auto scoped=scopedColorParams(target,[&]{ColorParams p;p.setColorCommonOptions(common);return p;}(),ApplyScope::Levels);
      require(scoped.colorCommonOptions().levelPresets()==on,"Apply to did not copy level presets");
    }
    {
      // A blank yellowed page: nothing to stretch, so the typical black point is used.
      QImage blank(400,600,QImage::Format_RGB32);
      for(int y=0;y<600;++y)for(int x=0;x<400;++x){const int n=(x*7+y*13)%9;blank.setPixel(x,y,qRgb(214+n,200+n,160+n));}
      LevelPresetOptions o;o.enabled=true;levels::AutoRange range;levels::pageLut(blank,o,&range);
      require(range.fallback&&range.black==levels::fallbackBlack,"Blank page was not given the typical black point");
      // Black and white output is left alone; grayscale keeps its linear palette.
      QImage mono(10,10,QImage::Format_Mono);mono.fill(0);require(levels::apply(mono,levels::lut(50,255,2))==mono,"Black and white output was changed");
      QImage gray(16,1,QImage::Format_Indexed8);QVector<QRgb> table;for(int i=0;i<256;++i)table<<qRgb(i,i,i);gray.setColorTable(table);
      for(int x=0;x<16;++x)gray.scanLine(0)[x]=uchar(x*16);
      const auto map=levels::lut(0,200,1.0);const QImage g2=levels::apply(gray,map);
      require(g2.colorTable()==table&&g2.constScanLine(0)[10]==map[160],"Grayscale output not mapped through its pixels");
      // Darken ink: paper and light tones unchanged, ink darker with its hue kept, never lighter.
      QImage page(4,1,QImage::Format_RGB32);page.setPixel(0,0,qRgb(255,227,194));page.setPixel(1,0,qRgb(230,200,170));page.setPixel(2,0,qRgb(96,78,50));page.setPixel(3,0,qRgb(0,0,0));
      require(levels::darkenInk(page,0)==page,"Darken ink 0 changed the page");
      const QImage dark=levels::darkenInk(page,100);
      require(dark.pixel(0,0)==page.pixel(0,0)&&dark.pixel(1,0)==page.pixel(1,0)&&dark.pixel(3,0)==page.pixel(3,0),"Darken ink changed paper or black");
      const QRgb ink=dark.pixel(2,0);std::cout<<"darken ink 100: 96 78 50 -> "<<qRed(ink)<<" "<<qGreen(ink)<<" "<<qBlue(ink)<<std::endl;
      require(qGray(ink)<=60&&qRed(ink)>qGreen(ink)&&qGreen(ink)>qBlue(ink),"Darken ink did not darken the ink or lost its hue");
      int last=-1;for(int v=0;v<256;++v){QImage one(1,1,QImage::Format_RGB32);one.setPixel(0,0,qRgb(v,v,v));const int out=qGray(levels::darkenInk(one,100).pixel(0,0));require(out<=v&&out>=last,"Darken ink curve is not monotonic");last=out;}
    }
    if(!examples.isEmpty()){
      struct Set{const char* original;const char* result;int lighten;};
      const Set sets[]={{"Argosy0010- Output.tif","Argosy0010- Output -Auto Contrast 75.tif",70},
                        {"Dime Western001 - Output.tif","Dime Western001 - Output -Auto contrast plus 75.tif",60},
                        {"The Saint AU0008 -Output.tif","The Saint AU0008 -Output - Auto Contrast 75.tif",40}};
      for(const auto& s:sets){
        const QImage a=ImageLoader::load(examples+"/"+s.original).convertToFormat(QImage::Format_RGB32);
        const QImage ps=ImageLoader::load(examples+"/"+s.result).convertToFormat(QImage::Format_RGB32);
        require(!a.isNull()&&!ps.isNull()&&a.size()==ps.size(),std::string("Example not readable: ")+s.original);
        LevelPresetOptions o;o.enabled=true;o.lighten=s.lighten;o.autoContrast=true;o.midtones=75;
        levels::AutoRange range;const QImage sta=levels::apply(a,levels::pageLut(a,o,&range));
        double sum=0;qint64 close3=0;
        for(int y=0;y<a.height();++y){auto* p=reinterpret_cast<const QRgb*>(sta.constScanLine(y));auto* q=reinterpret_cast<const QRgb*>(ps.constScanLine(y));
          for(int x=0;x<a.width();++x){const int dr=std::abs(qRed(p[x])-qRed(q[x])),dg=std::abs(qGreen(p[x])-qGreen(q[x])),db=std::abs(qBlue(p[x])-qBlue(q[x]));sum+=dr+dg+db;close3+=std::max({dr,dg,db})<=3;}}
        const double mean=sum/(3.0*a.width()*a.height()),share=100.0*close3/(double(a.width())*a.height());
        std::cout<<s.original<<": black point "<<range.black<<", mean difference "<<mean<<" levels, "<<share<<"% of pixels within 3 levels of Photoshop"<<std::endl;
        require(mean<0.6&&share>97.0,std::string("Too far from Photoshop: ")+s.original);
      }
    }
    // Settings > Miscellaneous > Experimental features.
    ApplicationSettings::getInstance().setLevelPresetsEnabled(false);
    {
      SettingsDialog dialog;auto* misc=dialog.findChild<QWidget*>("miscellaneousTab");auto* box=dialog.findChild<QCheckBox*>("levelPresetsFeature");
      require(misc&&box&&misc->isAncestorOf(box)&&dialog.findChild<QWidget*>("experimentalFeatures"),"Level presets switch missing from Miscellaneous");
      require(!box->isChecked(),"Level presets switch not off by default");
      box->setChecked(true);QMetaObject::invokeMethod(&dialog,"commitChanges",Qt::DirectConnection);
      if(!qEnvironmentVariable("STA_LEVEL_SHOTS").isEmpty()){QDir().mkpath(qEnvironmentVariable("STA_LEVEL_SHOTS"));auto* tabs=dialog.findChild<QTabWidget*>("tabWidget");tabs->setCurrentWidget(misc);dialog.resize(470,590);dialog.show();QTest::qWait(100);dialog.grab().save(qEnvironmentVariable("STA_LEVEL_SHOTS")+"/settings-misc.png");}
    }
    require(ApplicationSettings::getInstance().isLevelPresetsEnabled(),"Level presets switch not saved");
    // The Output panel on a real page.
    window.show();window.openProject(path);QTest::qWait(50);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Check blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<120000);if(!window.m_interactiveQueue->allProcessed())throw std::runtime_error("Check timed out");QTest::qWait(400);};
    const PageInfo page=window.allPages().pageAt(size_t(0));
    window.switchFilter6();wait();window.goToPage(page.id());wait();
    auto* panel=window.findChild<LevelPresetsWidget*>("levelPresetsWidget");auto* modes=window.findChild<QComboBox*>("colorModeSelector");
    require(panel&&modes,"Level presets panel or mode selector missing");
    // The section (title row and body); a closed section hides only its body.
    auto* section=window.findChild<QWidget*>("levelPresetsWidgetSection");require(section!=nullptr,"Level presets section missing");
    const QString out=window.m_outFileNameGen.filePathFor(page.id());
    auto readOut=[&]{ImageLoader::invalidate(out);return ImageLoader::load(out);};
    modes->setCurrentIndex(modes->findData(BLACK_AND_WHITE));wait();
    require(section->isVisibleTo(&window)&&!panel->isEnabled(),"Panel should show, unavailable, in Black and white mode");
    modes->setCurrentIndex(modes->findData(COLOR_GRAYSCALE));wait();QTest::qWait(1500);wait();
    require(panel->isEnabled(),"Panel unavailable in Color/Grayscale mode");
    const QImage plain=readOut();require(!plain.isNull()&&plain.format()!=QImage::Format_Mono,"No colour/grayscale output");
    auto* enable=panel->findChild<QCheckBox*>("levelPresetsEnabled");auto* lighten=panel->findChild<QComboBox*>("levelPresetsLighten");
    auto* autoContrast=panel->findChild<QCheckBox*>("levelPresetsAutoContrast");auto* midtones=panel->findChild<QComboBox*>("levelPresetsMidtones");
    require(enable&&lighten&&autoContrast&&midtones,"Level presets controls missing");
    enable->click();lighten->setCurrentIndex(lighten->findData(60));if(!autoContrast->isChecked())autoContrast->click();midtones->setCurrentIndex(midtones->findData(75));if(auto* ink=panel->findChild<QComboBox*>("levelPresetsDarkenInk"))ink->setCurrentIndex(ink->findData(75));else throw std::runtime_error("Darken ink control missing");
    QTest::qWait(600);wait();QTest::qWait(1500);wait();
    const auto saved=window.m_stages->outputFilter()->m_settings->getParams(page.id()).colorParams().colorCommonOptions().levelPresets();
    require(saved.enabled&&saved.lighten==60&&saved.autoContrast&&saved.midtones==75&&saved.darkenInk==75,"Panel choices not stored for the page");
    const QImage lightened=readOut();
    const QImage expected=levels::applyPage(plain,levels::pageLut(plain,saved),saved);
    require(lightened.size()==expected.size(),"Lightened output has another size");
    const QImage x=lightened.convertToFormat(QImage::Format_RGB32),y=expected.convertToFormat(QImage::Format_RGB32);
    qint64 differ=0;for(int r=0;r<x.height();++r){auto* p=reinterpret_cast<const QRgb*>(x.constScanLine(r));auto* q=reinterpret_cast<const QRgb*>(y.constScanLine(r));for(int c=0;c<x.width();++c)differ+=(p[c]&0xffffff)!=(q[c]&0xffffff);}
    std::cout<<"output with level presets: "<<differ<<" pixels differ from the mapped plain output"<<std::endl;
    require(differ==0,"Output with level presets is not the plain output mapped");
    if(!qEnvironmentVariable("STA_LEVEL_SHOTS").isEmpty()){panel->setCollapsed(false);QTest::qWait(100);section->grab().save(qEnvironmentVariable("STA_LEVEL_SHOTS")+"/panel.png");plain.scaledToWidth(800).save(qEnvironmentVariable("STA_LEVEL_SHOTS")+"/page-before.png");lightened.scaledToWidth(800).save(qEnvironmentVariable("STA_LEVEL_SHOTS")+"/page-after.png");}
    // Switch off: the page that uses it still shows the panel; another page does not.
    ApplicationSettings::getInstance().setLevelPresetsEnabled(false);
    const PageInfo other=window.allPages().pageAt(size_t(1));window.goToPage(other.id());wait();
    require(!section->isVisibleTo(&window),"Panel shown with the switch off on a page without level presets");
    window.goToPage(page.id());wait();
    require(section->isVisibleTo(&window),"Panel hidden on a page that uses level presets");
    std::cout<<"level presets check ok"<<std::endl;
    window.closeProjectWithoutSaving();
  }
  static void pdfImport(const QString& workDirArg) {
    const QString workDir = QDir::cleanPath(QDir::fromNativeSeparators(workDirArg));
    auto require = [](bool ok, const std::string& what) {
      if (!ok) throw std::runtime_error(what);
    };
    QDir(workDir).removeRecursively();
    QDir().mkpath(workDir);
    const QString pdfPath = workDir + "/scan test.pdf";
    // The three scans.
    QImage color(600, 900, QImage::Format_RGB32), gray(600, 900, QImage::Format_RGB32),
        bw(600, 900, QImage::Format_RGB32);
    // Written without loss (Flate): the pages must come back pixel for pixel.
    for (int y = 0; y < 900; ++y) {
      for (int x = 0; x < 600; ++x) {
        color.setPixel(x, y, qRgb((x * 255) / 599, (y * 255) / 899, ((x / 50 + y / 50) % 2) ? 200 : 40));
        const int g = ((x + y) * 255) / 1498;
        gray.setPixel(x, y, qRgb(g, g, g));
        bw.setPixel(x, y, (((x / 7) ^ (y / 11)) & 1) ? qRgb(0, 0, 0) : qRgb(255, 255, 255));
      }
    }
    {
      QPdfWriter writer(pdfPath);
      writer.setResolution(300);
      writer.setPageSize(QPageSize(QSizeF(2, 3), QPageSize::Inch));
      writer.setPageMargins(QMarginsF(0, 0, 0, 0));
      QPainter painter(&writer);
      painter.setRenderHint(QPainter::LosslessImageRendering);
      const QImage pages[] = {color, gray.convertToFormat(QImage::Format_Grayscale8),
                              bw.convertToFormat(QImage::Format_Mono, Qt::ThresholdDither)};
      for (int i = 0; i < 3; ++i) {
        if (i > 0) writer.newPage();
        painter.drawImage(QRect(0, 0, 600, 900), pages[i]);
      }
    }
    const pdf_import::Info info = pdf_import::inspect(pdfPath);
    std::cerr << "pdf: pages " << info.pageCount << ", native dpi " << info.nativeDpi << ", suggested "
              << info.suggestedDpi << std::endl;
    require(info.error.isEmpty(), "inspect: " + info.error.toStdString());
    require(info.pageCount == 3, "three pages");
    require(std::abs(info.nativeDpi - 300) < 3 && info.suggestedDpi == 300, "detected 300 DPI");
    require(pdf_import::snapDpi(298.2) == 300 && pdf_import::snapDpi(611) == 600 && pdf_import::snapDpi(350) == 350,
            "snapDpi");
    require(pdf_import::fileNames(1200, "page-").last() == "page-1200.tif" &&
                pdf_import::fileNames(3, "page-").first() == "page-001.tif",
            "file names");

    MainWindow window;
    window.resize(1000, 700);
    window.show();
    QTest::qWait(200);
    require(window.findChild<QAction*>("actionImportPdf") != nullptr, "File > Import PDF…");
    require(window.findChild<QPushButton*>("importPdfButton") != nullptr, "Import PDF on the home screen");

    QString folder;
    const QString shots = qEnvironmentVariable("STA_PDF_SHOTS");
    folder = window.importPdfFile(pdfPath, [&](PdfImportDialog& dialog) {
      dialog.show();
      QTest::qWait(150);
      if (!shots.isEmpty()) {
        QDir().mkpath(shots);
        dialog.grab().save(shots + "/pdf-import-dialog.png");
      }
      require(QDir::fromNativeSeparators(dialog.m_folder->text()) == workDir + "/scan test", "default folder");
      require(dialog.m_dpi->value() == 300, "dialog DPI");
      require(dialog.options().exactPixels, "exact pixels at the scans' DPI");
      dialog.accept();
      return dialog.result() == QDialog::Accepted;
    });
    require(folder == workDir + "/scan test", "folder returned");
    const QImage source[] = {color, gray, bw};
    const char* names[] = {"page-001.tif", "page-002.tif", "page-003.tif"};
    for (int i = 0; i < 3; ++i) {
      const QString file = folder + "/" + names[i];
      const QImage got = ImageLoader::load(file);
      require(!got.isNull(), std::string("read ") + names[i]);
      require(got.size() == QSize(600, 900), std::string("size ") + names[i]);
      require(std::abs(got.dotsPerMeterX() - 11811) <= 2, std::string("300 DPI in ") + names[i]);
      const QImage a = got.convertToFormat(QImage::Format_RGB32);
      int maxDiff = 0;
      double sum = 0;
      for (int y = 0; y < 900; ++y) {
        for (int x = 0; x < 600; ++x) {
          const QRgb p = a.pixel(x, y), q = source[i].pixel(x, y);
          const int d = std::max({std::abs(qRed(p) - qRed(q)), std::abs(qGreen(p) - qGreen(q)),
                                  std::abs(qBlue(p) - qBlue(q))});
          maxDiff = std::max(maxDiff, d);
          sum += d;
        }
      }
      std::cerr << names[i] << ": format " << int(got.format()) << ", max difference " << maxDiff << ", mean "
                << sum / (600.0 * 900.0) << std::endl;
      if (i == 0) require(!got.isGrayscale(), "colour page stays colour");
      if (i == 1) require(got.format() == QImage::Format_Indexed8 && got.isGrayscale(), "grey page is 8-bit grey");
      if (i == 2) require(got.depth() == 1, "black and white page is 1-bit");
      require(maxDiff == 0, std::string("pixels of ") + names[i]);
    }

    // A PDF with a JPEG scan (as most scanned PDFs are): the page equals the JPEG itself.
    {
      const QString jpegPdf = workDir + "/jpeg scan.pdf";
      {
        QPdfWriter writer(jpegPdf);
        writer.setResolution(300);
        writer.setPageSize(QPageSize(QSizeF(2, 3), QPageSize::Inch));
        writer.setPageMargins(QMarginsF(0, 0, 0, 0));
        QPainter painter(&writer);
        painter.drawImage(QRect(0, 0, 600, 900), color);
      }
      QFile f(jpegPdf);
      require(f.open(QIODevice::ReadOnly), "read jpeg scan.pdf");
      const QByteArray bytes = f.readAll();
      const qsizetype dct = bytes.indexOf("/DCTDecode");
      require(dct >= 0, "the writer stored a JPEG");
      qsizetype start = bytes.indexOf("stream", dct) + 6;
      while (bytes[start] == '\r' || bytes[start] == '\n') ++start;
      const qsizetype end = bytes.indexOf("\xff\xd9", start);
      require(end > start, "JPEG end marker");
      const QImage jpeg = QImage::fromData(bytes.mid(start, end + 2 - start), "JPG").convertToFormat(QImage::Format_RGB32);
      require(jpeg.size() == QSize(600, 900), "embedded JPEG decodes");
      pdf_import::Options o;
      o.dpi = 300;
      o.exactPixels = true;
      const QImage page = pdf_import::renderPage(jpegPdf, 0, o).convertToFormat(QImage::Format_RGB32);
      int maxDiff = 0;
      for (int y = 0; y < 900; ++y)
        for (int x = 0; x < 600; ++x) {
          const QRgb p = page.pixel(x, y), q = jpeg.pixel(x, y);
          maxDiff = std::max({maxDiff, std::abs(qRed(p) - qRed(q)), std::abs(qGreen(p) - qGreen(q)),
                              std::abs(qBlue(p) - qBlue(q))});
        }
      std::cerr << "jpeg page: max difference " << maxDiff << std::endl;
      require(maxDiff <= 1, "JPEG scan comes back as the JPEG");
    }

    // Never overwrites: a second import into the same folder writes nothing.
    const QDateTime stamp = QFileInfo(folder + "/page-001.tif").lastModified();
    pdf_import::Options again;
    again.outDir = folder;
    again.dpi = 300;
    const pdf_import::Result refused = pdf_import::extract(pdfPath, again);
    require(!refused.error.isEmpty() && refused.files.isEmpty(), "existing files are not overwritten");
    require(QFileInfo(folder + "/page-001.tif").lastModified() == stamp, "page-001.tif untouched");
    // The dialog refuses that folder too (its warning is closed by the timer).
    {
      PdfImportDialog dialog(pdfPath, info, &window);
      dialog.m_folder->setText(QDir::toNativeSeparators(folder));
      QTimer::singleShot(300, [] {
        if (QWidget* w = QApplication::activeModalWidget()) w->close();
      });
      dialog.accept();
      require(dialog.result() != QDialog::Accepted, "dialog refuses a folder with page files");
    }
    // A cancel removes what was written.
    pdf_import::Options cancelled;
    cancelled.outDir = workDir + "/cancelled";
    const pdf_import::Result stopped = pdf_import::extract(pdfPath, cancelled, [](int done, int) { return done < 2; });
    require(stopped.canceled && QDir(cancelled.outDir).entryList(QDir::Files).isEmpty(), "cancel leaves no files");
    // The suggested folder moves on once the first has files.
    require(PdfImportDialog::defaultFolder(pdfPath) == workDir + "/scan test (2)", "next default folder");

    // A PDF without pictures: no DPI found, 300 suggested.
    const QString textPdf = workDir + "/text only.pdf";
    {
      QPdfWriter writer(textPdf);
      writer.setPageSize(QPageSize(QPageSize::A5));
      QPainter painter(&writer);
      painter.drawText(QRect(200, 200, 3000, 400), "Only text here");
    }
    const pdf_import::Info textInfo = pdf_import::inspect(textPdf);
    require(textInfo.pageCount == 1 && textInfo.nativeDpi == 0 && textInfo.suggestedDpi == 300, "text PDF");
    // Not a PDF.
    QFile junk(workDir + "/junk.pdf");
    junk.open(QIODevice::WriteOnly);
    junk.write("not a pdf at all");
    junk.close();
    require(!pdf_import::inspect(workDir + "/junk.pdf").error.isEmpty(), "junk is refused");

    // New project opens with the three pages already added.
    auto* context = new ProjectCreationContext(&window, folder);
    QTest::qWait(500);
    ProjectFilesDialog* files = nullptr;
    for (QWidget* w : QApplication::topLevelWidgets()) {
      if (auto* d = qobject_cast<ProjectFilesDialog*>(w); d && d->isVisible()) files = d;
    }
    require(files != nullptr, "New project window opens");
    for (int i = 0; i < 50 && files->inProjectFiles().size() < 3; ++i) QTest::qWait(100);
    require(files->inProjectFiles().size() == 3, "the three pages are in the new project");
    require(QDir::fromNativeSeparators(files->inputDirectory()) == folder, "input folder");
    if (!shots.isEmpty()) files->grab().save(shots + "/pdf-new-project.png");
    files->reject();
    QTest::qWait(200);
    (void)context;
    std::cerr << "pdf import checks passed" << std::endl;
  }

  static void projectInfo(const QString& path){
    auto require=[](bool ok,const std::string& what){if(!ok)throw std::runtime_error(what);};
    auto wait=[](MainWindow& w){QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!w.m_interactiveQueue->allProcessed()&&timer.elapsed()<60000);QTest::qWait(200);};
    MainWindow window;window.resize(1200,900);window.show();window.openProject(path);QTest::qWait(300);wait(window);
    require(window.m_projectInfoAction&&window.m_projectInfoAction->isEnabled(),"Project info action missing or disabled");
    window.m_projectInfoAction->trigger();QTest::qWait(300);
    auto* dialog=window.m_projectInfoDialog.data();require(dialog&&dialog->isVisible(),"Project info window did not open");
    {QElapsedTimer t;t.start();while(!dialog->diskMeasured()&&t.elapsed()<20000)QTest::qWait(20);}
    require(dialog->diskMeasured(),"Folder sizes were not measured");
    const ProjectInfo first=dialog->info();
    std::cout<<"pages "<<first.pages<<", scans "<<first.scanFiles<<", folders "<<first.sourceFolders.size()<<", stages";
    for(int s:first.stageDone)std::cout<<" "<<s;
    std::cout<<", output current "<<first.outputCurrent<<", exported "<<first.outputExported<<", background pages "<<first.backgroundPages<<", fill pages "<<first.fillZonePages
             <<", size "<<first.pageSizeMM.width()<<"x"<<first.pageSizeMM.height()<<" mm, unsaved "<<first.unsaved<<", begun "<<first.created.toString(Qt::ISODate).toStdString()<<(first.createdEstimated?" (estimated)":"")<<std::endl;
    require(first.pages==126&&first.scanFiles==126,"Wrong page or scan count");
    require(first.sourceFolders.size()==1&&first.missingScans.isEmpty(),"Wrong source folders or missing scans");
    require(first.stageDone[0]==126,"Fix Orientation count wrong");
    require(first.modes.value(QStringLiteral("Color to grayscale"))==126,"Output modes wrong");
    require(first.backgroundPages>0&&!first.backgroundFiles.isEmpty(),"Background replacement not reported");
    require(first.created.isValid()&&first.createdEstimated,"An older project should show an estimated begun date");
    // The test project was not written by STA (its XML spacing differs), so a byte comparison sees a
    // change, exactly as the close prompt does. After one save, no change must show as none.
    require(window.saveProjectWithFeedback(window.m_projectFile),"First save failed");QTest::qWait(900);
    require(!dialog->info().unsaved,"Unsaved changes shown right after saving");
    if(!qEnvironmentVariable("STA_INFO_SHOT").isEmpty())dialog->grab().save(qEnvironmentVariable("STA_INFO_SHOT"));
    // Live: exclude a page from the page-size calculation; the window follows without Refresh.
    const PageId firstPage=window.m_thumbSequence->toPageSequence().pageAt(0).id();
    window.m_stages->pageLayoutFilter()->setUseForSize(firstPage,!window.m_stages->pageLayoutFilter()->useForSize(firstPage));
    window.invalidateAllThumbnails();QTest::qWait(1200);
    const ProjectInfo second=dialog->info();
    std::cout<<"after a change: size from "<<second.sizeIncluded<<"/"<<second.sizeExcluded<<", unsaved "<<second.unsaved<<std::endl;
    require(second.sizeExcluded!=first.sizeExcluded,"The window did not update after a change");
    require(second.unsaved,"A change did not show as unsaved");
    // Saving an older project does not add a begun date to its file.
    require(window.saveProjectWithFeedback(window.m_projectFile),"Save failed");QTest::qWait(900);
    {QFile f(path);f.open(QIODevice::ReadOnly);QDomDocument doc;doc.setContent(&f);require(!doc.documentElement().hasAttribute("created"),"An estimated begun date was written into the project file");}
    require(!dialog->info().unsaved,"Unsaved changes still shown after saving");
    // Copy all.
    const QString text=dialog->summaryText();require(text.contains(QFileInfo(path).completeBaseName())&&text.contains("Stage 6"),"Copy all text incomplete");
    {
      // Show in Explorer selects the project file. Before 1.0.39 the whole "/select,<path>" was
      // quoted for a path with spaces, and Explorer opened Documents instead.
      require(explorer::selectArguments("D:/Scans/Magazines/Western/Big-Book Western v15 n04[1945-08]/x.ScanTailor")
                  == "/select,\"D:\\Scans\\Magazines\\Western\\Big-Book Western v15 n04[1945-08]\\x.ScanTailor\"",
              "Explorer's /select arguments are not quoted as Explorer needs");
      QString program, arguments;
      explorer::setLaunchHookForChecks([&](const QString& p, const QString& a) { program = p; arguments = a; });
      QToolButton* show = nullptr;
      for (auto* b : dialog->findChildren<QToolButton*>()) {
        if (b->toolTip() == "Show in Explorer") { show = b; break; }
      }
      require(show != nullptr, "Show in Explorer button missing");
      show->click();
      explorer::setLaunchHookForChecks(nullptr);
      std::cout << "Show in Explorer: " << program.toStdString() << " " << arguments.toStdString() << std::endl;
      require(program == "explorer.exe" && arguments == explorer::selectArguments(path), "Show in Explorer does not select the project file");
    }
    // Clear cache: editing caches go, thumbnails stay.
    const QString cache=window.m_outFileNameGen.outDir()+"/cache";QDir().mkpath(cache+"/fill-edit");QDir().mkpath(cache+"/thumbs");
    {QFile a(cache+"/fill-edit/probe.tif");a.open(QIODevice::WriteOnly);a.write("x");QFile b(cache+"/thumbs/probe.png");b.open(QIODevice::WriteOnly);b.write("x");}
    require(window.clearEditingCache(),"Clear cache refused");
    require(!QFileInfo::exists(cache+"/fill-edit/probe.tif")&&QFileInfo::exists(cache+"/thumbs/probe.png"),"Clear cache removed the wrong files");
    // A recorded begun date survives a save and reopen, and a reopened project is not "changed".
    const QDateTime begun=QDateTime(QDate(2026,11,12),QTime(21,14,0)).toUTC();window.m_projectCreated=begun;
    require(window.saveProjectWithFeedback(window.m_projectFile),"Second save failed");
    window.closeProjectWithoutSaving();QTest::qWait(300);
    {
      MainWindow again;again.show();again.openProject(path);QTest::qWait(300);wait(again);
      const ProjectInfo reopened=again.collectProjectInfo();
      std::cout<<"reopened: begun "<<reopened.created.toUTC().toString(Qt::ISODate).toStdString()<<(reopened.createdEstimated?" (estimated)":"")<<", unsaved "<<reopened.unsaved<<std::endl;
      require(reopened.created.toUTC()==begun&&!reopened.createdEstimated,"The begun date was not kept in the project file");
      require(!reopened.unsaved,"A reopened project with a begun date reported unsaved changes");
      // 1.0.90: a quick refresh reuses a known "unsaved" answer until the project is saved.
      require(!again.collectProjectInfo(false).unsaved,"Quick refresh of a saved project reported unsaved changes");
      {const auto page=again.allPages().pageAt(0).id();auto settings=again.m_stages->outputFilter()->m_settings;auto params=settings->getParams(page);params.setOutputDpi(Dpi(params.outputDpi().horizontal()+1,params.outputDpi().vertical()+1));settings->setParams(page,params);}
      require(again.collectProjectInfo(false).unsaved,"Quick refresh missed a change");
      require(again.collectProjectInfo(false).unsaved&&again.collectProjectInfo(true).unsaved,"Known unsaved answer was lost");
      QTest::qWait(1100);require(again.saveProjectWithFeedback(again.m_projectFile),"Save in quick-refresh test failed");
      require(!again.collectProjectInfo(false).unsaved,"Quick refresh kept unsaved after a save");
      std::cout<<"quick unsaved refresh ok"<<std::endl;
      again.closeProjectWithoutSaving();
    }
    std::cout<<"project info check ok"<<std::endl;
  }
  static void navigation(MainWindow& window,const QString& path){
    window.show();window.openProject(path);
    // A missing output folder opens the (window-modal) Relinking dialog, which blocks
    // the tab shortcuts; fail clearly instead of "did not enter Fill Zones".
    QTest::qWait(50);if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Navigation blocked by modal dialog '"+modal->windowTitle().toStdString()+"' (does the project's output folder exist?)");
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<20000);if(!window.m_interactiveQueue->allProcessed())throw std::runtime_error("Navigation timed out");};
    wait();window.switchFilter6();wait();window.activateWindow();QTest::qWait(100);const bool outputTab=qEnvironmentVariable("STA_NAV_TAB")=="output";QTest::keyClick(&window,outputTab?Qt::Key_1:Qt::Key_3,Qt::AltModifier);wait();
    if(!outputTab&&!window.m_stages->outputFilter()->fillZoneTabActive())throw std::runtime_error("Navigation test did not enter Fill Zones");
    QTest::qWait(1200);QJsonArray times;
    for(int n:{37,38,39,40,39,38,37}){PageInfo page;for(const auto& p:window.allPages())if(QFileInfo(p.imageId().filePath()).completeBaseName()==QString("page-%1").arg(n,3,10,QChar('0')))page=p;
      if(page.isNull())throw std::runtime_error("Navigation page missing");QElapsedTimer timer;timer.start();window.goToPage(page.id());wait();double ms=timer.nsecsElapsed()/1e6;times.append(QJsonObject{{"page",n},{"elapsed_ms",ms},{"direction",window.m_navigationDirection}});std::cout<<"NAV "<<n<<" "<<ms<<" ms direction="<<window.m_navigationDirection<<std::endl;QTest::qWait(qEnvironmentVariableIsSet("STA_NAV_DWELL_MS")?qEnvironmentVariableIntValue("STA_NAV_DWELL_MS"):350);
    }
    std::cout<<"NAVREADS "<<ImageLoader::physicalReadCount()<<std::endl;QJsonObject report{{"decoded_cache_MiB",ImageLoader::cacheBudgetMiB()},{"navigation",times}};QFile file(qEnvironmentVariable("STA_NAVIGATION_REPORT"));if(file.open(QIODevice::WriteOnly))file.write(QJsonDocument(report).toJson());
    window.closeProjectWithoutSaving();
  }
  // Deskew frame view in the real window: F switches to the frame view, a dragged
  // frame survives a visit to Select Content and a save and reopen of the project.
  // Ctrl+1..6 select the stages; in Select Content [ ] and Shift+[ ] resize the content box.
  // Fill Zones background export: a texture fill edit in Fill Zones is exported in the
  // background once edits pause, so Output then loads the page instead of processing it.
  // An edit followed at once by Output drops the pending export and Output processes it.
  static void fillExport(MainWindow& window,const QString& path,const QString& pageName){
    window.show();window.openProject(path);QTest::qWait(50);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<60000);if(!window.m_interactiveQueue->allProcessed())throw std::runtime_error("Timed out");QTest::qWait(100);};
    wait();PageInfo page;for(const auto& p:window.allPages())if(QFileInfo(p.imageId().filePath()).completeBaseName()==pageName)page=p;
    if(page.isNull())throw std::runtime_error("Page missing");
    window.switchFilter6();wait();window.goToPage(page.id());wait();window.activateWindow();QTest::qWait(100);
    QTest::keyClick(&window,Qt::Key_3,Qt::AltModifier);wait();
    if(!window.m_stages->outputFilter()->fillZoneTabActive())throw std::runtime_error("Did not enter Fill Zones");
    {// The Output tab bars share one compact height.
     auto find=[&](const char* name)->QWidget*{for(auto* w:window.findChildren<QWidget*>())if(w->objectName()==name&&w->isVisible())return w;return nullptr;};
     QWidget* fill=find("namedFillBar");if(!fill)throw std::runtime_error("Fill Zones bar missing");const QString barShots=qEnvironmentVariable("STA_BAR_SHOTS");if(!barShots.isEmpty()){QDir().mkpath(barShots);fill->grab().save(barShots+"/fill-zones-bar.png");}
     const int fillHeight=fill->height(),text=fill->fontMetrics().height(),compact=3+text+8+3+text+2+4;
     QTabWidget* tabs=nullptr;for(auto* t:window.findChildren<QTabWidget*>())if(t->isVisible())tabs=t;if(!tabs)throw std::runtime_error("Output tabs missing");
     int dewarpTab=-1;for(int i=0;i<tabs->count();++i)if(tabs->tabText(i).contains("Dewarping"))dewarpTab=i;if(dewarpTab<0)throw std::runtime_error("Dewarping tab missing");
     tabs->setCurrentIndex(dewarpTab);wait();QWidget* dewarp=find("dewarpingBar");if(!dewarp)throw std::runtime_error("Dewarping bar missing");const int dewarpHeight=dewarp->height();if(!barShots.isEmpty())dewarp->grab().save(barShots+"/dewarping-bar.png");
     std::cout<<"bars: fill "<<fillHeight<<" dewarping "<<dewarpHeight<<" compact "<<compact<<std::endl;
     QTest::keyClick(&window,Qt::Key_3,Qt::AltModifier);wait();if(!window.m_stages->outputFilter()->fillZoneTabActive())throw std::runtime_error("Did not return to Fill Zones");
     if(fillHeight!=dewarpHeight)throw std::runtime_error("Fill Zones and Dewarping bars differ in height");
     if(fillHeight>compact)throw std::runtime_error("Output tab bar is taller than the compact height");}
    const QString out=window.m_outFileNameGen.filePathFor(page.id());
    auto stamp=[&]{QFileInfo info(out);return info.exists()?info.lastModified().toMSecsSinceEpoch():0;};
    auto editor=[&]{for(auto* e:window.findChildren<output::FillZoneEditor*>())if(e->isVisible())return e;throw std::runtime_error("Fill Zone editor missing");};
    auto reseed=[&]{auto* e=editor();bool texture=false;for(const auto& zone:e->zones()){auto prop=zone.properties()->locateOrCreate<output::FillColorProperty>();if(prop->textureEnabled()){prop->regenerateTexture();texture=true;}}
      if(!texture)throw std::runtime_error("Page has no texture fill");e->zones().commit();};
    QJsonObject report;
    // 1. Edit, then stay in Fill Zones: the export runs in the background.
    const auto before=stamp();QTest::qWait(1100);reseed();QPointer<QWidget> viewBefore=window.m_imageFrameLayout->currentWidget();QElapsedTimer t;t.start();
    if(window.m_fillExportPage!=page.id())throw std::runtime_error("No background export scheduled after the edit");
    do{QTest::qWait(10);}while((window.m_fillExportTask||!window.m_fillExportPage.isNull())&&t.elapsed()<60000);
    const auto exported=stamp();report["background_export_ms"]=double(t.elapsed());
    if(exported==before)throw std::runtime_error("Background export did not write the output");
    const QImage background=ImageLoader::load(out);
    // 2. Output now loads the exported page.
    t.restart();QTest::keyClick(&window,Qt::Key_1,Qt::AltModifier);wait();report["output_after_background_ms"]=double(t.elapsed());
    // A reload replaces the tabbed view; a bare tab switch would keep showing the page from before the edit.
    if(viewBefore&&window.m_imageFrameLayout->currentWidget()==viewBefore)throw std::runtime_error("Output still shows the page from before the edit");
    if(window.m_stages->outputFilter()->fillZoneTabActive())throw std::runtime_error("Did not return to Output");
    if(stamp()!=exported)throw std::runtime_error("Output processed the page again after the background export");
    // 3. The background result equals a normal Output render of the same zones.
    QFile::remove(out);ImageLoader::invalidate(out);window.reloadRequested();wait();
    const QImage rendered=ImageLoader::load(out);if(rendered.isNull())throw std::runtime_error("Output render missing");
    if(rendered.convertToFormat(QImage::Format_RGB32)!=background.convertToFormat(QImage::Format_RGB32))throw std::runtime_error("Background export differs from an Output render");
    // 4. Edit and switch to Output at once: the pending export is dropped, Output renders.
    QTest::keyClick(&window,Qt::Key_3,Qt::AltModifier);wait();QTest::qWait(1100);
    const auto beforeQuick=stamp();reseed();t.restart();QTest::keyClick(&window,Qt::Key_1,Qt::AltModifier);wait();report["output_rendering_itself_ms"]=double(t.elapsed());
    if(window.m_fillExportTask||!window.m_fillExportPage.isNull())throw std::runtime_error("Pending export not dropped when Output was opened");QTest::qWait(1200);if(stamp()==beforeQuick)throw std::runtime_error("Output did not render the edit");
    if(window.m_fillExportTask)throw std::runtime_error("Background export started outside Fill Zones");
    std::cout<<QJsonDocument(report).toJson(QJsonDocument::Compact).toStdString()<<std::endl;
    window.closeProjectWithoutSaving();
  }
  static void hotkeys(MainWindow& window,const QString& path){
    window.show();window.openProject(path);QTest::qWait(50);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<30000);QTest::qWait(150);};
    wait();window.activateWindow();QTest::qWait(100);
    const Qt::Key digits[]={Qt::Key_1,Qt::Key_2,Qt::Key_3,Qt::Key_4,Qt::Key_5,Qt::Key_6};
    for(int i:{5,0,3,1,4,2,3}){QTest::keyClick(&window,digits[i],Qt::ControlModifier);wait();
      std::cout<<"Ctrl+"<<i+1<<" -> stage "<<window.m_curFilter+1<<std::endl;if(window.m_curFilter!=i)throw std::runtime_error("Ctrl+digit did not select the stage");}
    for(const auto& p:window.allPages())if(QFileInfo(p.imageId().filePath()).completeBaseName()=="page-037"){window.goToPage(p.id());break;}
    wait();
    QWidget* view=nullptr;for(auto* w:window.findChildren<QWidget*>())if(QString::fromLatin1(w->metaObject()->className())=="select_content::ImageView"&&w->isVisible())view=w;
    if(!view)throw std::runtime_error("Select Content view missing");
    QRectF last;
    auto* sc=qobject_cast<select_content::ImageView*>(view);if(!sc)throw std::runtime_error("cast");
    QObject::connect(sc,&select_content::ImageView::manualContentRectSet,[&](const QRectF& r){last=r;});
    struct Press{Qt::Key key;Qt::KeyboardModifiers mods;double dw;double dh;const char* name;};
    const Press presses[]={{Qt::Key_BracketLeft,Qt::NoModifier,-10,0,"["},{Qt::Key_BracketRight,Qt::NoModifier,10,0,"]"},{Qt::Key_BracketRight,Qt::NoModifier,10,0,"]"},
                           {Qt::Key_BraceRight,Qt::ShiftModifier,0,10,"Shift+] as }"},{Qt::Key_BracketLeft,Qt::ShiftModifier,0,-10,"Shift+["},{Qt::Key_BraceLeft,Qt::ShiftModifier,0,-10,"Shift+[ as {"}};
    sc->adjustContentBoxSize(0,0);QRectF before;{QRectF probe;QObject::connect(sc,&select_content::ImageView::manualContentRectSet,[&](const QRectF& r){probe=r;});sc->adjustContentBoxSize(2,0);sc->adjustContentBoxSize(-2,0);before=probe;}
    if(before.isEmpty())throw std::runtime_error("page has no content box");
    for(const auto& press:presses){QTest::keyClick(&window,press.key,press.mods);QTest::qWait(30);
      const double dw=last.width()-before.width(),dh=last.height()-before.height();
      std::cout<<press.name<<": width "<<dw<<" height "<<dh<<" centre shift "<<QLineF(last.center(),before.center()).length()<<std::endl;
      if(std::abs(dw-press.dw)>1e-6||std::abs(dh-press.dh)>1e-6)throw std::runtime_error(std::string("wrong resize for ")+press.name);
      before=last;}
    QTest::keyClick(&window,Qt::Key_5,Qt::ControlModifier);wait();QTest::keyClick(&window,Qt::Key_BracketLeft);QTest::qWait(50);
    if(window.m_curFilter!=4)throw std::runtime_error("[ outside Select Content changed stage");
    {
      // Fill preset keys in the Output tab: 1 applies the preset to this page, Esc removes it.
      QTest::keyClick(&window,Qt::Key_6,Qt::ControlModifier);wait();
      auto outputSettings=window.m_stages->outputFilter()->m_settings;const PageId page=window.m_thumbSequence->selectionLeader().id();
      output::Settings::NamedFill preset;preset.name="Top band";
      preset.zones.add(Zone(SerializableSpline(QPolygonF{QPointF(.1,.01),QPointF(.9,.01),QPointF(.9,.03),QPointF(.1,.03)}),PropertySet()));
      outputSettings->setNamedFill(0,preset);const QString id=outputSettings->namedFill(0).id;
      auto applied=[&]{for(const auto& zone:outputSettings->fillZonesForPage(page))if(zone.properties().locateOrDefault<output::FillColorProperty>()->namedFillId()==id)return true;return false;};
      const auto before=outputSettings->fillZonesForPage(page);
      QTest::keyClick(&window,Qt::Key_1);wait();
      if(!applied())throw std::runtime_error("Key 1 in the Output tab did not apply fill preset 1");
      QTest::keyClick(&window,Qt::Key_1);wait();
      int count=0;for(const auto& zone:outputSettings->fillZonesForPage(page)){(void)zone;++count;}
      int countBefore=0;for(const auto& zone:before){(void)zone;++countBefore;}
      if(count!=countBefore+1)throw std::runtime_error("Pressing 1 twice applied the Output preset twice");
      QTest::keyClick(&window,Qt::Key_Escape);wait();
      if(applied())throw std::runtime_error("Esc in the Output tab did not remove the preset just applied");
      QTest::keyClick(&window,Qt::Key_1);wait();QTest::keyClick(&window,Qt::Key_Delete);wait();
      if(applied())throw std::runtime_error("Del in the Output tab did not remove the preset just applied");
      QTest::keyClick(&window,Qt::Key_Escape);wait();
      if(applied())throw std::runtime_error("A second Esc changed the page");
      std::cout<<"output preset keys ok"<<std::endl;
    }
    window.closeProjectWithoutSaving();std::cout<<"hotkeys check ok"<<std::endl;
  }
  // Select Content's Deskew row: Reset, Auto oblique, Auto deskew (hotkeys and buttons),
  // content box detected again, and Apply To on the following pages.
  // Trim panel in Select Content (1.0.54): placement, collapsed by default, linked chains,
  // live trim of the current page, Apply To without stacking, trim kept through re-detection.
  static void contentTrim(MainWindow& window,const QString& path){
    // As after an earlier session that closed the Trim section: its saved state is "collapsed".
    QSettings().setValue("CollapsibleGroupBox/contentTrimGroup/collapsed",true);
    window.show();window.openProject(path);QTest::qWait(50);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QTest::qWait(350);QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<30000);QTest::qWait(200);};  // Trim applies 250 ms after the last change
    auto pageNamed=[&](int n){for(const auto& p:window.allPages())if(QFileInfo(p.imageId().filePath()).completeBaseName()==QString("page-%1").arg(n,3,10,QChar('0')))return p;throw std::runtime_error("page missing");};
    wait();window.activateWindow();QTest::qWait(100);QTest::keyClick(&window,Qt::Key_4,Qt::ControlModifier);wait();
    const PageId page=pageNamed(37).id();window.goToPage(page);wait();
    auto settings=window.m_stages->selectContentFilter()->settings();
    auto params=[&](const PageId& id){auto p=settings->getPageParams(id);if(!p)throw std::runtime_error("no select content params");return *p;};
    QWidget* panel=nullptr;for(auto* w:window.findChildren<QWidget*>())if(QString::fromLatin1(w->metaObject()->className())=="select_content::OptionsWidget"&&w->isVisible())panel=w;
    auto* trim=window.findChild<CollapsibleGroupBox*>("contentTrimGroup");auto* size=window.findChild<QWidget*>("pageSizeCalculationGroup");auto* boxes=window.findChild<QWidget*>("pageBoxGroup");
    if(!panel||!trim||!size||!boxes)throw std::runtime_error("Select Content panel parts missing");
    auto* root=qobject_cast<QVBoxLayout*>(panel->layout());
    const int iBoxes=root->indexOf(boxes->parentWidget()),iTrim=root->indexOf(trim->parentWidget()),iSize=root->indexOf(size->parentWidget());
    std::cout<<"panel order: page/content box group "<<iBoxes<<", Trim "<<iTrim<<", Page Size Calculation "<<iSize<<std::endl;
    if(!(iBoxes>=0&&iBoxes<iTrim&&iTrim<iSize))throw std::runtime_error("Trim panel is not between Page Box and Page Size Calculation");
    if(!trim->isCollapsed())throw std::runtime_error("Trim panel not collapsed by default");
    auto* applyTrim=window.findChild<QPushButton*>("applyTrimButton");
    if(!applyTrim||applyTrim->isVisible())throw std::runtime_error("Apply to… shown on the closed Trim section");
    const int closedHeader=applyTrim->parentWidget()->height();
    {
      // One click on the chevron opens it (1.0.59 needed two: the saved state closed it again).
      auto* chevron=trim->parentWidget()->findChild<QToolButton*>("collapseButton");
      if(!chevron)throw std::runtime_error("Trim chevron missing");
      QTest::mouseClick(chevron,Qt::LeftButton);QTest::qWait(50);
      if(trim->isCollapsed())throw std::runtime_error("one click on the chevron did not open the Trim section");
      std::cout<<"one click on the chevron opens Trim"<<std::endl;
    }
    if(!applyTrim->isVisible())throw std::runtime_error("Apply to… hidden on the open Trim section");
    if(applyTrim->parentWidget()->height()!=closedHeader)throw std::runtime_error("section header height changes with Apply to…");
    std::cout<<"Apply to… hidden while closed, shown when open; header "<<closedHeader<<" px both ways"<<std::endl;
    auto* top=window.findChild<QDoubleSpinBox*>("trimTopSpinBox");auto* bottom=window.findChild<QDoubleSpinBox*>("trimBottomSpinBox");
    auto* left=window.findChild<QDoubleSpinBox*>("trimLeftSpinBox");auto* right=window.findChild<QDoubleSpinBox*>("trimRightSpinBox");
    auto* tbLink=window.findChild<QToolButton*>("trimTopBottomLink");
    if(!top||!bottom||!left||!right||!tbLink)throw std::runtime_error("Trim fields missing");
    {
      // Centred like the Margins panel: about as much room left of the labels as right of the chains.
      QLabel* label=nullptr;for(auto* l:trim->findChildren<QLabel*>())if(l->buddy()==top)label=l;
      if(!label)throw std::runtime_error("Top label missing");
      const int leftGap=label->geometry().left(),rightGap=trim->width()-tbLink->geometry().right()-1;
      std::cout<<"Trim fields: "<<leftGap<<" px free on the left, "<<rightGap<<" px on the right"<<std::endl;
      if(std::abs(leftGap-rightGap)>16||leftGap<20)throw std::runtime_error("Trim fields not centred");
      // Same chain buttons and field width as the Margins panel in Page Layout.
      auto* lrLink=window.findChild<QToolButton*>("trimLeftRightLink");
      for(auto* b:{tbLink,lrLink})if(b->size()!=QSize(20,36)||b->iconSize()!=QSize(18,24)||b->autoRaise()||!b->styleSheet().contains("border: none"))throw std::runtime_error("Trim chain button differs from Margins");
      const int marginWidth=top->fontMetrics().horizontalAdvance(QStringLiteral("88,88"))+34;
      for(auto* f:{top,bottom,left,right})if(f->width()!=marginWidth)throw std::runtime_error("Trim field width differs from Margins");
      std::cout<<"chains 20x36 with 18x24 icons, fields "<<marginWidth<<" px, as Margins"<<std::endl;
    }
    panel->grab().save(qEnvironmentVariable("STA_TRIM_SHOT"));
    {
      // 1.0.61: typing in a Trim field. Fast keys are one change ("16" is 16 mm, not 1 mm), the box
      // on screen follows without reloading the page, and the box controls never flash.
      struct EnabledChanges:QObject{int count=0;bool eventFilter(QObject* o,QEvent* e)override{if(e->type()==QEvent::EnabledChange)++count;return QObject::eventFilter(o,e);}};
      EnabledChanges flashes;auto* contentGroup=window.findChild<QWidget*>("contentBoxGroup");contentGroup->installEventFilter(&flashes);
      auto shownView=[&]{select_content::ImageView* v=nullptr;for(auto* w:window.findChildren<select_content::ImageView*>())if(w->isVisible())v=w;return v;};
      auto* viewBefore=shownView();
      const QRectF before=params(page).contentRect();
      top->setFocus();top->selectAll();QTest::keyClicks(top,"16");QTest::qWait(600);wait();
      const auto typed=params(page);
      std::cout<<"typed 16 quickly: field "<<top->value()<<", trim "<<typed.trimMm().top()<<" mm, box top "<<before.top()<<" -> "<<typed.contentRect().top()<<", shown "<<(shownView()?shownView()->shownContentRect().top():-1)<<", box controls disabled "<<flashes.count<<" times"<<std::endl;
      if(typed.trimMm().top()!=16.0||typed.trimMm().bottom()!=16.0)throw std::runtime_error("typing 16 did not give a 16 mm trim");
      if(!shownView()||shownView()!=viewBefore||shownView()->shownContentRect()!=typed.contentRect())throw std::runtime_error("the box on screen does not follow the Trim fields");
      if(flashes.count!=0)throw std::runtime_error("the Page Box / Content Box controls flash while trimming");
      top->setValue(0);QTest::qWait(600);wait();
      if(params(page).hasTrim()||params(page).contentRect()!=before)throw std::runtime_error("trim 0 did not restore the box");
      contentGroup->removeEventFilter(&flashes);
    }
    const select_content::Params start=params(page);
    if(start.hasTrim())throw std::runtime_error("page starts with a trim");
    const QRectF base=start.contentRect();const QSizeF ppm=select_content::Params::pxPerMm(base,start.contentSizeMM());
    std::cout<<"page-037 box "<<base.width()<<"x"<<base.height()<<" px, "<<ppm.width()<<" px/mm"<<std::endl;
    auto expect=[&](const select_content::Params& p,const QRectF& from,double l,double t,double r,double b,const char* step){
      const QRectF want(from.left()+l*ppm.width(),from.top()+t*ppm.height(),from.width()-(l+r)*ppm.width(),from.height()-(t+b)*ppm.height());
      const QRectF got=p.contentRect();
      std::cout<<step<<": box "<<got.left()<<","<<got.top()<<" "<<got.width()<<"x"<<got.height()<<" (want "<<want.left()<<","<<want.top()<<" "<<want.width()<<"x"<<want.height()<<")"<<std::endl;
      auto near1=[](double a,double c){return std::abs(a-c)<0.6;};
      if(!near1(got.left(),want.left())||!near1(got.top(),want.top())||!near1(got.right(),want.right())||!near1(got.bottom(),want.bottom()))throw std::runtime_error(std::string("wrong box after ")+step);
    };
    top->setValue(2.0);wait();
    if(bottom->value()!=2.0)throw std::runtime_error("linked bottom did not follow top");
    expect(params(page),base,0,2,0,2,"top 2 linked");
    left->setValue(1.0);wait();
    if(right->value()!=1.0)throw std::runtime_error("linked right did not follow left");
    expect(params(page),base,1,2,1,2,"left 1 linked");
    tbLink->click();bottom->setValue(0.0);wait();
    if(top->value()!=2.0)throw std::runtime_error("unlinked top changed with bottom");
    expect(params(page),base,1,2,1,0,"chain broken, bottom 0");
    top->setValue(3.0);wait();top->setValue(2.0);wait();
    expect(params(page),base,1,2,1,0,"top 3 then 2 (no stacking)");
    {
      auto p=params(page);QDomDocument doc;auto el=p.toXml(doc,"page");const select_content::Params back(el);
      if(back.trimMm().top()!=2.0||back.trimMm().left()!=1.0||back.untrimmedContentRect()!=p.untrimmedContentRect())throw std::runtime_error("trim lost in project XML");
    }
    // Apply To all pages, twice: every page is trimmed once from its own box.
    std::map<PageId,QRectF> before;for(const auto& p:window.allPages()){auto sp=settings->getPageParams(p.id());if(sp&&sp->contentDetectionMode()!=MODE_DISABLED&&!sp->contentRect().isEmpty())before[p.id()]=sp->contentRect();}
    before[page]=base;  // this page is already trimmed live
    auto applyAll=[&]{
      window.findChild<QPushButton*>("applyTrimButton")->click();QTest::qWait(100);
      QDialog* dialog=nullptr;for(auto* w:QApplication::topLevelWidgets())if(QString::fromLatin1(w->metaObject()->className())=="select_content::ApplyDialog"&&w->isVisible())dialog=qobject_cast<QDialog*>(w);
      if(!dialog)throw std::runtime_error("Apply Trim dialog missing");
      dialog->findChild<QRadioButton*>("allPagesRB")->setChecked(true);
      dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();wait();
      for(int i=0;i<20;++i){if(auto* m=QApplication::activeModalWidget()){std::cout<<"message: "<<m->windowTitle().toStdString()<<std::endl;m->close();}QTest::qWait(20);}
    };
    applyAll();
    std::map<PageId,QRectF> once;int trimmed=0;
    for(const auto& [id,rect]:before){auto p=params(id);once[id]=p.contentRect();
      if(id==page)continue;
      if(p.trimMm().left()!=1.0||p.trimMm().top()!=2.0||p.trimMm().bottom()!=0.0)throw std::runtime_error("page without the applied trim");
      if(p.untrimmedContentRect()!=rect)throw std::runtime_error("untrimmed box is not the page's own box");
      if(p.contentRect().width()>=rect.width())throw std::runtime_error("page box not narrower after trim");
      ++trimmed;}
    std::cout<<"Apply to all: "<<trimmed<<" other pages trimmed"<<std::endl;
    if(trimmed<50)throw std::runtime_error("too few pages trimmed");
    applyAll();
    for(const auto& [id,rect]:once)if(params(id).contentRect()!=rect)throw std::runtime_error("second Apply stacked the trim");
    std::cout<<"second Apply to all: no page changed"<<std::endl;
    // Zero undoes it everywhere.
    tbLink->click();top->setValue(0.0);left->setValue(0.0);wait();applyAll();
    for(const auto& [id,rect]:before){auto p=params(id);if(p.hasTrim()||p.contentRect()!=rect)throw std::runtime_error("trim 0 did not restore the box");}
    std::cout<<"trim 0 restores every box"<<std::endl;
    // An Auto page keeps its trim when the box is detected again.
    top->setValue(2.0);wait();
    auto* contentAuto=window.findChild<QPushButton*>("contentDetectAutoBtn");
    if(params(page).contentDetectionMode()==MODE_AUTO){
      QTest::mousePress(contentAuto,Qt::LeftButton);QTest::mouseRelease(contentAuto,Qt::LeftButton);wait();
      auto p=params(page);if(!p.hasTrim()||p.trimMm().top()!=2.0)throw std::runtime_error("trim lost on re-detection");
      expect(p,p.untrimmedContentRect(),0,2,0,2,"re-detected");
      if(top->value()!=2.0)throw std::runtime_error("fields do not show the page trim");
    }
    // Drawing or resizing the box by hand replaces the trim.
    if(auto* focus=QApplication::focusWidget())focus->clearFocus();  // as clicking the page: the keys are off while typing in a field
    window.findChild<QAction*>("actionBracketLeft")->trigger();wait();  // the [ key's action
    {auto p=params(page);auto* a=window.findChild<QAction*>("actionBracketLeft");std::cout<<"after [: mode "<<int(p.contentDetectionMode())<<" trim top "<<p.trimMm().top()<<" field "<<top->value()<<" action enabled "<<(a&&a->isEnabled())<<" focus "<<(QApplication::focusWidget()?QApplication::focusWidget()->objectName().toStdString():std::string("none"))<<std::endl;}
    if(params(page).hasTrim()||top->value()!=0.0)throw std::runtime_error("[ did not clear the trim");
    std::cout<<"[ makes the box manual and clears the trim"<<std::endl;
    {
      // The Margins panel in Page Layout uses the same compact fields and chains.
      window.resize(1600,1000);  // a real screen's window, with the left column about as wide as the user's (~360 px)
      window.resizeDocks({window.filterDockWidget},{360},Qt::Horizontal);QTest::qWait(150);
      window.actionSwitchFilter5->trigger();wait();  // Page Layout (Ctrl+5)
      QWidget* layoutPanel=nullptr;for(auto* w:window.findChildren<QWidget*>())if(QString::fromLatin1(w->metaObject()->className())=="page_layout::OptionsWidget"&&w->isVisible())layoutPanel=w;
      if(!layoutPanel)throw std::runtime_error("Page Layout panel not shown");
      std::cout<<"Page Layout panel width "<<layoutPanel->width()<<std::endl;
      auto* margin=layoutPanel->findChild<QDoubleSpinBox*>("topMarginSpinBox");auto* chain=layoutPanel->findChild<QToolButton*>("topBottomLink");
      if(!margin||!chain)throw std::runtime_error("Margins panel missing");
      std::cout<<"Margins: field "<<margin->width()<<" px, chain "<<chain->width()<<"x"<<chain->height()<<"; Trim: field "<<top->width()<<" px, chain "<<tbLink->width()<<"x"<<tbLink->height()<<std::endl;
      if(margin->width()!=top->width()||chain->size()!=tbLink->size()||chain->iconSize()!=tbLink->iconSize())throw std::runtime_error("Margins and Trim fields or chains differ");
      // 1.0.61: Source DPI and Fix DPI… on one row, inside the panel.
      auto* dpiCombo=layoutPanel->findChild<QComboBox*>("sourceDpiCombo");auto* fixDpi=layoutPanel->findChild<QPushButton*>("fixDpiBtn");auto* marginsBody=layoutPanel->findChild<QWidget*>("marginsGroup");
      if(!dpiCombo||!fixDpi||!marginsBody)throw std::runtime_error("Source DPI controls missing");
      const QRect c=dpiCombo->geometry(),f=QRect(fixDpi->mapTo(dpiCombo->parentWidget(),QPoint()),fixDpi->size());
      std::cout<<"Source DPI row: combo "<<c.left()<<"-"<<c.right()<<" y "<<c.center().y()<<", Fix DPI "<<f.left()<<"-"<<f.right()<<" y "<<f.center().y()<<", panel width "<<marginsBody->width()<<std::endl;
      if(std::abs(c.center().y()-f.center().y())>3||f.left()<=c.right())throw std::runtime_error("Fix DPI is not on the Source DPI row");
      if(fixDpi->mapTo(marginsBody,QPoint(fixDpi->width(),0)).x()>marginsBody->width())throw std::runtime_error("Fix DPI does not fit in the Margins panel");
      auto* dpiLabel=layoutPanel->findChild<QLabel*>("sourceDpiLabel");
      const int rowLeft=dpiLabel->mapTo(marginsBody,QPoint()).x(),rowRight=fixDpi->mapTo(marginsBody,QPoint(fixDpi->width(),0)).x();
      std::cout<<"DPI row: label '"<<dpiLabel->text().toStdString()<<"', "<<rowLeft<<" px free left, "<<marginsBody->width()-rowRight<<" px right, combo shows '"<<dpiCombo->itemText(1).toStdString()<<"'"<<std::endl;
      if(dpiLabel->text()!="DPI"||std::abs(rowLeft-(marginsBody->width()-rowRight))>12)throw std::runtime_error("the DPI row is not centred with a DPI label");
      if(!qEnvironmentVariable("STA_MARGINS_SHOT").isEmpty()){QWidget* box=chain->parentWidget();while(box&&!qobject_cast<QGroupBox*>(box))box=box->parentWidget();if(box)box->grab().save(qEnvironmentVariable("STA_MARGINS_SHOT"));}
    }
  }

  // Ctrl+A (1.0.55): selects every shown thumbnail; in a filtered view only the filtered pages.
  static void selectAllShown(MainWindow& window,const QString& path){
    window.show();window.openProject(path);QTest::qWait(50);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<30000);QTest::qWait(200);};
    wait();QTest::keyClick(&window,Qt::Key_4,Qt::ControlModifier);wait();
    auto* action=window.findChild<QAction*>("actionSelectAllThumbnails");
    if(!action)throw std::runtime_error("Ctrl+A action missing");
    if(action->shortcut()!=QKeySequence(QKeySequence::SelectAll))throw std::runtime_error("action is not on Ctrl+A");
    const auto all=window.allPages();
    // Exclude 12 more pages from the size calculation and show only the excluded ones.
    std::set<PageId> excluded;int n=0;
    for(const auto& p:all)if(n++%10==3&&excluded.size()<12){window.m_stages->pageLayoutFilter()->setUseForSize(p.id(),false);excluded.insert(p.id());}
    for(const auto& p:all)if(!window.m_stages->pageLayoutFilter()->useForSize(p.id()))excluded.insert(p.id());  // the project's own exclusions too
    window.invalidateAllThumbnails();
    window.m_sizeFilter->setCurrentIndex(2);wait();
    const auto shown=window.m_thumbSequence->toPageSequence().selectAll();
    std::cout<<"filtered view: "<<shown.size()<<" of "<<all.numPages()<<" pages shown, "<<window.m_thumbSequence->selectedItems().size()<<" selected before Ctrl+A"<<std::endl;
    if(shown!=excluded)throw std::runtime_error("filter does not show the excluded pages");
    const PageId leader=window.m_thumbSequence->selectionLeader().id();
    action->trigger();wait();
    const auto selected=window.m_thumbSequence->selectedItems();
    std::cout<<"after Ctrl+A: "<<selected.size()<<" selected"<<std::endl;
    if(selected!=excluded)throw std::runtime_error("Ctrl+A did not select exactly the shown pages");
    if(!leader.isNull()&&window.m_thumbSequence->selectionLeader().id()!=leader)throw std::runtime_error("Ctrl+A changed the current page");
    // The selection is what "Selected pages" in an Apply dialog uses.
    if(window.newPageSelectionAccessor().selectedPages()!=excluded)throw std::runtime_error("Apply dialogs would not see the selection");
    window.m_sizeFilter->setCurrentIndex(0);wait();action->trigger();wait();
    std::cout<<"unfiltered Ctrl+A: "<<window.m_thumbSequence->selectedItems().size()<<" selected"<<std::endl;
    if(window.m_thumbSequence->selectedItems().size()!=all.numPages())throw std::runtime_error("unfiltered Ctrl+A did not select every page");
  }

  // End in a size-sorted list (1.0.77): stays on the last thumbnail, also when the last pages
  // are not up to date in Select Content (they used to sort to the back and jump away on a visit).
  static void endKeySorted(MainWindow& window,const QString& path){
    window.show();window.openProject(path);QTest::qWait(50);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<30000);QTest::qWait(300);};
    wait();
    for(int stage:{4,5}){
      QTest::keyClick(&window,stage==4?Qt::Key_4:Qt::Key_5,Qt::ControlModifier);wait();
      int height=-1;
      for(int i=0;i<window.sortOptions->count();++i)if(window.sortOptions->itemText(i).contains("height",Qt::CaseInsensitive)&&window.sortOptions->itemText(i).contains("ncreas",Qt::CaseInsensitive))height=i;
      if(height<0)for(int i=0;i<window.sortOptions->count();++i)if(window.sortOptions->itemText(i).contains("height",Qt::CaseInsensitive)){height=i;break;}
      if(height<0)throw std::runtime_error("no height sort order in stage "+std::to_string(stage));
      window.sortOptions->setCurrentIndex(height);wait();
      std::cout<<"stage "<<stage<<" sort '"<<window.sortOptions->currentText().toStdString()<<"'"<<std::endl;
      for(int press=1;press<=3;++press){
        QTest::keyClick(&window,Qt::Key_End);wait();
        const PageId current=window.m_thumbSequence->selectionLeader().id();
        const PageId last=window.m_thumbSequence->lastPage().id();
        const auto pages=window.m_thumbSequence->toPageSequence();
        int index=-1,i=0;for(const auto& p:pages){if(p.id()==current)index=i;++i;}
        std::cout<<"  End #"<<press<<": current at "<<index+1<<" of "<<pages.numPages()<<(current==last?" (last)":" (NOT last)")<<std::endl;
        if(current!=last)throw std::runtime_error("End did not stay on the last thumbnail in stage "+std::to_string(stage));
      }
    }
  }

  // Preview mode (1.0.58): Tools > Preview (Ctrl+P) and Preview from the start (Ctrl+Shift+P).
  // 1.0.80: a fill zone added in Fill Zones and Ctrl+P at once: Preview renders the page first
  // instead of showing the output saved before the edit.
  static void previewAfterFill(MainWindow& window,const QString& path){
    window.show();window.openProject(path);QTest::qWait(50);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<60000);QTest::qWait(200);};
    PageInfo page;for(const auto& p:window.allPages())if(QFileInfo(p.imageId().filePath()).completeBaseName()=="page-037")page=p;
    if(page.isNull())throw std::runtime_error("page-037 missing");
    window.switchFilter6();wait();window.goToPage(page.id());wait();  // Output: renders and saves the page
    const QString out=window.m_outFileNameGen.filePathFor(page.id());
    if(!QFileInfo::exists(out))throw std::runtime_error("Output was not saved");
    window.activateWindow();QTest::qWait(100);QTest::keyClick(&window,Qt::Key_3,Qt::AltModifier);wait();
    if(!window.m_stages->outputFilter()->fillZoneTabActive())throw std::runtime_error("Did not enter Fill Zones");
    output::FillZoneEditor* editor=nullptr;for(auto* e:window.findChildren<output::FillZoneEditor*>())if(e->isVisible())editor=e;
    if(!editor)throw std::runtime_error("Fill Zone editor missing");
    const qint64 before=QFileInfo(out).lastModified().toMSecsSinceEpoch();QTest::qWait(1100);  // a later save gets a later time
    const QSizeF size=editor->baseImage().size();
    PropertySet props;props.locateOrCreate<output::FillColorProperty>()->setColor(Qt::black);
    const QPolygonF box(QRectF(size.width()*.45,size.height()*.45,size.width()*.1,size.height()*.1));
    editor->zones().addZone(std::make_shared<EditableSpline>(SerializableSpline(box)),props);editor->zones().commit();
    window.m_previewAction->trigger();QTest::qWait(50);  // at once, before the background export
    if(!window.m_preview)throw std::runtime_error("Ctrl+P opened no preview");
    QElapsedTimer timer;timer.start();
    while((window.m_previewRenderTask||!window.m_previewPending.empty())&&timer.elapsed()<60000)QTest::qWait(20);
    QTest::qWait(300);
    const qint64 after=QFileInfo(out).lastModified().toMSecsSinceEpoch();
    const auto settings=window.m_stages->outputFilter()->settings();const auto stored=settings->getOutputParams(page.id());
    const bool current=stored&&output::FillZoneComparator::equal(stored->fillZones(),settings->fillZonesForPage(page.id()));
    std::cout<<"output saved again: "<<(after>before)<<", saved fill zones current: "<<current<<std::endl;
    if(!(after>before)||!current)throw std::runtime_error("Preview showed the page saved before the fill edit");
    const QImage shown=ImageLoader::load(out);if(shown.isNull())throw std::runtime_error("Output unreadable");
    const QPoint mid(int(size.width()*.5),int(size.height()*.5));
    std::cout<<"center pixel gray "<<qGray(shown.pixel(mid))<<std::endl;
    if(qGray(shown.pixel(mid))>40)throw std::runtime_error("Rendered output does not show the new fill zone");
    window.m_preview->close();QTest::qWait(100);window.closeProjectWithoutSaving();
  }

  static void previewMode(MainWindow& window,const QString& path){
    window.show();window.openProject(path);QTest::qWait(50);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<30000);QTest::qWait(200);};
    auto until=[&](const std::function<bool()>& done,int ms,const char* what){QElapsedTimer timer;timer.start();while(!done()){if(timer.elapsed()>ms)throw std::runtime_error(std::string("timed out: ")+what);QTest::qWait(20);}};
    auto pageNamed=[&](int n){for(const auto& p:window.allPages())if(QFileInfo(p.imageId().filePath()).completeBaseName()==QString("page-%1").arg(n,3,10,QChar('0')))return p;throw std::runtime_error("page missing");};
    wait();
    const QList<QAction*> tools=window.menuDebug->actions();
    if(!tools.contains(window.m_previewAction)||!tools.contains(window.m_previewFromStartAction))throw std::runtime_error("Preview is not in the Tools menu");
    if(window.m_previewAction->shortcut()!=QKeySequence("Ctrl+P")||window.m_previewFromStartAction->shortcut()!=QKeySequence("Ctrl+Shift+P"))throw std::runtime_error("Preview shortcuts are not Ctrl+P and Ctrl+Shift+P");
    const auto all=window.allPages();const int count=int(all.numPages());
    const PageId start=pageNamed(37).id();window.goToPage(start);wait();
    window.m_previewAction->trigger();QTest::qWait(100);
    PagePreviewWindow* preview=window.m_preview;
    if(!preview)throw std::runtime_error("Ctrl+P opened no preview");
    if(!(preview->windowState()&Qt::WindowFullScreen))throw std::runtime_error("preview is not full screen");
    if(int(preview->items().size())!=count)throw std::runtime_error("Ctrl+P preview does not hold every page (or holds covers)");
    if(preview->currentItem().page!=start)throw std::runtime_error("Ctrl+P did not start at the active thumbnail");
    const int i0=preview->currentIndex();
    std::cout<<"Ctrl+P: "<<preview->items().size()<<" pages, starts at "<<preview->currentItem().label.toStdString()<<std::endl;
    auto key=[&](Qt::Key k,Qt::KeyboardModifiers m=Qt::NoModifier){QTest::keyClick(preview,k,m);QTest::qWait(20);};
    key(Qt::Key_PageDown);if(preview->currentIndex()!=i0+1)throw std::runtime_error("Page Down");
    key(Qt::Key_PageUp);key(Qt::Key_PageUp);if(preview->currentIndex()!=i0-1)throw std::runtime_error("Page Up");
    key(Qt::Key_Home);if(preview->currentIndex()!=0)throw std::runtime_error("Home");
    key(Qt::Key_PageUp);if(preview->currentIndex()!=0)throw std::runtime_error("Page Up before the first page");
    key(Qt::Key_End);if(preview->currentIndex()!=count-1)throw std::runtime_error("End");
    {QWheelEvent up(QPointF(50,50),QPointF(50,50),QPoint(),QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(preview,&up);}
    if(preview->currentIndex()!=count-2)throw std::runtime_error("wheel up");
    {QWheelEvent down(QPointF(50,50),QPointF(50,50),QPoint(),QPoint(0,-240),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(preview,&down);}
    if(preview->currentIndex()!=count-1)throw std::runtime_error("wheel down");
    auto goTo=[&](int number,Qt::KeyboardModifiers m){
      bool answered=false;
      QTimer::singleShot(150,[&]{if(auto* d=qobject_cast<QInputDialog*>(QApplication::activeModalWidget())){d->setIntValue(number);d->accept();answered=true;}});
      key(Qt::Key_G,m);until([&]{return answered;},3000,"Go To Page dialog");QTest::qWait(20);
      if(preview->currentIndex()!=number-1)throw std::runtime_error("Go to page");};
    goTo(10,Qt::NoModifier);goTo(20,Qt::ControlModifier);
    std::cout<<"Page Up/Down, Home, End, wheel, G and Ctrl+G work"<<std::endl;
    // [ and ] on a grayscale page change its tone and show it rendered again.
    goTo(12,Qt::NoModifier);
    const PageId toned=preview->currentItem().page;
    auto outputSettings=window.m_stages->outputFilter()->settings();
    {auto color=outputSettings->getParams(toned).colorParams();color.setColorMode(output::PAPER_GRAYSCALE);auto common=color.colorCommonOptions();auto paper=common.paperRestoration();paper.enabled=true;common.setPaperRestoration(paper);color.setColorCommonOptions(common);outputSettings->setColorParams(toned,color);}
    const QString file=preview->currentItem().path;QFile::remove(file);
    const int reloads=preview->reloadCount();
    key(Qt::Key_BracketRight);
    until([&]{return preview->reloadCount()>reloads;},120000,"render after ]");
    until([&]{return !preview->shownImage().isNull();},20000,"rendered page shown");
    const int tone=outputSettings->getParams(toned).colorParams().colorCommonOptions().paperRestoration().tone;
    std::cout<<"] on a grayscale page: tone "<<tone<<", output "<<(QFileInfo::exists(file)?"written":"missing")<<", shown "<<preview->shownImage().width()<<"x"<<preview->shownImage().height()<<std::endl;
    if(tone!=1||!QFileInfo::exists(file))throw std::runtime_error("] did not darken and render the page");
    if(!qEnvironmentVariable("STA_PREVIEW_SHOT").isEmpty())preview->grab().save(qEnvironmentVariable("STA_PREVIEW_SHOT"));
    key(Qt::Key_BracketLeft);until([&]{return preview->reloadCount()>reloads+1;},120000,"render after [");
    if(outputSettings->getParams(toned).colorParams().colorCommonOptions().paperRestoration().tone!=0)throw std::runtime_error("[ did not lighten");
    key(Qt::Key_PageDown);const PageId lastSeen=preview->currentItem().page;
    key(Qt::Key_Escape);QTest::qWait(150);
    if(window.m_preview)throw std::runtime_error("Esc did not close the preview");
    wait();
    if(window.m_thumbSequence->selectionLeader().id()!=lastSeen)throw std::runtime_error("Esc did not go to the page seen last");
    std::cout<<"Esc: back on the page seen last"<<std::endl;
    // Ctrl+Shift+P: from the first page, with the comic book covers around the pages.
    const QString dir=QFileInfo(path).absolutePath();
    QImage cover(300,450,QImage::Format_RGB32);cover.fill(QColor(180,40,40));cover.save(dir+"/preview-front.jpg");cover.fill(QColor(40,40,180));cover.save(dir+"/preview-back.jpg");
    window.m_comicBook.covers[comic::FC]=dir+"/preview-front.jpg";window.m_comicBook.covers[comic::BC]=dir+"/preview-back.jpg";
    window.m_previewFromStartAction->trigger();QTest::qWait(100);preview=window.m_preview;
    if(!preview)throw std::runtime_error("Ctrl+Shift+P opened no preview");
    if(int(preview->items().size())!=count+2||preview->currentIndex()!=0||!preview->currentItem().page.isNull())throw std::runtime_error("Ctrl+Shift+P does not start at the front cover");
    until([&]{return !preview->shownImage().isNull();},20000,"front cover shown");
    key(Qt::Key_PageDown);if(preview->currentItem().page!=all.pageAt(0).id())throw std::runtime_error("the first page does not follow the front cover");
    key(Qt::Key_End);if(!preview->currentItem().page.isNull()||preview->currentItem().label!=QObject::tr("Back cover"))throw std::runtime_error("the back cover is not last");
    std::cout<<"Ctrl+Shift+P: "<<preview->items().size()<<" items, front cover first, back cover last"<<std::endl;
    key(Qt::Key_Escape);QTest::qWait(150);wait();
    if(window.m_thumbSequence->selectionLeader().id()!=all.pageAt(all.numPages()-1).id())throw std::runtime_error("Esc on the back cover did not go to the last page");
    window.m_previewAction->trigger();QTest::qWait(100);
    if(!window.m_preview||window.m_preview->currentItem().page!=all.pageAt(all.numPages()-1).id()||int(window.m_preview->items().size())!=count)throw std::runtime_error("Ctrl+P after Esc does not start at the active thumbnail without covers");
    QTest::keyClick(window.m_preview,Qt::Key_Escape);QTest::qWait(150);
    std::cout<<"Ctrl+P starts at the active thumbnail again"<<std::endl;
  }

  // Panel style (1.0.60): every panel in the six stages is a section like Output's.
  static void panelStyle(MainWindow& window,const QString& path){
    window.show();window.openProject(path);QTest::qWait(50);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<30000);QTest::qWait(250);};
    wait();
    window.resize(1600,1000);window.resizeDocks({window.filterDockWidget},{360},Qt::Horizontal);QTest::qWait(150);  // the user's panel width
    const QString shots=qEnvironmentVariable("STA_PANEL_STYLE_SHOTS");if(!shots.isEmpty())QDir().mkpath(shots);
    QAction* stages[]={window.actionSwitchFilter1,window.actionSwitchFilter2,window.actionSwitchFilter3,window.actionSwitchFilter4,window.actionSwitchFilter5,window.actionSwitchFilter6};
    for(int i=0;i<6;++i){
      stages[i]->trigger();wait();
      QWidget* panel=nullptr;for(auto* w:window.filterOptions->findChildren<FilterOptionsWidget*>())if(w->isVisible())panel=w;
      if(!panel)throw std::runtime_error("no options panel in stage "+std::to_string(i+1));
      QStringList old,sections;
      for(auto* g:panel->findChildren<CollapsibleGroupBox*>()){
        if(!g->isVisibleTo(panel)&&!(g->parentWidget()&&g->parentWidget()->isVisibleTo(panel)))continue;
        if(!g->title().isEmpty())old<<g->title();
        else if(g->parentWidget()&&g->parentWidget()->objectName().endsWith("Section"))sections<<g->objectName();
      }
      std::cout<<"stage "<<i+1<<" ("<<panel->metaObject()->className()<<"): sections "<<sections.join(", ").toStdString()<<std::endl;
      if(!old.isEmpty())throw std::runtime_error("old-style panels in stage "+std::to_string(i+1)+": "+old.join(", ").toStdString());
      if(sections.isEmpty())throw std::runtime_error("no sections in stage "+std::to_string(i+1));
      // 1.0.61: labels in the panels have no colon.
      QStringList colons;for(auto* l:panel->findChildren<QLabel*>())if(l->text().trimmed().endsWith(':'))colons<<l->text();
      if(!colons.isEmpty())throw std::runtime_error("labels with a colon in stage "+std::to_string(i+1)+": "+colons.join(" | ").toStdString());
      if(i==2){
        // 1.0.62: Deskew is one centred block: right-aligned labels, equal buttons and angle fields.
        auto* group=panel->findChild<QWidget*>("deskewGroupBox");
        if(group&&qobject_cast<CollapsibleGroupBox*>(group)->isCollapsed()){qobject_cast<CollapsibleGroupBox*>(group)->setCollapsed(false);QTest::qWait(100);}
        QStringList names={"gridViewBtn","frameViewBtn","autoBtn","manualBtn","obliqueAutoBtn","obliqueManualBtn","angleSpinBox","obliqueSpinBox"};
        QSet<int> widths;int right=0;for(const auto& n:names){auto* w=group->findChild<QWidget*>(n);widths<<w->width();if(n.endsWith("ManualBtn")||n=="manualBtn"||n=="frameViewBtn")right=std::max(right,w->mapTo(group,QPoint(w->width(),0)).x());}
        QSet<int> labelRights;int left=1<<30;for(const char* n:{"viewLabel","rotationLabel","angleLabel","obliqueModeLabel","obliqueLabel"}){auto* l=group->findChild<QLabel*>(n);const QRect text=l->fontMetrics().boundingRect(l->text());const int r=l->mapTo(group,QPoint(l->width(),0)).x()-std::max(0,l->indent());labelRights<<r;left=std::min(left,r-text.width());}
        std::cout<<"Deskew block: control widths "<<widths.size()<<" distinct ("<<*widths.begin()<<" px), label right edges "<<labelRights.size()<<" distinct, "<<left<<" px free left, "<<group->width()-right<<" px right"<<std::endl;
        if(widths.size()!=1){QStringList each;for(const auto& n:names){auto* c=group->findChild<QWidget*>(n);each<<QString("%1 %2 (min %3 max %4 hint %5 minhint %6)").arg(n).arg(c->width()).arg(c->minimumWidth()).arg(c->maximumWidth()).arg(c->sizeHint().width()).arg(c->minimumSizeHint().width());}throw std::runtime_error("Deskew buttons and angle fields are not the same width: "+each.join(", ").toStdString());}
        // 1.0.63: compact, 10 px less on each side of the widest button (Manual); angle values centred.
        int natural=0;for(const char* n:{"gridViewBtn","frameViewBtn","autoBtn","manualBtn","obliqueAutoBtn","obliqueManualBtn"}){QPushButton plain(group->findChild<QPushButton*>(n)->text(),group);plain.ensurePolished();natural=std::max(natural,plain.sizeHint().width());}
        std::cout<<"Deskew buttons: "<<*widths.begin()<<" px, widest natural "<<natural<<" px"<<std::endl;
        if(*widths.begin()!=natural-20)throw std::runtime_error("Deskew buttons are not 20 px narrower than the widest button");
        for(const char* n:{"angleSpinBox","obliqueSpinBox"})if(!(group->findChild<QAbstractSpinBox*>(n)->alignment()&Qt::AlignHCenter))throw std::runtime_error("Deskew angle value is not centred");
        if(labelRights.size()!=1)throw std::runtime_error("Deskew labels are not right-aligned together");
        if(std::abs(left-(group->width()-right))>14)throw std::runtime_error("the Deskew block is not centred");
        auto* check=group->findChild<QWidget*>("topEdgeCheckBox");const int cl=check->mapTo(group,QPoint()).x(),cr=group->width()-(cl+check->width());
        if(std::abs(cl-cr)>14)throw std::runtime_error("the top-edge checkbox is not centred");
      }
      if(i==3){
        // 1.0.64: Select Content compact like Deskew. Each box: Auto, Manual, Disable on one centred row;
        // the Deskew section: Auto deskew and Auto oblique on one row, Reset centred below.
        for(const char* n:{"pageBoxGroup","contentBoxGroup","geometryGroup"})if(auto* g=panel->findChild<CollapsibleGroupBox*>(n);g&&g->isCollapsed()){g->setCollapsed(false);QTest::qWait(100);}
        auto natural=[&](const QStringList& names){int m=0;for(const auto& n:names){QPushButton plain(panel->findChild<QPushButton*>(n)->text(),panel);plain.ensurePolished();m=std::max(m,plain.sizeHint().width());}return m;};
        auto centreOf=[&](QWidget* w,QWidget* in){return w->mapTo(in,QPoint(w->width()/2,0)).x();};
        const QStringList boxes={"pageDetectAutoBtn","pageDetectManualBtn","pageDetectDisableBtn","contentDetectAutoBtn","contentDetectManualBtn","contentDetectDisableBtn"};
        const int boxWidth=natural(boxes)-20;
        for(int b=0;b<2;++b){
          QWidget* w[3];for(int k=0;k<3;++k)w[k]=panel->findChild<QWidget*>(boxes[b*3+k]);
          QWidget* group=w[0]->parentWidget();
          for(int k=0;k<3;++k)if(w[k]->width()!=boxWidth)throw std::runtime_error(boxes[b*3+k].toStdString()+" is not the compact width");
          const int y=w[0]->mapTo(group,QPoint()).y();
          for(int k=1;k<3;++k){if(w[k]->mapTo(group,QPoint()).y()!=y)throw std::runtime_error("box buttons are not on one row");if(w[k]->mapTo(group,QPoint()).x()<=w[k-1]->mapTo(group,QPoint()).x())throw std::runtime_error("box buttons are not in the order Auto, Manual, Disable");}
          if(std::abs(centreOf(w[1],group)-group->width()/2)>14)throw std::runtime_error("box button row is not centred");
        }
        const QStringList geo={"geometryAutoDeskewButton","geometryAutoObliqueButton","geometryResetButton"};
        int textNeeds=0;for(const auto& n:geo){QPushButton bare(panel->findChild<QPushButton*>(n)->text(),panel);bare.setStyleSheet("QPushButton { min-width: 0px; }");bare.ensurePolished();textNeeds=std::max(textNeeds,bare.sizeHint().width());}
        const int geoWidth=std::max(natural(geo)-20,textNeeds);QWidget* g[3];for(int k=0;k<3;++k){g[k]=panel->findChild<QWidget*>(geo[k]);if(g[k]->width()!=geoWidth)throw std::runtime_error(geo[k].toStdString()+" is not the compact width");}
        QWidget* group=g[0]->parentWidget();
        if(g[0]->mapTo(group,QPoint()).y()!=g[1]->mapTo(group,QPoint()).y()||g[2]->mapTo(group,QPoint()).y()<=g[0]->mapTo(group,QPoint()).y())throw std::runtime_error("Deskew section: Reset is not below Auto deskew and Auto oblique");
        const int pairCentre=(centreOf(g[0],group)+centreOf(g[1],group))/2;
        if(std::abs(centreOf(g[2],group)-pairCentre)>2||std::abs(pairCentre-group->width()/2)>14)throw std::runtime_error("Deskew section rows are not centred");
        std::cout<<"Select Content: box buttons "<<boxWidth<<" px in the order Auto, Manual, Disable; Deskew buttons "<<geoWidth<<" px, Reset centred below"<<std::endl;
      }
      if(!shots.isEmpty())panel->grab().save(QString("%1/stage%2.png").arg(shots).arg(i+1));
    }
    // Trim scan starts closed in every project, even after it was opened.
    window.actionSwitchFilter1->trigger();wait();
    auto* trim=window.findChild<CollapsibleGroupBox*>("trimGroupBox");
    if(!trim||!trim->isCollapsed())throw std::runtime_error("Trim scan is not collapsed when the project opens");
    trim->setCollapsed(false);QTest::qWait(50);
    window.closeProjectWithoutSaving();QTest::qWait(100);window.openProject(path);wait();
    window.actionSwitchFilter1->trigger();wait();
    trim=window.findChild<CollapsibleGroupBox*>("trimGroupBox");
    if(!trim||!trim->isCollapsed())throw std::runtime_error("Trim scan stays open in the next project");
    std::cout<<"Trim scan collapsed when a project opens, also after it was opened before"<<std::endl;
    // Select Content: Page Box and Content Box each apply only their own box.
    window.actionSwitchFilter4->trigger();wait();
    for(const char* name:{"applyPageBoxButton","applyToBtn"}){
      QPushButton* button=nullptr;  // other stages have an applyToBtn too
      for(auto* w:window.findChildren<QPushButton*>(name))for(QWidget* up=w;up;up=up->parentWidget())if(QString::fromLatin1(up->metaObject()->className())=="select_content::OptionsWidget")button=w;
      if(!button)throw std::runtime_error(std::string("missing ")+name);
      auto* group=qobject_cast<CollapsibleGroupBox*>(button->parentWidget()->parentWidget()->findChild<CollapsibleGroupBox*>());
      if(group&&group->isCollapsed())group->setCollapsed(false);QTest::qWait(30);
      button->click();QTest::qWait(150);
      QDialog* dialog=nullptr;for(auto* w:QApplication::topLevelWidgets())if(QString::fromLatin1(w->metaObject()->className())=="select_content::ApplyDialog"&&w->isVisible())dialog=qobject_cast<QDialog*>(w);
      if(!dialog)throw std::runtime_error(std::string("no Apply dialog from ")+name);
      auto* pageBox=dialog->findChild<QCheckBox*>("applyPageBoxOption");auto* contentBox=dialog->findChild<QCheckBox*>("applyContentBoxOption");
      const bool wantPage=std::string(name)=="applyPageBoxButton";
      std::cout<<name<<": "<<dialog->windowTitle().toStdString()<<std::endl;
      if(pageBox->isChecked()!=wantPage||contentBox->isChecked()==wantPage)throw std::runtime_error(std::string("wrong box applied by ")+name);
      dialog->reject();QTest::qWait(50);
    }
  }

  // UI consistency (1.0.65, audit UI-008/023/024/026/029/031 and the cross-application rules): every
  // visible text, icon-only button and disabled control in the stages, the Output tabs, the menus and
  // the main dialogs. Rules: "…" not "..." and no space before it; "×" in dimensions; US spelling;
  // sentence case; icon-only buttons have a tooltip and an accessible name; disabled controls say why.
  struct UiIssues{
    QStringList list;QSet<QString> seen;QStringList disabled;
    static QString plain(QString t){t.replace("&&","&");t.remove(QRegularExpression("<[^>]*>"));t.replace("&amp;","&");t.replace("&nbsp;"," ");return t.simplified();}
    static bool titleCase(const QString& text){
      static const QSet<QString> keep=[]{QSet<QString> k;for(const auto& w:QStringLiteral("ScanTailor Alternative DPI TIFF TIF PNG JPG JPEG PDF CBZ CBR DjVu OpenGL CPU GPU RAM OK ComicInfo Explorer Windows Qt Ctrl Shift Alt Esc Home End PgUp PgDown PgDn Enter Tab Del Fix Orientation Split Pages Deskew Select Content Margins Output Sauvola Wolf Otsu Bradley EdgeDiv Savitzky Golay Gaussian Frame Grid Auto Manual Off On L R I II X Y FC IFC IBC BC Thumbnails Fill Zones Default Parameters Picture Dewarping Despeckling Undo Redo Advanced Lead Joseph Artsimovich Tools Photoshop Hebrew Arabic Ctrl-click Shift-drag").split(' '))k<<w;return k;}();
      for(const QString& sentence:text.split(QRegularExpression("[.:!?•;()\\[\\]\"“”]|\\s-\\s"),Qt::SkipEmptyParts)){
        QStringList words;auto it=QRegularExpression("[A-Za-z][A-Za-z'&-]*").globalMatch(sentence);while(it.hasNext())words<<it.next().captured();
        if(words.size()<2||sentence.size()>60)continue;
        int caps=0,lower=0;for(int i=1;i<words.size();++i){const QString& w=words[i];if(keep.contains(w)||keep.contains(w.section(QChar(0x2d),0,0))||w==w.toUpper())continue;if(w[0].isUpper())++caps;else ++lower;}
        if(caps>=1&&(caps>=lower||words.size()<=4))return true;
      }
      return false;
    }
    void text(const QString& where,const QString& raw){
      const QString t=plain(raw);if(t.isEmpty())return;
      auto add=[&](const char* rule){const QString line=QString("%1: %2: \"%3\"").arg(where,rule,t.left(90));if(!seen.contains(line)){seen<<line;list<<line;}};
      if(t.contains("...")||t.contains(QString(" ")+QChar(0x2026)))add("ellipsis");
      if(t.contains(QRegularExpression("\\d\\s*x\\s*\\d")))add("dimension x");
      if(t.contains(QRegularExpression("\\b(\\w*colour\\w*|centre\\w*|\\w*metres?|grey\\w*|behaviour\\w*|\\w*isation|artefact\\w*|cancelled|favour\\w*|labelled|(normal|optim|recogn|initial|organ|custom|minim|maxim|synchron|visual|colour|real|util|summar|special|categor|prior)is(e|es|ed|ing))\\b",QRegularExpression::CaseInsensitiveOption)))add("UK spelling");
      if(t.contains(QRegularExpression("\\b(B&W|b&w|BW|Scan Tailor|DJVU|[Ff]ilter options|Relinking)\\b")))add("glossary");
      if(titleCase(t))add("Title Case");
    }
    static bool control(QWidget* w){return qobject_cast<QAbstractButton*>(w)||qobject_cast<QComboBox*>(w)||qobject_cast<QAbstractSpinBox*>(w)||qobject_cast<QLineEdit*>(w)||qobject_cast<QAbstractSlider*>(w);}
    void widgets(QWidget* top,const QString& where){
      QList<QWidget*> all=top->findChildren<QWidget*>();all.prepend(top);
      text(where+" title",top->windowTitle());
      for(QWidget* w:all){
        if(w!=top&&!w->isVisibleTo(top))continue;
        if(w->objectName().startsWith("qt_")||qobject_cast<QScrollBar*>(w)||(w->parentWidget()&&(qobject_cast<QTabBar*>(w->parentWidget())||qobject_cast<QAbstractSpinBox*>(w->parentWidget())||qobject_cast<QComboBox*>(w->parentWidget()))))continue;
        const QString name=where+" "+(w->objectName().isEmpty()?QString(w->metaObject()->className()):w->objectName());
        if(!w->objectName().startsWith("namedFillSlot"))text(name+" tooltip",w->toolTip());  // preset names are the user's own
        if(auto* l=qobject_cast<QLabel*>(w))text(name,l->text());
        if(auto* g=qobject_cast<QGroupBox*>(w))text(name,g->title());
        if(auto* e=qobject_cast<QLineEdit*>(w))text(name+" placeholder",e->placeholderText());
        if(auto* c=qobject_cast<QComboBox*>(w))for(int i=0;i<c->count();++i)text(name+" item",c->itemText(i));
        if(auto* b=qobject_cast<QTabBar*>(w))for(int i=0;i<b->count();++i){text(name+" tab",b->tabText(i));text(name+" tab tooltip",b->tabToolTip(i));}
        if(auto* b=qobject_cast<QAbstractButton*>(w)){
          text(name,b->text());
          const QString shown=b->text().trimmed();
          if(!qobject_cast<QCheckBox*>(b)&&!qobject_cast<QRadioButton*>(b)&&(shown.isEmpty()||shown=="..."||shown==QString(QChar(0x2026)))){
            if(b->toolTip().trimmed().isEmpty())list<<name+": icon-only button without tooltip";
            if(b->accessibleName().trimmed().isEmpty())list<<name+": icon-only button without accessible name";
          }
        }
        if(control(w)&&!w->isEnabled()){
          // The reason belongs to the widget that was disabled: the control itself or the ancestor
          // with WA_ForceDisabled. It is set with setDisabledReason() or worded as a condition.
          QWidget* cause=w;while(cause&&!cause->testAttribute(Qt::WA_ForceDisabled))cause=(cause==top?nullptr:cause->parentWidget());
          if(!cause)continue;  // the whole window or dialog is disabled
          static const QRegularExpression condition("^(Available|Used when|Used with|Not used|Not available|Turn on|Turn off|Select|Choose|Only|Requires|Change|Some pages)|first\\.|while ",QRegularExpression::CaseInsensitiveOption);
          const QString tip=plain(cause->toolTip());
          const QString causeName=cause==w?QString():" (via "+(cause->objectName().isEmpty()?QString(cause->metaObject()->className()):cause->objectName())+")";
          if(cause->property("disabledReason").isValid()||tip.contains(condition))disabled<<name+causeName+": "+tip.left(120);
          else list<<name+causeName+": disabled without a reason"+(tip.isEmpty()?QString():" (tooltip: "+tip.left(60)+")");
        }
      }
    }
    void menus(QMenuBar* bar){
      std::function<void(QMenu*,QString)> walk=[&](QMenu* m,const QString& path){for(QAction* a:m->actions()){if(a->isSeparator())continue;const QString t=QString(a->text()).remove('&');text(path+" > "+t,t);text(path+" > "+t+" tooltip",a->toolTip()==QString(a->text()).remove('&')?QString():a->toolTip());if(a->menu())walk(a->menu(),path+" > "+t);}};
      for(QAction* a:bar->actions())if(a->menu())walk(a->menu(),QString(a->text()).remove('&'));
    }
  };
  // 1.0.71: every installed language loads; each stage shows translated texts that fit.
  static int widest(const QFontMetrics& fm,const QString& t){int m=0;for(const auto& line:t.split(QChar(10)))m=std::max(m,fm.horizontalAdvance(line));return m;}
  static std::set<QString> stageTexts(const QString& path,std::vector<QString>* clipped,std::vector<int>* panelWidths=nullptr,std::vector<QString>* widestRows=nullptr){
    MainWindow window;window.show();window.openProject(path);QTest::qWait(50);
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<60000);QTest::qWait(250);};
    wait();window.resize(1600,1000);
    std::set<QString> texts;
    QAction* stages[]={window.actionSwitchFilter1,window.actionSwitchFilter2,window.actionSwitchFilter3,window.actionSwitchFilter4,window.actionSwitchFilter5,window.actionSwitchFilter6};
    // 1.0.73: one pass first, as after a first session: every stage seen once, every section open.
    for(QAction* stage:stages){stage->trigger();wait();for(auto* g:window.findChildren<CollapsibleGroupBox*>())if(g->isVisible()&&g->isCollapsed())g->setCollapsed(false);QTest::qWait(100);}
    for(QAction* stage:stages){stage->trigger();wait();
      for(auto* g:window.findChildren<CollapsibleGroupBox*>())if(g->isVisible()&&g->isCollapsed())g->setCollapsed(false);
      QTest::qWait(100);
      for(QWidget* w:window.findChildren<QWidget*>()){
        if(!w->isVisible())continue;
        QString t;bool wraps=false;
        if(auto* l=qobject_cast<QLabel*>(w)){t=l->text();wraps=l->wordWrap();}
        else if(auto* b=qobject_cast<QAbstractButton*>(w))t=b->text();
        else if(auto* g=qobject_cast<QGroupBox*>(w))t=g->title();
        t=t.trimmed();if(t.isEmpty()||t.contains('<'))continue;
        texts.insert(t);
        if(clipped&&!wraps&&w->width()>0&&widest(w->fontMetrics(),t)>w->contentsRect().width()+1&&
           (qobject_cast<QLabel*>(w)||qobject_cast<QPushButton*>(w)||qobject_cast<QCheckBox*>(w)||qobject_cast<QRadioButton*>(w)))
          clipped->push_back(QString("%1 \"%2\" needs %3 px, has %4").arg(w->metaObject()->className(),t).arg(widest(w->fontMetrics(),t)).arg(w->contentsRect().width()));
      }
      if(panelWidths){
        // 1.0.72: the narrowest the panel gets, and the widest row (what sets that width).
        window.resizeDocks({window.filterDockWidget},{1},Qt::Horizontal);QTest::qWait(150);
        auto* area=window.filterOptions->findChild<QScrollArea*>();QWidget* view=area?area->viewport():window.filterOptions;
        panelWidths->push_back(window.filterDockWidget->width());  // the panel itself (a scroll bar takes room inside it)
        // STA_LANG_WIDEST: name the widgets that need the most width in the panel (1.0.94).
        if(qEnvironmentVariableIsSet("STA_LANG_WIDEST")){std::vector<std::pair<int,QString>> wide;
          for(QWidget* w:window.filterDockWidget->findChildren<QWidget*>()){if(!w->isVisible())continue;{bool leaf=true;for(QWidget* c:w->findChildren<QWidget*>(Qt::FindDirectChildrenOnly))if(c->isVisible()){leaf=false;break;}if(!leaf&&!qobject_cast<QAbstractButton*>(w)&&!qobject_cast<QComboBox*>(w)&&!qobject_cast<QAbstractSpinBox*>(w))continue;}const int need=w->mapTo(window.filterDockWidget,QPoint()).x()+w->minimumSizeHint().width();
            QString t;if(auto* b=qobject_cast<QAbstractButton*>(w))t=b->text();else if(auto* l=qobject_cast<QLabel*>(w))t=l->text().left(60);
            wide.push_back({need,QString("%1 %2 \"%3\"").arg(w->metaObject()->className(),w->objectName(),t)});}
          std::sort(wide.rbegin(),wide.rend());for(size_t k=0;k<wide.size()&&k<6;++k)std::cout<<"    needs "<<wide[k].first<<": "<<wide[k].second.toStdString()<<std::endl;}
        if(qEnvironmentVariableIsSet("STA_LANG_WIDEST")&&window.m_optionsWidget){QWidget* panel=window.m_optionsWidget;std::cout<<"    panel min "<<panel->minimumSizeHint().width()<<":";
          for(QWidget* w=panel;w;){QWidget* best=nullptr;int bestNeed=-1;
            for(QWidget* c:w->findChildren<QWidget*>(Qt::FindDirectChildrenOnly)){if(!c->isVisibleTo(panel))continue;const int need=c->mapTo(panel,QPoint()).x()+c->minimumSizeHint().width();if(need>bestNeed){bestNeed=need;best=c;}}
            if(!best)break;QString t;if(auto* b=qobject_cast<QAbstractButton*>(best))t=b->text();else if(auto* l=qobject_cast<QLabel*>(best))t=l->text().left(50);else if(auto* g=qobject_cast<QGroupBox*>(best))t=g->title();
            std::cout<<" > "<<best->metaObject()->className()<<"("<<best->objectName().toStdString()<<(t.isEmpty()?"":" \""+t.toStdString()+"\"")<<") "<<bestNeed;w=best;}
          std::cout<<std::endl;}
        // The widest row: the horizontal layout that needs the most room (left edge + minimum width).
        int best=0;QString what;
        for(auto* l:view->findChildren<QHBoxLayout*>()){
          QWidget* owner=l->parentWidget();if(!owner||!owner->isVisibleTo(view))continue;
          const int need=owner->mapTo(view,l->geometry().topLeft()).x()+l->minimumSize().width();
          if(need<=best)continue;
          QStringList parts;
          for(int k=0;k<l->count();++k)if(QWidget* w=l->itemAt(k)->widget()){
            if(auto* b=qobject_cast<QAbstractButton*>(w))parts<<b->text();else if(auto* t=qobject_cast<QLabel*>(w))parts<<t->text();}
          best=need;what=QString("%1 px: %2").arg(need).arg(parts.join(" | ").simplified());
        }
        // Single labels and buttons that do not wrap.
        for(auto* w:view->findChildren<QWidget*>()){
          if(!w->isVisibleTo(view))continue;QString t;
          if(auto* l=qobject_cast<QLabel*>(w)){if(l->wordWrap())continue;t=l->text();}else if(auto* b=qobject_cast<QAbstractButton*>(w))t=b->text();else if(auto* c=qobject_cast<QComboBox*>(w))t="combo: "+c->currentText();else continue;
          if(qEnvironmentVariableIsSet("STA_WIDTH_DUMP")&&std::max(w->minimumWidth(),w->minimumSizeHint().width())>120)std::cout<<"      dump "<<w->mapTo(view,QPoint(0,0)).x()<<"+"<<std::max(w->minimumWidth(),w->minimumSizeHint().width())<<" "<<t.simplified().toStdString()<<std::endl;
          const int need=w->mapTo(view,QPoint(0,0)).x()+std::max(w->minimumWidth(),w->minimumSizeHint().width());
          if(need>best&&!t.trimmed().isEmpty()){best=need;what=QString("%1 px: %2").arg(need).arg(t.simplified());}
        }
        if(widestRows)widestRows->push_back(what);
        window.resizeDocks({window.filterDockWidget},{360},Qt::Horizontal);QTest::qWait(100);
      }
    }
    for(QAction* a:window.menuBar()->actions()){texts.insert(a->text().remove('&'));if(a->menu())for(QAction* b:a->menu()->actions())if(!b->text().isEmpty())texts.insert(b->text().remove('&'));}
    window.close();return texts;
  }

  static void languages(const QString& path){
    auto* app=static_cast<Application*>(qApp);
    const std::list<QString> list=app->getLanguagesList();
    std::cout<<"languages:";for(const auto& l:list)std::cout<<" "<<l.toStdString();std::cout<<std::endl;
    for(const char* want:{"de","es","fr","it","ja","ko","pl","pt","ru"})
      if(std::find(list.begin(),list.end(),QString(want))==list.end())throw std::runtime_error(std::string("language not found: ")+want);
    {SettingsDialog dialog;auto* box=dialog.findChild<QComboBox*>("languageBox");
     if(!box||!box->isEnabled()||box->count()<9)throw std::runtime_error("Settings language list not enabled with all languages");
     std::cout<<"Settings lists:";for(int i=0;i<box->count();++i)std::cout<<" "<<box->itemText(i).toStdString();std::cout<<std::endl;}
    app->installLanguage("en");
    // 1.0.72: a row of equal-width buttons too wide for the panel stacks them, centered.
    {QWidget host;auto* box=new QVBoxLayout(&host);auto* one=new QPushButton("A rather long first label",&host);auto* two=new QPushButton("Second long label",&host);
     QHBoxLayout* row=centredRow({one,two});box->addLayout(row);compactEqualWidths(&host,{one,two},20,{row},200);
     host.resize(400,200);host.show();QTest::qWait(50);
     if(row->direction()!=QBoxLayout::TopToBottom||one->y()==two->y()||std::abs(one->geometry().center().x()-two->geometry().center().x())>1)throw std::runtime_error("a too wide button row is not stacked and centered");
     QWidget host2;auto* box2=new QVBoxLayout(&host2);auto* a1=new QPushButton("Auto",&host2);auto* a2=new QPushButton("Manual",&host2);
     QHBoxLayout* row2=centredRow({a1,a2});box2->addLayout(row2);compactEqualWidths(&host2,{a1,a2},20,{row2},200);host2.show();QTest::qWait(50);
     if(row2->direction()!=QBoxLayout::LeftToRight||a1->y()!=a2->y())throw std::runtime_error("a short button row was stacked");
     std::cout<<"button rows: a too wide row stacks, a short row stays"<<std::endl;}
    std::vector<int> englishWidths;
    const std::set<QString> english=stageTexts(path,nullptr,&englishWidths);
    std::cout<<"en panel widths:";for(int w:englishWidths)std::cout<<" "<<w;std::cout<<std::endl;
    if(*std::max_element(englishWidths.begin(),englishWidths.end())-*std::min_element(englishWidths.begin(),englishWidths.end())>1)throw std::runtime_error("English panel width changes between stages");
    // Texts that are the same in every language: names, codes, numbers.
    static const QRegularExpression neutral("^([0-9 .,:%x×°+\\-/()…?]*|[A-Z0-9]{1,4}|DPI|OK|Otsu|Sauvola|Wolf|Fox|Window|Bradley|Grad|EdgePlus|BlurDiv|EdgeDiv|ScanTailor.*|Auto|Normal|Manual|Ctrl.*|Alt.*|Shift.*|[0-9]+ × [0-9]+ mm|page-[0-9]+)$");
    // Words spelled the same in that language.
    const std::map<QString,QStringList> sameWord{{"de",{"Filter:"}},{"es",{"Color"}},{"it",{"File"}},{"fr",{"Angle","Mode","Oblique","Rotation","Auto oblique"}}};
    int failures=0;
    for(const char* lang:{"de","es","fr","it","ja","ko","pl","pt","ru"}){  // pt complete since 1.0.94
      app->installLanguage(lang);
      if(app->getCurrentLocale()!=lang)throw std::runtime_error(std::string("could not load ")+lang);
      std::vector<QString> clipped;std::vector<int> widths;std::vector<QString> rows;
      const std::set<QString> texts=stageTexts(path,&clipped,&widths,&rows);
      // 1.0.72: a translation may make a stage panel at most 40 px wider than in English.
      std::cout<<lang<<" panel widths:";for(int w:widths)std::cout<<" "<<w;std::cout<<std::endl;
      for(size_t i=0;i<widths.size()&&i<englishWidths.size();++i)
        if(widths[i]>englishWidths[i]+40)clipped.push_back(QString("stage %1 panel %2 px (English %3 px), widest: %4").arg(i+1).arg(widths[i]).arg(englishWidths[i]).arg(rows[i]));
      // 1.0.73: one width in all six stages, so the panel does not jump when you switch stages.
      if(!widths.empty()&&*std::max_element(widths.begin(),widths.end())-*std::min_element(widths.begin(),widths.end())>1)
        clipped.push_back(QString("panel width changes between stages: %1 to %2 px").arg(*std::min_element(widths.begin(),widths.end())).arg(*std::max_element(widths.begin(),widths.end())));
      std::vector<QString> same;for(const auto& t:texts)if(english.count(t)&&!neutral.match(t).hasMatch()&&!(sameWord.count(QString(lang))&&sameWord.at(QString(lang)).contains(t)))same.push_back(t);
      std::cout<<lang<<": "<<texts.size()<<" texts, "<<same.size()<<" still English, "<<clipped.size()<<" cut off"<<std::endl;
      for(size_t i=0;i<same.size()&&i<12;++i)std::cout<<"    english: "<<same[i].toStdString()<<std::endl;
      for(size_t i=0;i<clipped.size()&&i<12;++i)std::cout<<"    cut: "<<clipped[i].toStdString()<<std::endl;
      if(!same.empty()||!clipped.empty())++failures;
    }
    app->installLanguage("en");
    if(failures)throw std::runtime_error(std::to_string(failures)+" languages show English or cut-off texts");
    std::cout<<"Languages: all checks passed"<<std::endl;
  }

  static void uiConsistency(MainWindow& window,const QString& path){
    window.show();window.openProject(path);QTest::qWait(50);
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<30000);QTest::qWait(250);};
    wait();window.resize(1600,1000);window.resizeDocks({window.filterDockWidget},{360},Qt::Horizontal);QTest::qWait(150);
    UiIssues issues;
    QAction* stages[]={window.actionSwitchFilter1,window.actionSwitchFilter2,window.actionSwitchFilter3,window.actionSwitchFilter4,window.actionSwitchFilter5,window.actionSwitchFilter6};
    for(int i=0;i<6;++i){
      stages[i]->trigger();wait();
      for(auto* g:window.filterOptions->findChildren<CollapsibleGroupBox*>())if(g->isCollapsed()){g->setCollapsed(false);}
      QTest::qWait(100);
      issues.widgets(&window,QString("stage %1").arg(i+1));
      if(!qEnvironmentVariable("STA_UI_SHOTS").isEmpty()){QDir().mkpath(qEnvironmentVariable("STA_UI_SHOTS"));window.grab().save(QString("%1/stage%2.png").arg(qEnvironmentVariable("STA_UI_SHOTS")).arg(i+1));}
      // UI-002 (1.0.67): at the narrowest panel nothing sticks out past the edge or is squeezed.
      {
        window.resizeDocks({window.filterDockWidget},{1},Qt::Horizontal);QTest::qWait(150);
        auto* area=window.filterOptions->findChild<QScrollArea*>();QWidget* view=area?area->viewport():window.filterOptions;
        const int edge=view->width();int widest=0;
        for(auto* w:view->findChildren<QWidget*>()){
          if(!w->isVisibleTo(view)||w->width()<=0||qobject_cast<QScrollBar*>(w)||w->objectName().startsWith("qt_"))continue;
          if(w->parentWidget()&&(qobject_cast<QAbstractSpinBox*>(w->parentWidget())||qobject_cast<QComboBox*>(w->parentWidget())))continue;
          const int right=w->mapTo(view,QPoint(w->width(),0)).x();widest=std::max(widest,right);
          const QString name=QString("stage %1 at %2 px: %3").arg(i+1).arg(edge).arg(w->objectName().isEmpty()?QString(w->metaObject()->className()):w->objectName());
          if(right>edge+1)issues.list<<name+QString(" sticks out by %1 px").arg(right-edge);
          const bool squeezable=qobject_cast<QLabel*>(w)&&qobject_cast<QLabel*>(w)->wordWrap();
          if(!squeezable&&(qobject_cast<QAbstractButton*>(w)||qobject_cast<QComboBox*>(w)||qobject_cast<QLabel*>(w))&&w->width()+1<w->minimumSizeHint().width())
            issues.list<<name+QString(" squeezed to %1 of %2 px").arg(w->width()).arg(w->minimumSizeHint().width());
        }
        std::cout<<"stage "<<i+1<<": narrowest panel "<<edge<<" px, content to "<<widest<<" px"<<std::endl;
        if(i==5&&!qEnvironmentVariable("STA_NARROW_SHOT").isEmpty())window.filterOptions->grab().save(qEnvironmentVariable("STA_NARROW_SHOT"));
        window.resizeDocks({window.filterDockWidget},{360},Qt::Horizontal);QTest::qWait(100);
      }
      if(i==3){
        // UI-022 (1.0.67): the Deskew section shows this page's values and links to the Deskew stage.
        auto* values=window.filterOptions->findChild<QLabel*>("geometryValues");auto* link=window.filterOptions->findChild<QLabel*>("geometryEditInDeskew");
        const QString text=values?values->text():QString();
        std::cout<<"Select Content Deskew section: \""<<text.toStdString()<<"\", link \""<<(link?UiIssues::plain(link->text()).toStdString():std::string())<<"\""<<std::endl;
        if(!text.contains(QRegularExpression(QString::fromUtf8("^Rotation -?\\d+[.,]\\d\\d\u00b0 \\((Auto|Manual)\\) \u00b7 Oblique -?\\d+[.,]\\d\\d\u00b0 \\((Auto|Manual)\\)$"))))issues.list<<"UI-022: Deskew section values missing: "+text;
        if(!link||!link->text().contains("Ctrl+3"))issues.list<<"UI-022: no Edit in Deskew link with Ctrl+3";
        else{QMetaObject::invokeMethod(link,"linkActivated",Q_ARG(QString,"#deskew"));wait();if(window.m_curFilter!=2)issues.list<<"UI-022: Edit in Deskew did not open the Deskew stage";stages[3]->trigger();wait();}
      }
      if(i==5){
        // 1.0.68: the Output view tabs stay on the right edge of the image (the user's choice).
        for(auto* t:window.findChildren<QTabWidget*>())if(t->count()>=4&&t->isVisible()&&t->tabPosition()!=QTabWidget::East)issues.list<<"Output view tabs are not on the right edge";
        // The image view is rebuilt on a tab switch: look the tab widget up again every time.
        auto tabs=[&]()->QTabWidget*{for(auto* t:window.findChildren<QTabWidget*>())if(t->count()>=4&&t->isVisible())return t;return nullptr;};
        const int count=tabs()?tabs()->count():0;
        for(int k=0;k<count;++k){QTabWidget* t=tabs();if(!t||!t->isTabEnabled(k))continue;const QString name=t->tabText(k);t->setCurrentIndex(k);wait();issues.widgets(&window,"output tab "+name);}
        if(QTabWidget* t=tabs()){t->setCurrentIndex(0);wait();}
      }
    }
    // 1.0.66: long tooltips wrap into short lines (Output is the current stage here).
    {
      QWidget* longest=nullptr;for(auto* w:window.filterOptions->findChildren<QWidget*>())if(w->isVisible()&&!Qt::mightBeRichText(w->toolTip())&&(!longest||w->toolTip().size()>longest->toolTip().size()))longest=w;
      if(!longest||longest->toolTip().size()<=120)issues.list<<"tooltip wrap: no long tooltip found to test";
      else{
        QHelpEvent help(QEvent::ToolTip,QPoint(5,5),longest->mapToGlobal(QPoint(5,5)));QApplication::sendEvent(longest,&help);QTest::qWait(300);
        QLabel* tip=nullptr;for(auto* w:QApplication::topLevelWidgets())if(w->isVisible()&&w->inherits("QTipLabel"))tip=qobject_cast<QLabel*>(w);
        std::cout<<"Tooltip of "<<longest->objectName().toStdString()<<" ("<<longest->toolTip().size()<<" characters): "<<(tip?tip->width():0)<<" x "<<(tip?tip->height():0)<<" px"<<std::endl;
        if(tip&&!qEnvironmentVariable("STA_TIP_SHOT").isEmpty())tip->grab().save(qEnvironmentVariable("STA_TIP_SHOT"));
        if(!tip)issues.list<<"tooltip wrap: no tooltip shown";
        else if(tip->width()>600||tip->height()<2*tip->fontMetrics().height())issues.list<<"tooltip wrap: long tooltip is not wrapped";
        QToolTip::hideText();QTest::qWait(50);
      }
    }
    issues.menus(window.menuBar());
    auto dialog=[&](QDialog* d,const QString& name){d->show();QTest::qWait(150);
      const QString shots=qEnvironmentVariable("STA_UI_SHOTS");
      if(auto* tabs=d->findChild<QTabWidget*>()){for(int k=0;k<tabs->count();++k){tabs->setCurrentIndex(k);QTest::qWait(60);issues.widgets(d,name+" tab "+tabs->tabText(k));if(!shots.isEmpty())d->grab().save(QString("%1/%2-%3.png").arg(shots,name).arg(k));}}else issues.widgets(d,name);
      d->close();delete d;};
    dialog(new SettingsDialog(&window),"Settings");
    {auto* fix=new FixDpiDialog(window.m_pages->toImageFileInfo(),&window);fix->show();QTest::qWait(100);
     auto* empty=fix->findChild<QLabel*>("fixDpiEmptyLabel");
     if(!empty||!empty->isVisible()||empty->text()!=QObject::tr("All pages have a usable DPI."))issues.list<<"Fix DPI: no empty state on Needs fixing";
     dialog(fix,"Fix DPI");}
    {
      // UI-028 (1.0.67): "Profile:" label, Units combo that converts the values, content top-left.
      auto* params=new DefaultParamsDialog(&window);params->show();QTest::qWait(150);
      auto* units=params->findChild<QComboBox*>("defaultUnitsCombo");auto* top=params->findChild<QDoubleSpinBox*>("topMarginSpinBox");
      bool profileLabel=false;for(auto* l:params->findChildren<QLabel*>())if(l->text()=="Profile:"&&l->isVisible())profileLabel=true;
      if(!profileLabel)issues.list<<"UI-028: no Profile: label";
      if(!units||!top)issues.list<<"UI-028: no Units combo";
      else{
        const QString before=units->currentText();const double mm=top->value();
        auto choose=[&](const QString& name){const int k=units->findText(name);units->setCurrentIndex(k);emit units->activated(k);QTest::qWait(30);};
        QList<QDoubleSpinBox*> fields;for(const char* n:{"topMarginSpinBox","bottomMarginSpinBox","leftMarginSpinBox","rightMarginSpinBox","widthSpinBox","heightSpinBox"})fields<<params->findChild<QDoubleSpinBox*>(n);
        auto read=[&]{QList<double> v;for(auto* f:fields)v<<f->value();return v;};
        choose("Millimeters");const auto inMm=read();choose("Centimeters");const auto inCm=read();choose("Millimeters");const auto back=read();
        std::cout<<"Default parameters units: "<<before.toStdString()<<"; top/bottom/left/right "<<inMm[0]<<"/"<<inMm[1]<<"/"<<inMm[2]<<"/"<<inMm[3]<<" mm = "<<inCm[0]<<"/"<<inCm[1]<<"/"<<inCm[2]<<"/"<<inCm[3]<<" cm, back "<<back[0]<<"/"<<back[1]<<"/"<<back[2]<<"/"<<back[3]<<" mm"<<std::endl;
        for(int k=0;k<fields.size();++k)if(std::abs(inCm[k]*10-inMm[k])>0.051||std::abs(back[k]-inMm[k])>0.051){issues.list<<"UI-028: changing Units does not convert "+fields[k]->objectName();}
        (void)mm;
      }
      auto* tabs=params->findChild<QTabWidget*>("tabWidget");
      for(int k=0;tabs&&k<tabs->count();++k){tabs->setCurrentIndex(k);QTest::qWait(40);
        if(auto* area=tabs->currentWidget()->findChild<QScrollArea*>())if(area->widget()){
          int left=1<<30,topEdge=1<<30;for(auto* g:area->widget()->findChildren<QGroupBox*>(QString(),Qt::FindDirectChildrenOnly)){left=std::min(left,g->x());topEdge=std::min(topEdge,g->y());}
          if(left>30||topEdge>30)issues.list<<QString("UI-028: tab %1 content not at the top left (%2, %3)").arg(tabs->tabText(k)).arg(left).arg(topEdge);
        }}
      params->close();delete params;
    }
    dialog(new DefaultParamsDialog(&window),"Default parameters");
    dialog(new ProjectFilesDialog(&window),"Project files");
    // UI-024: labelled status bar values.
    bool pageOf=false,fileTip=false;for(auto* l:window.m_statusBarPanel->findChildren<QLabel*>()){if(l->text().contains(QRegularExpression("^Page \\d+ of \\d+$")))pageOf=true;if(l->toolTip().startsWith("Source file"))fileTip=true;}
    if(!pageOf)issues.list<<"status bar: no \"Page N of M\"";if(!fileTip)issues.list<<"status bar: file name has no Source file tooltip";
    if(!qEnvironmentVariable("STA_UI_DISABLED_REPORT").isEmpty()){QFile f(qEnvironmentVariable("STA_UI_DISABLED_REPORT"));f.open(QIODevice::WriteOnly|QIODevice::Text);f.write(issues.disabled.join("\n").toUtf8());}
    std::cout<<"UI consistency: "<<issues.list.size()<<" issues, "<<issues.disabled.size()<<" disabled controls with a reason"<<std::endl;
    for(const auto& line:issues.list)std::cout<<"  "<<line.toStdString()<<std::endl;
    if(!issues.list.isEmpty())throw std::runtime_error("UI consistency issues");
  }

  // Ctrl+click on a small mark next to an existing fill zone (1.0.69): a "fill outside rectangle"
  // preset leaves the text block as a hole; a speck inside the hole, close to its edge, must still
  // get its own spot zone. Args: project, page file name. Every small mark within 150 px of the
  // hole's corners is Ctrl+clicked; marks outside the hole are already filled and must be refused.
  // 1.0.70: Shift makes a spin box arrow click, wheel notch or Up/Down key move ten steps; Paper tolerance is whole numbers.
  static void shiftStep(MainWindow& window,const QString& path){
    window.show();window.openProject(path);QTest::qWait(50);
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<60000);QTest::qWait(300);};
    wait();window.resize(1600,1100);
    int failures=0;
    auto expect=[&](const QString& what,double got,double want){const bool ok=std::abs(got-want)<1e-6;if(!ok)++failures;
      std::cout<<(ok?"  ok    ":"  FAIL  ")<<what.toStdString()<<": "<<got<<" (expected "<<want<<")"<<std::endl;};
    auto wheel=[](QAbstractSpinBox* box,Qt::KeyboardModifiers mods){const QPointF at(box->width()/2.,box->height()/2.);
      QWheelEvent event(at,box->mapToGlobal(at),QPoint(),QPoint(0,120),Qt::NoButton,mods,Qt::NoScrollPhase,false);QApplication::sendEvent(box,&event);};
    // Arrow click, wheel and key on a spin box in the app style, step 1 as Paper tolerance.
    {QDoubleSpinBox box;box.setRange(0,100);box.setDecimals(0);box.setValue(20);box.resize(90,24);box.show();QTest::qWait(50);
     QStyleOptionSpinBox opt;opt.initFrom(&box);opt.subControls=QStyle::SC_All;opt.buttonSymbols=box.buttonSymbols();opt.frame=box.hasFrame();
     opt.stepEnabled=QAbstractSpinBox::StepUpEnabled|QAbstractSpinBox::StepDownEnabled;
     const QPoint up=box.style()->subControlRect(QStyle::CC_SpinBox,&opt,QStyle::SC_SpinBoxUp,&box).center();
     QTest::mouseClick(&box,Qt::LeftButton,Qt::NoModifier,up);expect("arrow click",box.value(),21);
     QTest::mouseClick(&box,Qt::LeftButton,Qt::ShiftModifier,up);expect("Shift+arrow click",box.value(),31);
     QTest::mouseClick(&box,Qt::LeftButton,Qt::ShiftModifier,up);expect("Shift+arrow click again",box.value(),41);
     wheel(&box,Qt::NoModifier);expect("wheel",box.value(),42);
     wheel(&box,Qt::ShiftModifier);expect("Shift+wheel",box.value(),52);
     box.setFocus();QTest::keyClick(&box,Qt::Key_Up,Qt::ShiftModifier);expect("Shift+Up",box.value(),62);
     QTest::keyClick(&box,Qt::Key_Down,Qt::ShiftModifier);expect("Shift+Down",box.value(),52);}
    // The real boxes: one Shift+wheel notch moves ten single steps, a plain notch one.
    auto check=[&](QAction* stage,const char* name){stage->trigger();wait();
      auto* box=window.findChild<QDoubleSpinBox*>(name);
      if(!box){++failures;std::cout<<"  FAIL  "<<name<<" not found"<<std::endl;return;}
      if(!box->isEnabled()){std::cout<<"  skip  "<<name<<" is disabled here"<<std::endl;return;}
      const double step=box->singleStep(),start=box->value();
      box->setValue(start);wheel(box,Qt::NoModifier);const double one=box->value()-start;
      box->setValue(start);wheel(box,Qt::ShiftModifier);const double ten=box->value()-start;
      std::cout<<"  "<<name<<": step "<<step<<", plain "<<one<<", Shift "<<ten<<std::endl;
      expect(QString(name)+" plain notch",one,std::min(step,box->maximum()-start));
      expect(QString(name)+" Shift notch",ten,std::min(10*step,box->maximum()-start));
      box->setValue(start);wait();};
    check(window.actionSwitchFilter3,"angleSpinBox");
    check(window.actionSwitchFilter3,"obliqueSpinBox");
    check(window.actionSwitchFilter4,"trimTopSpinBox");
    check(window.actionSwitchFilter5,"topMarginSpinBox");
    window.actionSwitchFilter6->trigger();wait();
    if(auto* tolerance=window.findChild<QDoubleSpinBox*>("paperToleranceSpin"))expect("Output Paper tolerance decimals",tolerance->decimals(),0);
    else{++failures;std::cout<<"  FAIL  paperToleranceSpin not found"<<std::endl;}
    {DefaultParamsDialog dialog(&window);auto* tolerance=dialog.findChild<QDoubleSpinBox*>("paperToleranceSpin");
     if(tolerance)expect("Default parameters Paper tolerance decimals",tolerance->decimals(),0);else{++failures;std::cout<<"  FAIL  default paperToleranceSpin not found"<<std::endl;}}
    if(failures)throw std::runtime_error(std::to_string(failures)+" Shift step checks failed");
    std::cout<<"Shift step: all checks passed"<<std::endl;
  }

  // Diagnostic: try the Ctrl-click spot rule on every speck near (rx,ry) (fractions of the page).
  static void spotAt(MainWindow& window,const QString& path,const QString& pageName,double rx,double ry){
    window.show();window.openProject(path);QTest::qWait(50);
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<60000);QTest::qWait(300);};
    wait();window.resize(1600,1100);
    PageId page;for(const auto& p:window.allPages())if(QFileInfo(p.imageId().filePath()).completeBaseName()==pageName)page=p.id();
    if(page.isNull())throw std::runtime_error("page not found");
    window.actionSwitchFilter6->trigger();wait();window.goToPage(page);wait();
    QTest::keyClick(&window,Qt::Key_3,Qt::AltModifier);wait();
    output::FillZoneEditor* editor=nullptr;QElapsedTimer t;t.start();
    while(!(editor=window.findChild<output::FillZoneEditor*>())&&t.elapsed()<60000){QTest::qWait(50);}
    if(!editor)throw std::runtime_error("Fill zones editor did not open");
    QTest::qWait(500);
    const QImage base=editor->baseImage();const QImage gray=base.convertToFormat(QImage::Format_Grayscale8);
    const double ppm=base.dotsPerMeterX()>0?base.dotsPerMeterX()/1000.:300./25.4;
    const QPoint c(int(rx*base.width()),int(ry*base.height()));
    std::cout<<"base "<<base.width()<<"x"<<base.height()<<" format "<<int(base.format())<<" ppm "<<ppm<<" around "<<c.x()<<","<<c.y()<<std::endl;
    const QRect area=QRect(c-QPoint(200,200),QSize(401,401)).intersected(base.rect());
    std::vector<unsigned char> seen(size_t(area.width())*area.height());
    for(int y=0;y<area.height();++y)for(int x=0;x<area.width();++x){
      if(seen[size_t(y)*area.width()+x]||qGray(gray.pixel(area.x()+x,area.y()+y))>=160)continue;
      std::vector<QPoint> group{QPoint(x,y)};seen[size_t(y)*area.width()+x]=1;QRect box(x,y,1,1);
      for(size_t k=0;k<group.size()&&group.size()<2000;++k){auto q=group[k];box=box.united(QRect(q,QSize(1,1)));
        for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){int xx=q.x()+dx,yy=q.y()+dy;if(xx<0||yy<0||xx>=area.width()||yy>=area.height())continue;size_t j=size_t(yy)*area.width()+xx;if(!seen[j]&&qGray(gray.pixel(area.x()+xx,area.y()+yy))<160){seen[j]=1;group.push_back(QPoint(xx,yy));}}}
      if(box.width()>60||box.height()>60)continue;
      const QPointF at=QPointF(box.center())+area.topLeft();
      std::cout<<"speck at "<<at.x()<<","<<at.y()<<" size "<<box.width()<<"x"<<box.height()<<" px "<<group.size()<<": ";
      try{auto z=output::isolatedSpotZone(base,at,ppm,.9*ppm);std::cout<<"OK "<<z.boundingRect().width()<<"x"<<z.boundingRect().height()<<std::endl;}
      catch(const std::exception& e){std::cout<<"REFUSED "<<e.what()<<std::endl;}
    }
  }

  static void spotNearZone(MainWindow& window,const QString& path,const QString& pageName){
    window.show();window.openProject(path);QTest::qWait(50);
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<60000);QTest::qWait(300);};
    wait();window.resize(1600,1100);
    PageId page;for(const auto& p:window.allPages())if(QFileInfo(p.imageId().filePath()).completeBaseName()==pageName)page=p.id();
    if(page.isNull())throw std::runtime_error("page not found");
    window.actionSwitchFilter6->trigger();wait();window.goToPage(page);wait();
    QTest::keyClick(&window,Qt::Key_3,Qt::AltModifier);wait();
    output::FillZoneEditor* editor=nullptr;QElapsedTimer t;t.start();
    while(!(editor=window.findChild<output::FillZoneEditor*>())&&t.elapsed()<60000){QTest::qWait(50);}
    if(!editor)throw std::runtime_error("Fill zones editor did not open");
    QTest::qWait(500);
    auto zoneCount=[&]{int n=0;for(const auto& z:editor->zones()){(void)z;++n;}return n;};
    const QImage base=editor->baseImage().convertToFormat(QImage::Format_Grayscale8);
    // The hole: the bounding box of the first zone's points that are not on the page edge.
    QRectF hole;
    for(const auto& zone:editor->zones()){const QPolygonF poly=zone.spline()->toPolygon();
      for(const QPointF& q:poly)if(q.x()>2&&q.y()>2&&q.x()<base.width()-3&&q.y()<base.height()-3){if(hole.isNull())hole=QRectF(q,QSizeF(1e-6,1e-6));hole.setLeft(std::min(hole.left(),q.x()));hole.setTop(std::min(hole.top(),q.y()));hole.setRight(std::max(hole.right(),q.x()));hole.setBottom(std::max(hole.bottom(),q.y()));}}
    std::cout<<"page "<<base.width()<<"x"<<base.height()<<", zones "<<zoneCount()<<", hole "<<hole.x()<<","<<hole.y()<<" "<<hole.width()<<"x"<<hole.height()<<std::endl;
    if(hole.isNull())throw std::runtime_error("no zone with a hole on this page");
    // Small dark marks near the four corners of the hole.
    int tested=0,inside=0,insideOk=0,outsideRefused=0;
    for(const QPointF corner:{hole.topLeft(),hole.topRight(),hole.bottomLeft(),hole.bottomRight()}){
      const QRect area=QRect(corner.toPoint()-QPoint(150,150),QSize(301,301)).intersected(base.rect());
      std::vector<unsigned char> seen(size_t(area.width())*area.height());
      for(int y=0;y<area.height();++y)for(int x=0;x<area.width();++x){
        if(seen[size_t(y)*area.width()+x]||qGray(base.pixel(area.x()+x,area.y()+y))>=120)continue;
        std::vector<QPoint> group{QPoint(x,y)};seen[size_t(y)*area.width()+x]=1;QRect box(x,y,1,1);
        for(size_t k=0;k<group.size()&&group.size()<400;++k){auto q=group[k];box=box.united(QRect(q,QSize(1,1)));
          for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){int xx=q.x()+dx,yy=q.y()+dy;if(xx<0||yy<0||xx>=area.width()||yy>=area.height())continue;size_t j=size_t(yy)*area.width()+xx;if(!seen[j]&&qGray(base.pixel(area.x()+xx,area.y()+yy))<120){seen[j]=1;group.emplace_back(xx,yy);}}}
        if(group.size()<2||group.size()>=60||box.width()>12||box.height()>12)continue;  // specks only
        const QPointF mark=QPointF(box.center())+area.topLeft();
        // Only marks the detector accepts as specks (as the editor calls it); letters are refused anyway.
        {const QImage& image=editor->baseImage();const double ppm=image.dotsPerMeterX()>0?image.dotsPerMeterX()/1000.:300./25.4;
         const auto map=editor->imageToWidget();const double scale=std::max(.01,std::hypot(map.m11(),map.m12()));
         try{output::isolatedSpotZone(image,mark,ppm,std::max(.9*ppm,8./scale));}catch(const std::exception&){continue;}}
        const bool inHole=hole.contains(mark);
        wait();for(auto* e:window.findChildren<output::FillZoneEditor*>())if(e->isVisible())editor=e;
        const int before=int(zoneCount());
        const QPointF at=editor->imageToWidget().map(mark+QPointF(.5,.5));
        QMouseEvent press(QEvent::MouseButtonPress,at,editor->viewport()->mapToGlobal(at),Qt::LeftButton,Qt::LeftButton,Qt::ControlModifier);
        QMouseEvent release(QEvent::MouseButtonRelease,at,editor->viewport()->mapToGlobal(at),Qt::LeftButton,Qt::NoButton,Qt::ControlModifier);
        editor->setStatusTip(QString());QApplication::sendEvent(editor->viewport(),&press);QApplication::sendEvent(editor->viewport(),&release);QTest::qWait(30);
        const bool added=int(zoneCount())>before;
        std::cout<<"  mark at "<<qRound(mark.x())<<","<<qRound(mark.y())<<" ("<<group.size()<<" px, "<<(inHole?"in the hole":"outside, already filled")<<"): "<<(added?"spot zone added":"refused: "+editor->statusTip().toStdString())<<std::endl;
        ++tested;if(inHole){++inside;insideOk+=added;}else outsideRefused+=!added;
        if(added){EditableSpline::Ptr last;for(const auto& z:editor->zones())last=z.spline();editor->zones().removeZone(last);editor->zones().commit();}
      }
    }
    std::cout<<tested<<" marks: "<<insideOk<<" of "<<inside<<" in the hole got a zone, "<<outsideRefused<<" of "<<tested-inside<<" outside were refused"<<std::endl;
    if(inside==0)throw std::runtime_error("no speck found in the hole near its corners");
    if(insideOk!=inside||outsideRefused!=tested-inside)throw std::runtime_error("Ctrl+click near a fill zone is wrong");
    window.closeProjectWithoutSaving();
  }

  static void geometry(MainWindow& window,const QString& path){
    window.show();window.openProject(path);QTest::qWait(50);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<30000);QTest::qWait(200);};
    auto pageNamed=[&](int n){for(const auto& p:window.allPages())if(QFileInfo(p.imageId().filePath()).completeBaseName()==QString("page-%1").arg(n,3,10,QChar('0')))return p;throw std::runtime_error("page missing");};
    wait();window.activateWindow();QTest::qWait(100);QTest::keyClick(&window,Qt::Key_4,Qt::ControlModifier);wait();
    const PageId page=pageNamed(37).id();window.goToPage(page);wait();
    auto deskew=window.m_stages->deskewFilter();
    auto show=[&](const char* step){auto p=deskew->pageParams(page);if(!p)throw std::runtime_error(std::string("no deskew params after ")+step);
      std::cout<<step<<": rotation "<<p->deskewAngle()<<(p->mode()==MODE_AUTO?" auto":" manual")<<", oblique "<<p->obliqueAngle()<<(p->obliqueMode()==MODE_AUTO?" auto":" manual")<<std::endl;return *p;};
    auto* contentAuto=window.findChild<QPushButton*>("contentDetectAutoBtn");if(!contentAuto)throw std::runtime_error("content Auto button missing");
    show("start");
    {
      // The Deskew section must not make the panel wider than its other sections.
      QWidget* panel=nullptr;for(auto* w:window.findChildren<QWidget*>())if(QString::fromLatin1(w->metaObject()->className())=="select_content::OptionsWidget"&&w->isVisible())panel=w;
      auto* geometryGroup=window.findChild<QWidget*>("geometryGroup");auto* sizeGroup=window.findChild<QWidget*>("pageSizeCalculationGroup");
      if(!panel||!geometryGroup||!sizeGroup)throw std::runtime_error("Select Content panel parts missing");
      const int geometryWidth=geometryGroup->parentWidget()->minimumSizeHint().width(),sizeWidth=sizeGroup->parentWidget()->minimumSizeHint().width();
      auto* boxGroup=window.findChild<QWidget*>("contentDetectAutoBtn")->parentWidget();
      std::cout<<"minimum widths: Deskew section "<<geometryWidth<<", Page Size section "<<sizeWidth<<", content box group "<<boxGroup->minimumSizeHint().width()<<", whole panel "<<panel->minimumSizeHint().width()<<std::endl;
      if(geometryWidth>std::max(sizeWidth,boxGroup->minimumSizeHint().width()))throw std::runtime_error("Deskew section widens the panel");
      panel->grab().save(qEnvironmentVariable("STA_PANEL_SHOT"));
    }
    // Make the content box manual first, so the re-detection can be seen.
    QTest::keyClick(&window,Qt::Key_BracketLeft);wait();
    if(contentAuto->isChecked())throw std::runtime_error("[ did not make the content box manual");
    QTest::keyClick(&window,Qt::Key_R,Qt::ControlModifier|Qt::ShiftModifier);wait();
    auto r=show("Ctrl+Shift+R reset");if(r.deskewAngle()!=0||r.obliqueAngle()!=0||r.mode()!=MODE_MANUAL||r.obliqueMode()!=MODE_MANUAL)throw std::runtime_error("reset failed");
    if(!contentAuto->isChecked())throw std::runtime_error("content box not detected again after reset");
    QTest::keyClick(&window,Qt::Key_O,Qt::ControlModifier|Qt::ShiftModifier);wait();
    auto o=show("Ctrl+Shift+O auto oblique");if(o.deskewAngle()!=0||o.mode()!=MODE_MANUAL||o.obliqueMode()!=MODE_AUTO||o.obliqueAngle()==0)throw std::runtime_error("auto oblique failed");
    window.findChild<QPushButton*>("geometryResetButton")->click();wait();show("Reset button");
    QTest::keyClick(&window,Qt::Key_A,Qt::ControlModifier|Qt::ShiftModifier);wait();
    auto a=show("Ctrl+Shift+A auto deskew");if(a.mode()!=MODE_AUTO||a.obliqueMode()!=MODE_AUTO)throw std::runtime_error("auto deskew failed");
    // Apply To: reset this page and the following ones.
    auto* applyButton=window.findChild<QPushButton*>("applyGeometryButton");if(!applyButton||!applyButton->menu())throw std::runtime_error("Apply To menu missing");
    applyButton->menu()->actions().at(2)->trigger();QTest::qWait(200);
    QDialog* dialog=nullptr;for(auto* w:QApplication::topLevelWidgets())if(auto* d=qobject_cast<QDialog*>(w);d&&d->isVisible()&&d->windowTitle()=="Apply Deskew")dialog=d;
    if(!dialog)throw std::runtime_error("Apply Deskew dialog missing");
    dialog->findChild<QRadioButton*>("thisPageAndFollowersRB")->setChecked(true);
    dialog->findChild<QDialogButtonBox*>("buttonBox")->button(QDialogButtonBox::Ok)->click();wait();
    int reset=0,total=0;bool started=false;
    for(const auto& p:window.allPages()){if(p.id()==page)started=true;if(!started)continue;++total;auto q=deskew->pageParams(p.id());if(q&&q->deskewAngle()==0&&q->obliqueAngle()==0&&q->mode()==MODE_MANUAL)++reset;}
    std::cout<<"Apply To reset: "<<reset<<" of "<<total<<" pages from page 37 on"<<std::endl;
    if(reset!=total)throw std::runtime_error("Apply To did not reset every page");
    // Deskew stage itself: rotation Auto with Oblique on Auto must measure the oblique.
    window.activateWindow();QTest::qWait(100);QTest::keyClick(&window,Qt::Key_3,Qt::ControlModifier);wait();
    if(window.m_curFilter!=2)throw std::runtime_error("Ctrl+3 after Apply To did not open Deskew");
    const PageId other=pageNamed(38).id();window.goToPage(other);wait();
    QWidget* deskewOptions=nullptr;for(auto* w:window.findChildren<QWidget*>())if(QString::fromLatin1(w->metaObject()->className())=="deskew::OptionsWidget")deskewOptions=w;
    if(!deskewOptions)throw std::runtime_error("deskew options missing");
    auto* autoBtn=deskewOptions->findChild<QPushButton*>("autoBtn");auto* manualBtn=deskewOptions->findChild<QPushButton*>("manualBtn");
    auto* autoOblique=deskewOptions->findChild<QPushButton*>("obliqueAutoBtn");
    if(!autoBtn||!manualBtn||!autoOblique)throw std::runtime_error("deskew controls missing");
    // Oblique on Auto: rotation Auto measures the oblique too.
    if(!autoOblique->isChecked())autoOblique->click();wait();manualBtn->click();wait();autoBtn->click();wait();
    {auto p=deskew->pageParams(other);if(!p)throw std::runtime_error("no params on page 38");
     std::cout<<"Deskew Auto with automatic oblique: rotation "<<p->deskewAngle()<<", oblique "<<p->obliqueAngle()<<(p->obliqueMode()==MODE_AUTO?" auto":" manual")<<std::endl;
     if(p->obliqueMode()!=MODE_AUTO||p->mode()!=MODE_AUTO)throw std::runtime_error("Deskew Auto did not run automatic oblique");}
    // Oblique mode Manual, set 0 by hand, then Oblique mode Auto: must measure again.
    {auto* obliqueManual=deskewOptions->findChild<QPushButton*>("obliqueManualBtn");auto* obliqueAuto=deskewOptions->findChild<QPushButton*>("obliqueAutoBtn");
     auto* spin=deskewOptions->findChild<QDoubleSpinBox*>("obliqueSpinBox");if(!obliqueManual||!obliqueAuto||!spin)throw std::runtime_error("oblique controls missing");
     obliqueManual->click();wait();spin->setValue(0.0);wait();
     auto before=deskew->pageParams(other);std::cout<<"Oblique Manual at 0: oblique "<<before->obliqueAngle()<<std::endl;
     obliqueAuto->click();wait();auto after=deskew->pageParams(other);
     std::cout<<"Oblique mode Auto: oblique "<<after->obliqueAngle()<<(after->obliqueMode()==MODE_AUTO?" auto":" manual")<<std::endl;
     if(after->obliqueMode()!=MODE_AUTO||after->obliqueAngle()==0.0)throw std::runtime_error("Oblique mode Auto did not measure");}
    window.closeProjectWithoutSaving();std::cout<<"geometry check ok"<<std::endl;
  }
  // A stored automatic oblique is used as it is when pages are visited again.
  static void obliqueKept(MainWindow& window,const QString& path){
    window.show();window.openProject(path);QTest::qWait(50);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<30000);QTest::qWait(200);};
    auto pageNamed=[&](int n){for(const auto& p:window.allPages())if(QFileInfo(p.imageId().filePath()).completeBaseName()==QString("page-%1").arg(n,3,10,QChar('0')))return p;throw std::runtime_error("page missing");};
    auto deskew=window.m_stages->deskewFilter();
    wait();
    for(int stage:{2,3}){(stage==2?window.switchFilter3():window.switchFilter4());wait();
      for(int n:{37,38,37,38}){window.goToPage(pageNamed(n).id());wait();}}
    for(int n:{37,38}){auto p=deskew->pageParams(pageNamed(n).id());const double expected=n==37?0.37:0.41;
      std::cout<<"page "<<n<<": oblique "<<p->obliqueAngle()<<(p->obliqueMode()==MODE_AUTO?" auto":" manual")<<std::endl;
      if(std::abs(p->obliqueAngle()-expected)>1e-9)throw std::runtime_error("stored automatic oblique was measured again");}
    window.closeProjectWithoutSaving();std::cout<<"oblique kept check ok"<<std::endl;
  }
  static void deskewFrame(MainWindow& window,const QString& path,const QString& savedPath){
    window.show();window.openProject(path);QTest::qWait(50);
    if(auto* modal=QApplication::activeModalWidget())throw std::runtime_error("Blocked by modal dialog '"+modal->windowTitle().toStdString()+"'");
    auto wait=[&]{QElapsedTimer timer;timer.start();do{QTest::qWait(2);}while(!window.m_interactiveQueue->allProcessed()&&timer.elapsed()<30000);QTest::qWait(150);};
    auto pageNamed=[&](int n){for(const auto& p:window.allPages())if(QFileInfo(p.imageId().filePath()).completeBaseName()==QString("page-%1").arg(n,3,10,QChar('0')))return p;throw std::runtime_error("page missing");};
    wait();window.switchFilter3();wait();window.goToPage(pageNamed(37).id());wait();
    auto* frameBtn=window.findChild<QPushButton*>("frameViewBtn");auto* gridBtn=window.findChild<QPushButton*>("gridViewBtn");
    if(!frameBtn||!gridBtn)throw std::runtime_error("view buttons missing");
    window.activateWindow();QTest::qWait(100);QTest::keyClick(&window,Qt::Key_F);wait();
    if(!frameBtn->isChecked())throw std::runtime_error("F did not switch to the frame view");
    auto* view=window.findChild<deskew::ImageView*>();if(!view)throw std::runtime_error("deskew view missing");
    QWidget* target=view->viewport();const QPointF from(view->imageToWidget().map(view->frame()[2]));const QPointF to(from+QPointF(20.0,0.0));
    auto send=[&](QEvent::Type type,const QPointF& pos,Qt::MouseButton button,Qt::MouseButtons buttons){QMouseEvent event(type,pos,target->mapToGlobal(pos),button,buttons,Qt::NoModifier);QCoreApplication::sendEvent(target,&event);};
    send(QEvent::MouseMove,from,Qt::NoButton,Qt::NoButton);send(QEvent::MouseButtonPress,from,Qt::LeftButton,Qt::LeftButton);
    for(int i=1;i<=5;++i)send(QEvent::MouseMove,from+(to-from)*(i/5.0),Qt::NoButton,Qt::LeftButton);
    send(QEvent::MouseButtonRelease,to,Qt::LeftButton,Qt::NoButton);wait();
    {
      // Released modifier keys must not leave the frame handles dead.
      view=window.findChild<deskew::ImageView*>();target=view->viewport();
      // Key releases as Windows sends them after Ctrl+3 and after a Ctrl tap (e.g. Ctrl+wheel).
      auto key=[&](QEvent::Type t,int k,Qt::KeyboardModifiers m){QKeyEvent e(t,k,m);QCoreApplication::sendEvent(view,&e);};
      key(QEvent::KeyRelease,Qt::Key_3,Qt::ControlModifier);key(QEvent::KeyRelease,Qt::Key_Control,Qt::NoModifier);
      key(QEvent::KeyPress,Qt::Key_Control,Qt::ControlModifier);key(QEvent::KeyRelease,Qt::Key_Control,Qt::NoModifier);
      const QPolygonF before(view->frame());const QPointF a(view->imageToWidget().map(before[2]));const QPointF b(a+QPointF(0.0,20.0));
      send(QEvent::MouseMove,a,Qt::NoButton,Qt::NoButton);send(QEvent::MouseButtonPress,a,Qt::LeftButton,Qt::LeftButton);
      for(int i=1;i<=5;++i)send(QEvent::MouseMove,a+(b-a)*(i/5.0),Qt::NoButton,Qt::LeftButton);
      send(QEvent::MouseButtonRelease,b,Qt::LeftButton,Qt::NoButton);
      const double moved=QLineF(view->imageToWidget().map(view->frame()[2]),a).length();wait();
      std::cout<<"corner drag after key releases: moved "<<moved<<" px"<<std::endl;
      if(moved<1.0)throw std::runtime_error("Frame handles dead after modifier key releases");
    }
    {
      // Frame view shows the deskewed page: the frame's top edge lies level on screen,
      // bottom corners set only oblique, top corners rotate and the page follows on release.
      auto* angleBox=window.findChild<QDoubleSpinBox*>("angleSpinBox");auto* obliqueBox=window.findChild<QDoubleSpinBox*>("obliqueSpinBox");
      if(!angleBox||!obliqueBox)throw std::runtime_error("Deskew value boxes missing");
      auto topTilt=[&]{auto* v=window.findChild<deskew::ImageView*>();const QPolygonF f(v->frame());const QPointF l(v->imageToWidget().map(f[0])),r(v->imageToWidget().map(f[1]));return std::abs(r.y()-l.y());};
      auto drag=[&](int corner,QPointF by){view=window.findChild<deskew::ImageView*>();target=view->viewport();const QPolygonF f(view->frame());
        const QPointF c(corner==1?f[1]:corner==2?f[1]+f[2]-f[0]:f[2]);const QPointF a(view->imageToWidget().map(c));const QPointF b(a+by);
        send(QEvent::MouseMove,a,Qt::NoButton,Qt::NoButton);send(QEvent::MouseButtonPress,a,Qt::LeftButton,Qt::LeftButton);
        for(int i=1;i<=5;++i)send(QEvent::MouseMove,a+(b-a)*(i/5.0),Qt::NoButton,Qt::LeftButton);
        send(QEvent::MouseButtonRelease,b,Qt::LeftButton,Qt::NoButton);wait();};
      std::cout<<"frame view at rest: top edge tilt "<<topTilt()<<" px, angle "<<angleBox->value()<<" oblique "<<obliqueBox->value()<<std::endl;
      if(topTilt()>0.75)throw std::runtime_error("Frame top edge not level in the frame view");
      const double angle0=window.findChild<QDoubleSpinBox*>("angleSpinBox")->value(),oblique0=window.findChild<QDoubleSpinBox*>("obliqueSpinBox")->value();
      drag(2,QPointF(-12.0,0.0));
      const double angle1=window.findChild<QDoubleSpinBox*>("angleSpinBox")->value(),oblique1=window.findChild<QDoubleSpinBox*>("obliqueSpinBox")->value();
      std::cout<<"bottom-right drag: angle "<<angle0<<" -> "<<angle1<<", oblique "<<oblique0<<" -> "<<oblique1<<", top tilt "<<topTilt()<<" px"<<std::endl;
      if(std::abs(angle1-angle0)>1e-9||std::abs(oblique1-oblique0)<0.05)throw std::runtime_error("Bottom corner drag did not set only the oblique");
      drag(1,QPointF(0.0,-10.0));
      const double angle2=window.findChild<QDoubleSpinBox*>("angleSpinBox")->value(),oblique2=window.findChild<QDoubleSpinBox*>("obliqueSpinBox")->value();
      std::cout<<"top-right drag: angle "<<angle1<<" -> "<<angle2<<", oblique "<<oblique1<<" -> "<<oblique2<<", top tilt "<<topTilt()<<" px"<<std::endl;
      if(std::abs(angle2-angle1)<0.05||std::abs(oblique2-oblique1)>0.011)throw std::runtime_error("Top corner drag did not rotate only");
      if(topTilt()>0.75)throw std::runtime_error("Page not re-rendered at the new rotation after a top corner drag");
      // Typing a rotation re-renders the page too.
      window.findChild<QDoubleSpinBox*>("angleSpinBox")->setValue(angle2+0.8);wait();
      std::cout<<"typed angle "<<angle2+0.8<<": top tilt "<<topTilt()<<" px"<<std::endl;
      if(topTilt()>0.75)throw std::runtime_error("Page not re-rendered after typing a rotation");
      view=window.findChild<deskew::ImageView*>();target=view->viewport();
    }
    const QPolygonF placed(view->frame());
    auto sameFrame=[&](const char* step){auto* v=window.findChild<deskew::ImageView*>();if(!v)throw std::runtime_error(std::string("deskew view missing after ")+step);
      double worst=0;for(int i=0;i<3;++i)worst=std::max(worst,QLineF(v->frame()[i],placed[i]).length());std::cout<<"frame after "<<step<<": max corner shift "<<worst<<" px"<<std::endl;
      if(worst>1e-3)throw std::runtime_error(std::string("frame not kept after ")+step);};
    window.switchFilter4();wait();window.switchFilter3();wait();
    if(!frameBtn->isChecked())throw std::runtime_error("frame view not kept after Select Content");
    sameFrame("Select Content and back");
    window.goToPage(pageNamed(38).id());wait();window.goToPage(pageNamed(37).id());wait();sameFrame("another page and back");
    QTest::keyClick(&window,Qt::Key_G);wait();if(!gridBtn->isChecked())throw std::runtime_error("G did not switch to the grid view");
    QTest::keyClick(&window,Qt::Key_F);wait();
    if(!window.saveProjectWithFeedback(savedPath))throw std::runtime_error("save failed");
    window.closeProjectWithoutSaving();QTest::qWait(200);window.openProject(savedPath);wait();
    window.switchFilter3();wait();window.goToPage(pageNamed(37).id());wait();sameFrame("save and reopen");
    {
      // Triple-click in a Deskew value box resets it: rotation to the default angle (0 here), oblique to 0.
      auto tripleClick=[&](QDoubleSpinBox* box){auto* edit=box->findChild<QLineEdit*>();if(!edit)throw std::runtime_error("spin box line edit missing");
        const QPoint at=edit->rect().center();QTest::mouseDClick(edit,Qt::LeftButton,Qt::NoModifier,at);QTest::mousePress(edit,Qt::LeftButton,Qt::NoModifier,at);QTest::mouseRelease(edit,Qt::LeftButton,Qt::NoModifier,at);};
      auto* angle=window.findChild<QDoubleSpinBox*>("angleSpinBox");auto* oblique=window.findChild<QDoubleSpinBox*>("obliqueSpinBox");
      if(!angle||!oblique)throw std::runtime_error("Deskew value boxes missing");
      angle->setValue(1.25);oblique->setValue(.75);wait();
      tripleClick(angle);wait();tripleClick(oblique);wait();
      angle=window.findChild<QDoubleSpinBox*>("angleSpinBox");oblique=window.findChild<QDoubleSpinBox*>("obliqueSpinBox");
      std::cout<<"after triple-click: angle "<<angle->value()<<" oblique "<<oblique->value()<<std::endl;
      if(std::abs(angle->value())>1e-9||std::abs(oblique->value())>1e-9)throw std::runtime_error("Triple-click did not reset the Deskew values");
      // A double click alone must not reset.
      angle->setValue(1.25);wait();auto* edit=angle->findChild<QLineEdit*>();QTest::mouseDClick(edit,Qt::LeftButton,Qt::NoModifier,edit->rect().center());wait();
      if(std::abs(window.findChild<QDoubleSpinBox*>("angleSpinBox")->value()-1.25)>1e-9)throw std::runtime_error("A double click reset the Deskew angle");
    }
    window.closeProjectWithoutSaving();std::cout<<"deskew frame project check ok"<<std::endl;
  }
  static void run(MainWindow& window,const QString& path) {
    {QTemporaryDir mixed;QFile psd(mixed.filePath("page.PSD"));if(!psd.open(QIODevice::WriteOnly))throw std::runtime_error("Cannot create PSD picker fixture");QDataStream stream(&psd);stream.setByteOrder(QDataStream::BigEndian);psd.write("8BPS",4);stream<<quint16(1);psd.write(QByteArray(6,0));stream<<quint16(3)<<quint32(2)<<quint32(3)<<quint16(8)<<quint16(3)<<quint32(0)<<quint32(0)<<quint32(0)<<quint16(0);psd.write(QByteArray(18,char(220)));psd.close();QImage sample(3,2,QImage::Format_RGB32);sample.fill(Qt::white);if(!sample.save(mixed.filePath("page.jpg"))||!TiffWriter::writeImage(mixed.filePath("page.tif"),sample))throw std::runtime_error("Mixed import fixtures failed");ProjectFilesDialog picker;QMetaObject::invokeMethod(&picker,"inpDirEdited",Qt::DirectConnection,Q_ARG(QString,mixed.path()));auto* list=picker.findChild<QListView*>("offProjectList");if(!list)throw std::runtime_error("Project picker file list absent");list->selectAll();QMetaObject::invokeMethod(&picker,"addToProject",Qt::DirectConnection);if(picker.inProjectFiles().size()!=3)throw std::runtime_error("Project picker did not accept PSD alongside TIFF and JPEG");}
    std::cerr<<"show/open"<<std::endl;window.show();window.openProject(path);QTest::qWait(200);
    for(int i=0;i<5;++i) {
      std::cerr<<"close "<<i<<std::endl;window.closeProjectWithoutSaving();QTest::qWait(100);
      auto* panel=window.findChild<NewOpenProjectPanel*>();
      if(!panel)throw std::runtime_error("Home panel not shown");
      QPushButton* recent=nullptr;
      for(auto* button:panel->findChildren<QPushButton*>())if(button->toolTip()==path)recent=button;
      if(!recent)throw std::runtime_error("Recent project link missing");
      std::cerr<<"recent click "<<i<<std::endl;QTest::mouseClick(recent,Qt::LeftButton,Qt::NoModifier,QPoint(10,recent->height()/2));
      QTest::qWait(250);
      if(!window.isProjectLoaded())throw std::runtime_error("Recent project link did not open project");
    }
    {StatusBarPanel status;status.resize(850,40);status.show();status.onDpiChanged(Dpi(300,600));status.onPhysSizeChanged(QSizeF(3000,6000));QTest::qWait(30);auto* dimensions=status.findChild<QLabel*>("physSizeLabel");if(!dimensions||!dimensions->isVisible())throw std::runtime_error("Dimensions status missing");const auto units=UnitsProvider::getInstance().getUnits();const auto text=dimensions->text();
     QTest::mousePress(dimensions,Qt::LeftButton);auto* popup=status.findChild<QWidget*>("pageDimensionsPopup");if(!popup||!popup->isVisible())throw std::runtime_error("Dimensions popup did not open on press");
     auto numbers=[&](int row){return popup->findChild<QLabel*>(QString("dimensionValue%1").arg(row))->text().split(QChar(0x00d7));};
     if(std::abs(QLocale().toDouble(numbers(0)[0].trimmed())-3000)>.01||std::abs(QLocale().toDouble(numbers(0)[1].trimmed())-6000)>.01||std::abs(QLocale().toDouble(numbers(1)[0].trimmed())-254)>.02||std::abs(QLocale().toDouble(numbers(1)[1].trimmed())-254)>.02||std::abs(QLocale().toDouble(numbers(2)[0].trimmed())-25.4)>.002||std::abs(QLocale().toDouble(numbers(3)[0].trimmed())-10)>.002)throw std::runtime_error("Dimensions conversions incorrect for anisotropic DPI");
     if(UnitsProvider::getInstance().getUnits()!=units||dimensions->text()!=text)throw std::runtime_error("Dimensions popup changes selected units");
     const auto snapshots=qEnvironmentVariable("STA_SIZE_REFERENCE_SNAPSHOTS");if(!snapshots.isEmpty()){QDir().mkpath(snapshots);popup->grab().save(snapshots+"/dimensions-popup.png");}
     QTest::mouseRelease(dimensions,Qt::LeftButton,Qt::NoModifier,QPoint(-10,-10));if(popup->isVisible())throw std::runtime_error("Dimensions popup remained after release outside label");QTest::mousePress(dimensions,Qt::LeftButton);status.clear();if(status.findChild<QWidget*>("pageDimensionsPopup")->isVisible())throw std::runtime_error("Dimensions popup remained after page clear");}
    // Exercise page navigation with the main view focused and Follow Page off.
    // A long list makes the previous page lie outside the viewport.
    QFile originalProject(path);if(!originalProject.open(QIODevice::ReadOnly))throw std::runtime_error("Navigation fixture missing");
    QDomDocument navigation;navigation.setContent(originalProject.readAll());originalProject.close();auto navRoot=navigation.documentElement();
    auto files=navRoot.firstChildElement("files"),images=navRoot.firstChildElement("images"),pages=navRoot.firstChildElement("pages");
    auto fileTemplate=files.firstChildElement().cloneNode(true),imageTemplate=images.firstChildElement().cloneNode(true),pageTemplate=pages.firstChildElement().cloneNode(true);
    while(!files.firstChild().isNull())files.removeChild(files.firstChild());while(!images.firstChild().isNull())images.removeChild(images.firstChild());while(!pages.firstChild().isNull())pages.removeChild(pages.firstChild());
    const QDir fixtureDir(QFileInfo(path).absolutePath());
    for(int n=0;n<24;++n){
      const auto name=QString("nav-%1.png").arg(n+1,2,10,QChar('0'));QFile::copy(fixtureDir.filePath("page.png"),fixtureDir.filePath(name));
      auto f=fileTemplate.cloneNode(true).toElement();f.setAttribute("id",100+n);f.setAttribute("name",name);files.appendChild(f);
      auto im=imageTemplate.cloneNode(true).toElement();im.setAttribute("id",200+n);im.setAttribute("fileId",100+n);images.appendChild(im);
      auto pg=pageTemplate.cloneNode(true).toElement();pg.setAttribute("id",300+n);pg.setAttribute("imageId",200+n);pages.appendChild(pg);
    }
    const auto navPath=fixtureDir.filePath("navigation.ScanTailor");QFile navFile(navPath);if(!navFile.open(QIODevice::WriteOnly))throw std::runtime_error("Cannot create navigation fixture");navFile.write(navigation.toByteArray());navFile.close();
    std::cerr<<"navigation fixture open"<<std::endl;window.closeProjectWithoutSaving();window.openProject(navPath);QTest::qWait(300);window.resize(1000,700);window.activateWindow();QTest::qWait(100);
    const auto navPages=window.allPages();if(navPages.numPages()!=24)throw std::runtime_error("Navigation fixture page count wrong");
    std::cerr<<"navigation fixture ready"<<std::endl;
    {auto& config=ApplicationSettings::getInstance();const auto original=config.getImageEditor();const QString program="C:/Program Files/Test Editor/editor.exe";
      {SettingsDialog dialog;auto* tabs=dialog.findChild<QTabWidget*>("tabWidget");auto* misc=dialog.findChild<QWidget*>("miscellaneousTab");auto* processing=dialog.findChild<QWidget*>("tab_2");auto* edit=dialog.findChild<QLineEdit*>("imageEditorPath");if(!tabs||!misc||!edit||tabs->indexOf(misc)!=tabs->indexOf(processing)+1)throw std::runtime_error("Miscellaneous tab is not after Processing");edit->setText(program);dialog.reject();}
      if(config.getImageEditor()!=original)throw std::runtime_error("Cancel saved the image editor");
      {SettingsDialog dialog;dialog.findChild<QLineEdit*>("imageEditorPath")->setText(program);QMetaObject::invokeMethod(&dialog,"commitChanges",Qt::DirectConnection);}
      if(config.getImageEditor()!=program)throw std::runtime_error("Image editor setting was not saved");
      {SettingsDialog dialog;auto* edit=dialog.findChild<QLineEdit*>("imageEditorPath");if(edit->text()!=program)throw std::runtime_error("Image editor setting did not reload");dialog.findChild<QPushButton*>("clearImageEditor")->click();QMetaObject::invokeMethod(&dialog,"commitChanges",Qt::DirectConnection);}
      if(!config.getImageEditor().isEmpty())throw std::runtime_error("Clear did not restore the default image application");config.setImageEditor(original);
    }

    {window.m_interactiveQueue->cancelAndClear();QImage page(400,600,QImage::Format_RGB32);page.fill(QColor(240,230,210));auto* previous=new BasicImageView(page);auto* toolbarButton=new QPushButton("Fill Presets: Text Page",previous);toolbarButton->setGeometry(20,20,220,30);toolbarButton->setStyleSheet("QPushButton {background: #555; color: white;} QPushButton:disabled {background: #222; color: #888;}");QPointer<BasicImageView> old(previous);window.setImageWidget(previous,MainWindow::TRANSFER_OWNERSHIP);QTest::qWait(20);
      auto before=window.imageViewFrame->grab().toImage();auto center=before.rect().center();auto color=before.pixel(center);
      window.setImageWidget(window.m_processingIndicationWidget.get(),MainWindow::KEEP_OWNERSHIP,nullptr,true);
      if(window.m_imageFrameLayout->stackingMode()!=QStackedLayout::StackAll||!previous->isVisible()||previous->isEnabled())throw std::runtime_error("Loading overlay hid or left the old page editable");
      auto immediate=window.imageViewFrame->grab().toImage();
      const QRect toolbarRect(toolbarButton->mapTo(window.imageViewFrame,QPoint(0,0)),toolbarButton->size());if(immediate.copy(toolbarRect)!=before.copy(toolbarRect))throw std::runtime_error("Retained toolbar flashed disabled colors");if(immediate.pixel(center)!=color)throw std::runtime_error("Fast page switch flashed a loading frame");
      QTest::qWait(220);auto slow=window.imageViewFrame->grab().toImage();if(slow.pixel(center)==color)throw std::runtime_error("Slow loading did not display its indicator");
      const QPoint away(center.x()+100,center.y());if(slow.pixel(away)!=before.pixel(away))throw std::runtime_error("Slow loading faded the retained page outside the indicator");
      window.m_processingIndicationWidget->processingRestartedEffect();if(window.imageViewFrame->grab().toImage().pixel(center)!=color)throw std::runtime_error("Rapid navigation retained a dark loading frame");
      auto* next=new BasicImageView(page);window.setImageWidget(next,MainWindow::TRANSFER_OWNERSHIP);if(old||window.m_imageFrameLayout->stackingMode()!=QStackedLayout::StackOne||!next->isEnabled())throw std::runtime_error("Page swap retained old widgets or disabled the new page");
    }

    for(bool thumbnailFocus:{false,true}) {
      std::cerr<<"navigation focus "<<thumbnailFocus<<std::endl;
      window.m_thumbSequence->setSelection(navPages.pageAt(19).id());
      window.focusButton->setChecked(false);
      const auto rect=window.m_thumbSequence->selectionLeaderSceneRect();window.thumbView->verticalScrollBar()->setValue(int(rect.top()));
      std::cerr<<"navigation selection set"<<std::endl;
      auto* navView=new BasicImageView(QImage(400,600,QImage::Format_RGB32));window.setImageWidget(navView,MainWindow::TRANSFER_OWNERSHIP);
      QWidget* focused=thumbnailFocus?window.thumbView->viewport():navView->viewport();focused->setFocus();QTest::qWait(30);std::cerr<<"navigation key"<<std::endl;QTest::keyClick(focused,Qt::Key_PageUp);QTest::qWait(120);
      const auto leader=window.m_thumbSequence->selectionLeader().id();
      if(window.m_navigationDirection!=-1)throw std::runtime_error("Page Up did not reverse prefetch direction");
      if(leader!=navPages.pageAt(18).id()||window.m_selectedPage.get(window.getCurrentView())!=leader)throw std::runtime_error("Page Up desynchronized page and thumbnail selection");
      if(window.m_thumbSequence->selectedItems()!=std::set<PageId>{leader})throw std::runtime_error("Old thumbnail remains selected after Page Up");
      const auto selectedRect=window.thumbView->viewportTransform().mapRect(window.m_thumbSequence->selectionLeaderSceneRect());
      if(!window.thumbView->viewport()->rect().contains(selectedRect.center().toPoint()))throw std::runtime_error("Keyboard navigation left selected thumbnail outside visible list");
      QWidget* nextFocus=window.thumbView->viewport();
      if(!thumbnailFocus){auto* mainView=window.findChild<ImageViewBase*>();if(!mainView)throw std::runtime_error("No main page view after navigation");nextFocus=mainView->viewport();}
      nextFocus->setFocus();QTest::qWait(20);QTest::keyClick(nextFocus,Qt::Key_PageDown);QTest::qWait(120);
      if(window.m_navigationDirection!=1)throw std::runtime_error("Page Down did not restore forward prefetch");
      if(window.m_thumbSequence->selectionLeader().id()!=navPages.pageAt(19).id())throw std::runtime_error("Page Down selected wrong thumbnail");
      const auto nextRect=window.thumbView->viewportTransform().mapRect(window.m_thumbSequence->selectionLeaderSceneRect());
      if(!window.thumbView->viewport()->rect().contains(nextRect.center().toPoint()))throw std::runtime_error("Page Down left active thumbnail off screen");
      if(window.focusButton->isChecked())throw std::runtime_error("Keyboard navigation changed Follow page preference");

    }
    window.m_thumbSequence->setSelection(navPages.pageAt(9).id());
    window.m_thumbSequence->setSelection(navPages.pageAt(19).id(),ThumbnailSequence::KEEP_SELECTION);
    const auto multiSelection=window.m_thumbSequence->selectedItems();window.goPrevSelectedPage();
    if(window.m_thumbSequence->selectedItems()!=multiSelection||window.m_thumbSequence->selectionLeader().id()!=navPages.pageAt(9).id())throw std::runtime_error("Selected-page navigation lost multi-selection");
    const auto multiRect=window.thumbView->viewportTransform().mapRect(window.m_thumbSequence->selectionLeaderSceneRect());
    if(!window.thumbView->viewport()->rect().contains(multiRect.center().toPoint()))throw std::runtime_error("Selected-page navigation left thumbnail hidden");
    {auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};auto layout=window.m_stages->pageLayoutFilter();layout->setUseForSize(navPages.pageAt(2).id(),false);layout->setUseForSize(navPages.pageAt(5).id(),false);
     window.switchFilter5();QTest::qWait(100);window.m_sizeFilter->setCurrentIndex(2);QTest::qWait(150);
     require(window.m_thumbSequence->toPageSequence().numPages()==2,"Excluded filter did not show only exceptions");require(window.allPages().numPages()==navPages.numPages(),"Filtered view narrowed All Pages apply scope");
     window.goToPage(navPages.pageAt(2).id());window.goNextPage();require(window.m_thumbSequence->selectionLeader().id()==navPages.pageAt(5).id(),"Page navigation did not respect visible filter");
     // The same filter is available in all three page-layout/output stages.
     // It changes browsing, while All Pages remains the complete project.
     for(int stage:{3,4,5}) {
       if(stage==3)window.switchFilter4();else if(stage==4)window.switchFilter5();else window.switchFilter6();QTest::qWait(100);
       require(window.m_sizeFilterRow->isVisibleTo(&window),"Size filter missing from Select Content, Margins or Output");
       require(window.m_sizeFilter->currentIndex()==2&&window.m_thumbSequence->toPageSequence().numPages()==2,"Stage switch lost exception filter");
       require(window.allPages().numPages()==navPages.numPages(),"Filtered stage narrowed All Pages apply scope");
       const std::set<PageId> excluded{navPages.pageAt(2).id(),navPages.pageAt(5).id()};
       auto checkFilteredSort=[&]{
         const auto shown=window.m_thumbSequence->toPageSequence();
         require(shown.selectAll()==excluded,"Sorting restored pages hidden by the exclusion filter");
         require(window.allPages().numPages()==navPages.numPages(),"Sorted filter narrowed All Pages apply scope");
         window.goToPage(shown.pageAt(0).id());window.goNextPage();
         require(window.m_thumbSequence->selectionLeader().id()==shown.pageAt(1).id(),"Sorted forward navigation left visible pages");
         window.goNextPage();
         require(window.m_thumbSequence->selectionLeader().id()==shown.pageAt(1).id(),"Sorted navigation passed last visible page");
         window.goPrevPage();window.goPrevPage();
         require(window.m_thumbSequence->selectionLeader().id()==shown.pageAt(0).id(),"Sorted backward navigation left visible pages");
       };
       for(int order=0;order<window.sortOptions->count();++order){
         window.sortOptions->setCurrentIndex(order);checkFilteredSort();
         window.sortingOrderBtn->click();checkFilteredSort();
         window.pauseSortingBtn->setChecked(true);checkFilteredSort();
         window.pauseSortingBtn->setChecked(false);checkFilteredSort();
         window.sortingOrderBtn->click();
         window.m_sizeFilter->setCurrentIndex(1);
         const auto included=window.m_thumbSequence->toPageSequence().selectAll();
         require(included.size()==size_t(navPages.numPages()-2)&&!included.count(navPages.pageAt(2).id())&&!included.count(navPages.pageAt(5).id()),"Sorted included filter contains an excluded page");
         window.pageOrderingChanged(order);
         require(window.m_thumbSequence->toPageSequence().selectAll()==included,"Reordering discarded the included filter");
         window.m_sizeFilter->setCurrentIndex(2);checkFilteredSort();
       }
       window.sortOptions->setCurrentIndex(0);
       window.goToPage(navPages.pageAt(2).id());window.goNextPage();require(window.m_thumbSequence->selectionLeader().id()==navPages.pageAt(5).id(),"Filtered stage navigation included a hidden page");
       window.m_sizeFilter->setCurrentIndex(1);require(window.m_thumbSequence->toPageSequence().numPages()==navPages.numPages()-2,"Included filter count differs by stage");
       window.m_sizeFilter->setCurrentIndex(0);require(window.m_thumbSequence->toPageSequence().numPages()==navPages.numPages(),"All-pages filter failed in added stage");window.m_sizeFilter->setCurrentIndex(2);
     }
     window.switchFilter1();QTest::qWait(50);require(!window.m_sizeFilterRow->isVisibleTo(&window)&&window.m_thumbSequence->toPageSequence().numPages()==navPages.numPages(),"Filter leaked into Fix Orientation");window.switchFilter5();QTest::qWait(50);
     layout->setUseForSize(navPages.pageAt(2).id(),true);layout->setUseForSize(navPages.pageAt(5).id(),true);window.resetThumbSequence(window.currentPageOrderProvider(),ThumbnailSequence::RESET_SELECTION);window.updateMainArea();require(window.m_thumbSequence->toPageSequence().numPages()==0,"Empty exception filter failed");window.m_sizeFilter->setCurrentIndex(0);QTest::qWait(100);require(window.m_thumbSequence->toPageSequence().numPages()==navPages.numPages(),"Cannot recover All Pages from empty filter");
     layout->setUseForSize(navPages.pageAt(2).id(),false);
     const auto roundtrip=QFileInfo(path).dir().filePath("size-reference-roundtrip.ScanTailor");require(window.saveProjectWithFeedback(roundtrip),"Save reference classification failed");window.closeProjectWithoutSaving();window.openProject(roundtrip);QTest::qWait(150);require(!window.m_stages->pageLayoutFilter()->useForSize(navPages.pageAt(2).id()),"Project reopen lost reference exclusion");
     window.switchFilter5();QTest::qWait(100);window.m_sizeFilter->setCurrentIndex(2);QTest::qWait(100);
     require(window.m_sizeFilter->itemText(0).contains(QString::number(navPages.numPages()))&&window.m_sizeFilter->itemText(2).contains("(1 page)"),"Filter counts missing");
     const auto snapshots=qEnvironmentVariable("STA_SIZE_REFERENCE_SNAPSHOTS");if(!snapshots.isEmpty()){require(window.m_sizeFilter->mapTo(&window,QPoint()).y()>window.thumbView->mapTo(&window,QPoint(0,window.thumbView->height())).y(),"Filter not below thumbnail view");QDir().mkpath(snapshots);window.grab().save(snapshots+"/margins-filter.png");}
     window.switchFilter4();QTest::qWait(150);auto* section=window.findChild<CollapsibleGroupBox*>("pageSizeCalculationGroup");require(section,"Reference section absent");section->setCollapsed(false);auto* apply=window.findChild<QPushButton*>("applySizeReferenceButton");require(apply&&apply->isVisibleTo(&window),"Reference Apply absent");
     if(!snapshots.isEmpty()){for(int n=0;n<5;++n)QApplication::processEvents();auto* explanation=window.findChild<QLabel*>("sizeReferenceExplanation");if(!explanation||explanation->height()<explanation->heightForWidth(explanation->width()))throw std::runtime_error("Reference explanation clipped");window.grab().save(snapshots+"/select-content-section.png");}
     section->setCollapsed(true);require(!apply->isVisibleTo(&window),"Collapsed reference heading still shows Apply");section->setCollapsed(false);require(apply->isVisibleTo(&window),"Reopened reference heading hides Apply");apply->click();QDialog* dialog=nullptr;for(auto* candidate:window.findChildren<QDialog*>())if(candidate->windowTitle()=="Apply page size calculation")dialog=candidate;require(dialog,"Reference Apply requester absent");require(!dialog->findChild<QGroupBox*>("optionsBox")->isVisible(),"Reference Apply exposes content box options");dialog->findChild<QRadioButton*>("allPagesRB")->setChecked(true);QMetaObject::invokeMethod(dialog,"onSubmit",Qt::DirectConnection);QTest::qWait(100);
     for(const auto& page:navPages)require(!window.m_stages->pageLayoutFilter()->useForSize(page.id()),"Reference Apply missed pages");require(window.m_sizeFilter->currentIndex()==2&&window.m_sizeFilter->itemText(1).contains("(0 pages)"),"Live counts reset filter or missed bulk change");require(window.m_thumbSequence->toPageSequence().numPages()==navPages.numPages(),"Select Content filter did not refresh after reference Apply");
     {std::set<PageId> gone{navPages.pageAt(0).id(),navPages.pageAt(1).id()};window.removeFromProject(gone);QTest::qWait(100);const QString left=QString("(%1 pages)").arg(navPages.numPages()-2);require(window.m_sizeFilter->itemText(0).contains(left)&&window.m_sizeFilter->itemText(2).contains(left)&&window.m_sizeFilter->itemText(1).contains("(0 pages)"),"Filter counts not updated after removing pages");}
     {// White on black pages: listed only while the project has such pages (1.0.93).
      require(window.m_sizeFilter->count()==3,"White on black listed without such pages");
      const auto seq=window.m_pages->toPageSequence(window.getCurrentView());const PageId inv=seq.pageAt(0).id();
      auto out=window.m_stages->outputFilter()->settings();auto pp=out->getOutputProcessingParams(inv);pp.setBlackOnWhiteSetManually(true);out->setOutputProcessingParams(inv,pp);
      out->setBlackOnWhite(inv,false);window.reloadRequested();QTest::qWait(100);
      require(window.m_sizeFilter->count()==4&&window.m_sizeFilter->itemText(3).contains("(1 page)"),"White on black item missing");
      window.m_sizeFilter->setCurrentIndex(3);QTest::qWait(100);
      require(window.m_thumbSequence->toPageSequence().numPages()==1&&window.m_thumbSequence->toPageSequence().pageAt(0).id()==inv,"White on black filter shows other pages");
      out->setBlackOnWhite(inv,true);window.reloadRequested();QTest::qWait(100);
      require(window.m_sizeFilter->count()==3&&window.m_sizeFilter->currentIndex()==0&&window.m_thumbSequence->toPageSequence().numPages()==seq.numPages(),"White on black item stayed after the last such page");
      std::cout<<"white on black filter: shown with 1 page, gone with 0"<<std::endl;}

    }
    window.closeProjectWithoutSaving();window.openProject(path);QTest::qWait(200);
    QImage image(400,600,QImage::Format_RGB32);image.fill(Qt::white);
    auto* view=new BasicImageView(image);
    window.setImageWidget(view,MainWindow::TRANSFER_OWNERSHIP);QTest::qWait(100);
    view->setZoomLevel(3.);view->setWidgetFocalPoint(QPointF(30,40));
    auto* fit=window.findChild<QAction*>("actionFitPage");
    if(!fit||fit->shortcut()!=QKeySequence("Ctrl+0"))throw std::runtime_error("Fit shortcut missing");
    fit->trigger();QTest::qWait(50);
    if(view->zoomLevel()!=1.)throw std::runtime_error("Fit did not reset zoom");
    const auto center=view->imageToWidget().map(QPointF(200,300));
    if((center-QPointF(view->viewport()->rect().center())).manhattanLength()>4.)throw std::runtime_error("Fit did not recenter image");
    const auto page=window.allPages().pageAt(0);
    auto outputSettings=window.m_stages->outputFilter()->m_settings;
    auto params=outputSettings->getParams(page.id());params.setOutputDpi(Dpi(300,300));
    auto color=params.colorParams();color.setColorMode(output::COLOR_GRAYSCALE);params.setColorParams(color);outputSettings->setParams(page.id(),params);
    PropertySet properties;properties.locateOrCreate<output::FillColorProperty>()->setColor(Qt::white);
    ZoneSet fills;fills.add(Zone(SerializableSpline(QPolygonF(QRectF(50,50,40,40))),properties));outputSettings->setFillZones(page.id(),fills);
    auto task=window.createCompositeTask(page,window.m_stages->outputFilterIdx(),true,false);
    auto result=(*task)();if(!result||result->filter()!=window.m_stages->outputFilter())throw std::runtime_error("Cannot create warm-up fixture output");
    if(!window.saveProjectWithFeedback(path))throw std::runtime_error("Cannot save warm-up fixture project");
    const auto outputPath=window.m_outFileNameGen.filePathFor(page.id());
    auto bytes=[](const QString& name){QFile file(name);if(!file.open(QIODevice::ReadOnly))throw std::runtime_error("Cannot read warm-up fixture file");return file.readAll();};
    const auto outputBefore=bytes(outputPath),projectBefore=bytes(path);
    const auto exportDir=qEnvironmentVariable("STA_WARMUP_FIXTURE_DIR");
    if(!exportDir.isEmpty()) {
      QDir().mkpath(exportDir+"/out");
      auto copy=[&](const QString& source,const QString& target){QFile::remove(target);if(!QFile::copy(source,target))throw std::runtime_error("Fixture copy failed");QFile file(target);file.open(QIODevice::ReadWrite);file.setFileTime(QFileInfo(source).lastModified(),QFileDevice::FileModificationTime);};
      copy(page.imageId().filePath(),exportDir+"/page.png");copy(outputPath,exportDir+"/out/"+QFileInfo(outputPath).fileName());
      QDomDocument document;document.setContent(projectBefore);auto root=document.documentElement();root.setAttribute("outputDirectory","out");
      for(auto directory=root.firstChildElement("directories").firstChildElement("directory");!directory.isNull();directory=directory.nextSiblingElement("directory"))directory.setAttribute("path",".");
      QFile project(exportDir+"/warmup.ScanTailor");project.open(QIODevice::WriteOnly);project.write(document.toByteArray());
    }

    window.closeProjectWithoutSaving();
    // A realistic-size batch with 112 already exported small fixture pages.
    QDomDocument batchDoc;batchDoc.setContent(projectBefore);auto batchRoot=batchDoc.documentElement();
    auto bf=batchRoot.firstChildElement("files"),bi=batchRoot.firstChildElement("images"),bp=batchRoot.firstChildElement("pages");
    auto ft=bf.firstChildElement().cloneNode(true),it=bi.firstChildElement().cloneNode(true),pt=bp.firstChildElement().cloneNode(true);
    while(!bf.firstChild().isNull())bf.removeChild(bf.firstChild());while(!bi.firstChild().isNull())bi.removeChild(bi.firstChild());while(!bp.firstChild().isNull())bp.removeChild(bp.firstChild());
    batchRoot.removeChild(batchRoot.firstChildElement("filters"));batchRoot.appendChild(batchDoc.createElement("filters"));
    for(int n=0;n<112;++n){const auto name=QString("batch-%1.png").arg(n,3,10,QChar('0'));QFile::copy(fixtureDir.filePath("page.png"),fixtureDir.filePath(name));auto f=ft.cloneNode(true).toElement();f.setAttribute("id",1000+n);f.setAttribute("name",name);bf.appendChild(f);auto im=it.cloneNode(true).toElement();im.setAttribute("id",2000+n);im.setAttribute("fileId",1000+n);bi.appendChild(im);auto pg=pt.cloneNode(true).toElement();pg.setAttribute("id",3000+n);pg.setAttribute("imageId",2000+n);bp.appendChild(pg);}
    const auto batchPath=fixtureDir.filePath("batch112.ScanTailor");QFile batchFile(batchPath);batchFile.open(QIODevice::WriteOnly);batchFile.write(batchDoc.toByteArray());batchFile.close();window.openProject(batchPath);QTest::qWait(150);window.m_interactiveQueue->cancelAndClear();
    auto batchPages=window.allPages();auto batchSettings=window.m_stages->outputFilter()->m_settings;
    for(const auto& pg:batchPages){auto task=window.createCompositeTask(pg,window.m_stages->outputFilterIdx(),true,false);auto result=(*task)();if(!result||result->filter()!=window.m_stages->outputFilter())throw std::runtime_error("Cannot prepare 112-page output fixture");}
    auto cacheCheck=window.createCompositeCacheDrivenTask(window.m_stages->outputFilterIdx());
    auto readyCount=[&]{int count=0;for(const auto& pg:batchPages){output::OutputReadinessCollector ready;cacheCheck->process(pg,&ready);if(ready.current)++count;}return count;};
    readyCount();if(readyCount()!=112)throw std::runtime_error("112 fixture exports are not current");
    {const auto sourcePath=batchPages.pageAt(3).imageId().filePath();const auto sourceBytes=bytes(sourcePath);const auto sourceStamp=QFileInfo(sourcePath).lastModified();QFile changed(sourcePath);changed.open(QIODevice::ReadWrite);changed.setFileTime(sourceStamp.addSecs(2),QFileDevice::FileModificationTime);changed.close();output::OutputReadinessCollector check;cacheCheck->process(batchPages.pageAt(3),&check);if(check.current||check.sourceUnchanged)throw std::runtime_error("Changed source was treated as current");changed.open(QIODevice::WriteOnly);changed.write(sourceBytes);changed.setFileTime(sourceStamp,QFileDevice::FileModificationTime);changed.close();if(readyCount()!=112)throw std::runtime_error("Restored source metadata did not match");}
    window.m_curFilter=window.m_stages->outputFilterIdx();window.m_debug=false;
    QElapsedTimer batchTimer;batchTimer.start();window.startBatchProcessing();
    if(window.isBatchProcessingInProgress())throw std::runtime_error("Unchanged batch queued unnecessary output tasks");
    const double noChangeMS=batchTimer.nsecsElapsed()/1e6;
    window.m_interactiveQueue->cancelAndClear();
    const auto missingPage=batchPages.pageAt(77).id();const auto missingPath=window.m_outFileNameGen.filePathFor(missingPage);
    if(!QFile::remove(missingPath)||readyCount()!=111)throw std::runtime_error("Missing TIFF was incorrectly skipped");
    window.startBatchProcessing();QElapsedTimer missingWait;missingWait.start();
    if(!window.isBatchProcessingInProgress()||window.m_batchQueue->selectedPage().id()!=missingPage)throw std::runtime_error("Missing TIFF was not queued for regeneration");
    while(window.isBatchProcessingInProgress()&&missingWait.elapsed()<10000)QTest::qWait(5);
    if(!QFileInfo::exists(missingPath)||readyCount()!=112)throw std::runtime_error("Missing TIFF was not regenerated");
    window.m_interactiveQueue->cancelAndClear();
    {QFile changed(missingPath);changed.open(QIODevice::ReadWrite);changed.setFileTime(QFileInfo(missingPath).lastModified().addSecs(2),QFileDevice::FileModificationTime);changed.close();if(readyCount()!=111)throw std::runtime_error("Modified TIFF was incorrectly skipped");window.startBatchProcessing();missingWait.restart();while(window.isBatchProcessingInProgress()&&missingWait.elapsed()<10000)QTest::qWait(5);if(readyCount()!=112)throw std::runtime_error("Modified TIFF was not regenerated");}
    window.m_interactiveQueue->cancelAndClear();
    const auto dirty=batchPages.pageAt(55).id();PropertySet repair;repair.locateOrCreate<output::FillColorProperty>()->setColor(Qt::black);ZoneSet edits;edits.add(Zone(SerializableSpline(QPolygonF(QRectF(80,80,25,25))),repair));batchSettings->setFillZones(dirty,edits);batchSettings->markFillThumbnailPreview(dirty);
    if(readyCount()!=111)throw std::runtime_error("Pending fill edit was skipped by export preflight");
    std::map<PageId,QDateTime> stamps;for(const auto& pg:batchPages)stamps[pg.id()]=QFileInfo(window.m_outFileNameGen.filePathFor(pg.id())).lastModified();
    ImageLoader::clearCache();batchTimer.restart();window.startBatchProcessing();
    if(!window.isBatchProcessingInProgress()||window.m_batchQueue->selectedPage().id()!=dirty)throw std::runtime_error("Batch did not select the sole changed page");
    while(window.isBatchProcessingInProgress()&&batchTimer.elapsed()<10000)QTest::qWait(5);
    if(window.isBatchProcessingInProgress()||readyCount()!=112)throw std::runtime_error("Changed-page batch did not complete");
    const double oneChangeMS=batchTimer.nsecsElapsed()/1e6;
    for(const auto& pg:batchPages)if(pg.id()!=dirty&&QFileInfo(window.m_outFileNameGen.filePathFor(pg.id())).lastModified()!=stamps[pg.id()])throw std::runtime_error("Unchanged export was rewritten");
    auto stored=batchSettings->getOutputParams(dirty);if(!stored||!output::FillZoneComparator::equal(stored->fillZones(),edits))throw std::runtime_error("Fill edits were not exported");
    std::cout<<"112-page batch: unchanged="<<noChangeMS<<" ms, one fill edit="<<oneChangeMS<<" ms"<<std::endl;
    const auto reportPath=qEnvironmentVariable("STA_BATCH_REPORT");if(!reportPath.isEmpty()){QJsonObject report{{"pages",112},{"source_dimensions","400x600"},{"unchanged_batch_ms",noChangeMS},{"one_changed_fill_cold_cache_ms",oneChangeMS},{"unchanged_exports_rewritten",0},{"pending_preview_exported",true},{"deleted_tiff_regenerated",true},{"modified_tiff_regenerated",true},{"changed_source_invalidates_export",true}};QFile reportFile(reportPath);if(reportFile.open(QIODevice::WriteOnly))reportFile.write(QJsonDocument(report).toJson());}
    window.closeProjectWithoutSaving();
    { // Exercise real thumbnail mouse events, independently of page rendering.
      auto& settings=ApplicationSettings::getInstance();
      const bool confirmSelection=settings.isCancelingSelectionQuestionEnabled();
      settings.setCancelingSelectionQuestionEnabled(false);
      QGraphicsView view; view.resize(320,600);
      ThumbnailSequence sequence(QSizeF(100,140),ThumbnailSequence::SINGLE_COLUMN);
      sequence.attachView(&view);
      sequence.reset(navPages,ThumbnailSequence::RESET_SELECTION);
      view.show(); QTest::qWait(20);
      std::vector<QRectF> rectangles;
      for(int i=0;i<navPages.numPages();++i){
        sequence.setSelection(navPages.pageAt(i).id());
        rectangles.push_back(sequence.selectionLeaderSceneRect());
      }
      auto click=[&](int i,Qt::KeyboardModifiers modifiers){
        view.ensureVisible(rectangles[i]); QTest::qWait(1);
        QTest::mouseClick(view.viewport(),Qt::LeftButton,modifiers,
                          view.mapFromScene(rectangles[i].center()));
      };
      auto expect=[&](std::initializer_list<int> indices){
        std::set<PageId> expected;
        for(int i:indices)expected.insert(navPages.pageAt(i).id());
        if(sequence.selectedItems()!=expected)throw std::runtime_error("Thumbnail modifier selection mismatch");
      };
      click(0,Qt::NoModifier); click(3,Qt::ControlModifier); expect({0,3});
      click(6,Qt::ControlModifier|Qt::ShiftModifier); expect({0,3,4,5,6});
      click(4,Qt::ControlModifier|Qt::ShiftModifier); expect({0,3,4,5,6});
      click(5,Qt::ControlModifier); expect({0,3,4,6});
      click(9,Qt::NoModifier); expect({9});
      click(7,Qt::ShiftModifier); expect({7,8,9});
      sequence.setSelectionModeEnabled(true);
      click(11,Qt::ControlModifier|Qt::ShiftModifier); expect({7,8,9,10,11});
      sequence.setSelectionModeEnabled(false);
      click(1,Qt::NoModifier); click(3,Qt::ShiftModifier); expect({1,2,3});
      settings.setCancelingSelectionQuestionEnabled(confirmSelection);
    }
    projectDrops(window,path);
  }
};

// Deskew frame view: renders the grid and frame views of one page and drags the
// frame's bottom-left corner, checking the angles the view reports.
// Content box probe: runs the Select Content detector on one image with its debug images
// saved as numbered PNGs. angle/oblique are the page's deskew settings from the project.
namespace {
class SavingDebugImages : public DebugImages {
 public:
  explicit SavingDebugImages(QString dir) : m_dir(std::move(dir)) {}
  void add(const QImage& image, const QString& label, const boost::function<QWidget*(const QImage&)>&) override {
    QString name = label.section(' ',0,0);if(label.startsWith("box_"))name=label;name.replace(QRegularExpression("[^A-Za-z0-9_,x ]"),"_");
    image.save(QStringLiteral("%1/%2-%3.png").arg(m_dir).arg(++m_count,2,10,QLatin1Char('0')).arg(name));
    if(label.startsWith("box_")||label.contains("trim"))std::cout<<label.toStdString()<<std::endl;
  }
  void add(const imageproc::BinaryImage& image, const QString& label, const boost::function<QWidget*(const QImage&)>& f) override { add(image.toQImage(), label, f); }
  bool empty() const override { return true; }
  AutoRemovingFile retrieveNext(QString*, boost::function<QWidget*(const QImage&)>*) override { return AutoRemovingFile(); }
 private:
  QString m_dir;
  int m_count = 0;
};
}  // namespace

static int runContentBoxProbe(const QString& imagePath, double angle, double oblique, const QString& outDir, int dpi = 0) {
  QImage image = ImageLoader::load(imagePath);
  if (dpi > 0) {  // The project's DPI for the image, which can differ from the file's own.
    image.setDotsPerMeterX(qRound(dpi / 0.0254));
    image.setDotsPerMeterY(qRound(dpi / 0.0254));
  }
  if (image.isNull()) { std::cerr << "cannot load " << imagePath.toStdString() << std::endl; return 1; }
  QDir().mkpath(outDir);
  const FilterData plain(image);
  ImageTransformation xform(plain.xform());
  xform.setPostRotation(angle);
  xform.setPostOblique(oblique);
  const FilterData data(plain, xform);
  SavingDebugImages dbg(outDir);
  NullTaskStatus status;
  const QRectF box = select_content::ContentBoxFinder::findContentBox(status, data, data.xform().resultingRect(), &dbg);
  std::cout << "content box " << box.x() << "," << box.y() << " " << box.width() << "x" << box.height() << std::endl;
  return 0;
}

// Binding holes in the side margin (1.0.51): a page with two text columns and hole
// marks near the right edge, with no dark scan border. The content box must end at the
// text, not at the holes. The page is saved to workDir for comparing other builds.
static int runContentBoxHolesCheck(const QString& workDir) {
  QDir().mkpath(workDir);
  QImage page(1996, 2652, QImage::Format_RGB32);
  page.fill(qRgb(232, 214, 188));
  page.setDotsPerMeterX(qRound(300 / 0.0254));
  page.setDotsPerMeterY(qRound(300 / 0.0254));
  {
    QPainter painter(&page);
    painter.setRenderHint(QPainter::TextAntialiasing);
    QFont font("Times New Roman");
    font.setPixelSize(30);
    painter.setFont(font);
    painter.setPen(QColor(40, 34, 30));
    const QStringList words = QString("she stopped the pinto threw the reins over his head and slid down then started running up the path that led to the top of the cliff a slim little figure in faded levis").split(' ');
    int w = 0;
    for (int column = 0; column < 2; ++column) {
      const int left = 200 + column * 790;
      for (int y = 160; y < 2480; y += 38) {
        QString line;
        while (painter.fontMetrics().horizontalAdvance(line + words[w % words.size()]) < 740) {
          line += words[w++ % words.size()] + ' ';
        }
        painter.drawText(left, y, line.trimmed());
      }
    }
    // Hole marks as on page 022 of a Rangeland Romances scan: dark crescent shadows about
    // the size of a letter, on text rows, plus one tall shadow (a hole seen at an angle).
    painter.setPen(Qt::NoPen);
    for (const int row : {9, 13, 14, 47, 52, 53}) {
      const QRect hole(1878, 160 + 38 * row - 26, 30, 32);
      painter.setBrush(QColor(52, 44, 38));
      painter.drawEllipse(hole);
      painter.setBrush(QColor(246, 244, 240));
      painter.drawEllipse(hole.adjusted(9, 4, 2, -6));
    }
    painter.setBrush(QColor(52, 44, 38));
    painter.drawRoundedRect(QRect(1882, 1010, 18, 92), 8, 8);
  }
  const auto detect = [](const QImage& image, const QString& path) {
    image.save(path);
    const FilterData data(image);
    NullTaskStatus status;
    return select_content::ContentBoxFinder::findContentBox(status, data, data.xform().resultingRect(), nullptr);
  };
  const QRectF box = detect(page, workDir + "/holes.png");
  std::cout << "holes page content box " << box.x() << "," << box.y() << " " << box.width() << "x" << box.height()
            << " right edge " << box.right() << std::endl;
  if (box.isEmpty() || box.right() > 1800 || box.right() < 1700 || box.left() > 210) {
    std::cerr << "content box does not end at the text (text ends near 1730, holes start at 1880)" << std::endl;
    return 1;
  }
  // Below the text (1.0.52): a round dot is not a line of print and must stay out; a lone
  // page number must stay in. Same page without the holes; the last text line ends near 2480.
  QImage bottom = page.copy();
  {
    QPainter painter(&bottom);
    painter.fillRect(QRect(1860, 0, 136, bottom.height()), QColor(232, 214, 188));
  }
  QImage dot = bottom.copy();
  {
    QPainter painter(&dot);
    painter.setPen(Qt::NoPen);
    // As on Argosy 1939 p. 100: a worn dot with a lighter centre (about half its box inked).
    painter.setBrush(QColor(60, 50, 42));
    painter.drawEllipse(QRect(940, 2600, 20, 20));
    painter.setBrush(QColor(232, 214, 188));
    painter.drawEllipse(QRect(946, 2606, 8, 8));
  }
  const QRectF dotBox = detect(dot, workDir + "/dot.png");
  std::cout << "dot page content box bottom " << dotBox.bottom() << std::endl;
  if (dotBox.isEmpty() || dotBox.bottom() > 2520) {
    std::cerr << "content box reaches the dot below the text (text ends near 2480, dot at 2600)" << std::endl;
    return 1;
  }
  QImage folio = bottom.copy();
  {
    QPainter painter(&folio);
    QFont font("Times New Roman");
    font.setPixelSize(30);
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(QColor(40, 34, 30));
    painter.drawText(1660, 2600, "67");
  }
  const QRectF folioBox = detect(folio, workDir + "/folio.png");
  std::cout << "page number page content box bottom " << folioBox.bottom() << std::endl;
  if (folioBox.isEmpty() || folioBox.bottom() < 2595) {
    std::cerr << "content box cuts off the page number below the text (number ends near 2600)" << std::endl;
    return 1;
  }
  // Side margins (1.0.53): a faint grey scratch left of the text must stay out of the box;
  // a dark dash hanging just left of the text column is print and must stay in.
  QImage faint = bottom.copy();
  {
    QPainter painter(&faint);
    painter.setPen(QPen(QColor(142, 128, 110), 3));
    painter.drawLine(120, 900, 150, 905);
    painter.drawLine(118, 1400, 140, 1460);
  }
  const QRectF faintBox = detect(faint, workDir + "/faint.png");
  std::cout << "faint mark page content box left " << faintBox.left() << std::endl;
  if (faintBox.isEmpty() || faintBox.left() < 185) {
    std::cerr << "content box reaches the faint scratch left of the text (text starts near 200, scratch at 118-150)" << std::endl;
    return 1;
  }
  QImage dash = faint.copy();
  {
    QPainter painter(&dash);
    painter.fillRect(QRect(168, 160 + 38 * 20 - 14, 24, 4), QColor(40, 34, 30));
  }
  const QRectF dashBox = detect(dash, workDir + "/dash.png");
  std::cout << "hanging dash page content box left " << dashBox.left() << std::endl;
  if (dashBox.isEmpty() || dashBox.left() > 170) {
    std::cerr << "content box cuts off the dark dash left of the text (dash starts at 168)" << std::endl;
    return 1;
  }
  std::cout << "content box holes check ok" << std::endl;
  return 0;
}

static int runDeskewFrameCheck(const QString& imagePath, const QString& outDir) {
  const QImage image(imagePath);
  if (image.isNull()) {
    std::cerr << "cannot load " << imagePath.toStdString() << std::endl;
    return 1;
  }
  ImageTransformation xform(QRectF(image.rect()), Dpi(300, 300));
  // Page 14 as set by hand: the angle box shows -0.25, which is +0.25 internally.
  xform.setPostRotation(0.25);
  xform.setPostOblique(-0.91);
  deskew::ImageView view(image, ImageViewBase::createDownscaledImage(image), xform);
  double rotation = std::nan(""), oblique = std::nan("");
  QObject::connect(&view, &deskew::ImageView::manualDeskewAngleSet, [&](double d) { rotation = d; });
  QObject::connect(&view, &deskew::ImageView::manualObliqueAngleSet, [&](double d) { oblique = d; });
  QPolygonF storedFrame;
  QObject::connect(&view, &deskew::ImageView::frameSet, [&](const QPolygonF& f) { storedFrame = f; });
  view.resize(820, 1100);
  view.show();
  QTest::qWait(400);
  view.grab().save(outDir + "/1-grid.png");
  view.setFrameView(true);
  QTest::qWait(400);
  view.grab().save(outDir + "/2-frame.png");

  // The frame starts on the text block (see ImageView's constructor): top-left, top-right, bottom-left.
  const QPolygonF placedFrame(view.frame());
  QPolygonF frame;
  frame << placedFrame[0] << placedFrame[1] << QPointF() << placedFrame[2];
  QWidget* target = view.viewport();
  const QPointF from(view.imageToWidget().map(frame[3]));
  const QPointF to(from + QPointF(25.0, 0.0));
  auto send = [&](QEvent::Type type, const QPointF& pos, Qt::MouseButton button, Qt::MouseButtons buttons) {
    QMouseEvent event(type, pos, target->mapToGlobal(pos), button, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(target, &event);
  };
  send(QEvent::MouseMove, from, Qt::NoButton, Qt::NoButton);
  send(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
  for (int i = 1; i <= 5; ++i) {
    send(QEvent::MouseMove, from + (to - from) * (i / 5.0), Qt::NoButton, Qt::LeftButton);
  }
  send(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
  QTest::qWait(200);
  view.grab().save(outDir + "/3-frame-dragged.png");

  const QPointF newBottomLeft(view.widgetToImage().map(to));
  const deskew::FrameAngles expected(deskew::frameAngles(xform, frame[0], frame[1], newBottomLeft));
  std::cout << "reported rotation " << rotation << " oblique " << oblique << std::endl;
  std::cout << "expected rotation " << expected.rotationDeg << " oblique " << expected.obliqueDeg << std::endl;
  // Reopening the page with the stored frame and angles must show the same frame.
  bool frameRestored = storedFrame.size() == 3;
  if (frameRestored) {
    ImageTransformation reopened(xform);
    reopened.setPostRotation(rotation);
    reopened.setPostOblique(oblique);
    const deskew::ImageView again(image, ImageViewBase::createDownscaledImage(image), reopened, storedFrame);
    for (int i = 0; i < 3; ++i) {
      frameRestored = frameRestored && QLineF(again.frame()[i], storedFrame[i]).length() < 1e-6;
    }
  }
  std::cout << "stored frame " << (storedFrame.size() == 3 ? "emitted" : "missing") << ", restored "
            << (frameRestored ? "same" : "DIFFERENT") << std::endl;
  view.setFrameView(false);
  QTest::qWait(400);
  view.grab().save(outDir + "/4-grid-after.png");
  const bool ok = frameRestored && std::abs(rotation - 0.25) < 1e-6 && std::abs(oblique - expected.obliqueDeg) < 1e-6
                  && std::abs(oblique - (-0.91)) > 0.1;
  std::cout << (ok ? "deskew frame check ok" : "deskew frame check FAILED") << std::endl;
  return ok ? 0 : 1;
}

// Auto-oblique probe: straightens the page with the given angles, leans the
// columns by known amounts and reports what the automatic oblique finder sets.
static int runObliqueProbe(const QString& imagePath, double rotation, double oblique) {
  using namespace imageproc;
  const QImage image(QImage(imagePath).convertToFormat(QImage::Format_Grayscale8));
  if (image.isNull()) return 1;
  ImageTransformation xform(QRectF(image.rect()), Dpi(300, 300));
  xform.setPostRotation(rotation);
  xform.setPostOblique(oblique);
  const GrayImage straight(transformToGray(image, xform.transform(), xform.resultingRect().toRect(), OutsidePixels::assumeColor(Qt::white)));
  for (double leanDeg : {0.0, 0.25, 0.5, 1.0, 2.0, -0.5, -1.0, -2.0}) {
    // Lean: a point h pixels further down moves h*tan(lean) to the left, like page 14.
    const double k = std::tan(leanDeg * M_PI / 180.0);
    const QTransform lean(1.0, 0.0, -k, 1.0, 0.0, 0.0);
    const QRect target(lean.mapRect(QRectF(straight.toQImage().rect())).toAlignedRect());
    const GrayImage leaned(transformToGray(straight.toQImage(), lean, target, OutsidePixels::assumeColor(Qt::white)));
    const BinaryImage mask(leaned.toQImage(), BinaryThreshold::otsuThreshold(leaned.toQImage()));
    SkewFinder finder;
    const Skew h(finder.findSkew(mask));
    const auto found = deskew::findObliqueDegrees(mask, finder, 5.0);
    // Oblique that straightens this lean exactly: tan(oblique/2) = tan(lean), with the sign the Task uses.
    const auto byEdges = deskew::findObliqueFromColumnEdges(mask, 5.0);
    std::cout << "lean " << leanDeg << " deg: old auto " << (found ? -*found : 0.0) << ", column edges "
              << (byEdges ? -*byEdges : 0.0) << ", needed "
              << (-2.0 * std::atan(k) * 180.0 / M_PI) << " (horizontal skew " << h.angle()
              << ", confidence " << h.confidence() << ")" << std::endl;
  }
  return 0;
}

int main(int argc,char** argv) {
#ifdef Q_OS_WIN
  SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
  _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT);
  SetUnhandledExceptionFilter([](EXCEPTION_POINTERS* e)->LONG {
    HANDLE process=GetCurrentProcess();SymInitialize(process,nullptr,TRUE);CONTEXT context=*e->ContextRecord;
    STACKFRAME64 frame{};frame.AddrPC.Offset=context.Rip;frame.AddrPC.Mode=AddrModeFlat;frame.AddrStack.Offset=context.Rsp;frame.AddrStack.Mode=AddrModeFlat;frame.AddrFrame.Offset=context.Rbp;frame.AddrFrame.Mode=AddrModeFlat;
    std::cerr<<"Native exception "<<std::hex<<e->ExceptionRecord->ExceptionCode<<std::endl;
    for(int i=0;i<35&&frame.AddrPC.Offset;++i){char buffer[sizeof(SYMBOL_INFO)+512]{};auto* symbol=reinterpret_cast<SYMBOL_INFO*>(buffer);symbol->SizeOfStruct=sizeof(SYMBOL_INFO);symbol->MaxNameLen=511;DWORD64 displacement=0;
      if(SymFromAddr(process,frame.AddrPC.Offset,&displacement,symbol))std::cerr<<symbol->Name<<" + "<<displacement<<std::endl;
      else std::cerr<<frame.AddrPC.Offset<<std::endl;
      if(!StackWalk64(IMAGE_FILE_MACHINE_AMD64,process,GetCurrentThread(),&frame,&context,nullptr,SymFunctionTableAccess64,SymGetModuleBase64,nullptr))break;
    }
    return EXCEPTION_EXECUTE_HANDLER;
  });
  // abort() (uncaught exception, qFatal) otherwise ends the harness silently with code 3.
  signal(SIGABRT,[](int){
    HANDLE process=GetCurrentProcess();SymInitialize(process,nullptr,TRUE);CONTEXT context{};RtlCaptureContext(&context);
    STACKFRAME64 frame{};frame.AddrPC.Offset=context.Rip;frame.AddrPC.Mode=AddrModeFlat;frame.AddrStack.Offset=context.Rsp;frame.AddrStack.Mode=AddrModeFlat;frame.AddrFrame.Offset=context.Rbp;frame.AddrFrame.Mode=AddrModeFlat;
    std::cerr<<"abort() called; stack:"<<std::endl;
    for(int i=0;i<40&&frame.AddrPC.Offset;++i){char buffer[sizeof(SYMBOL_INFO)+512]{};auto* symbol=reinterpret_cast<SYMBOL_INFO*>(buffer);symbol->SizeOfStruct=sizeof(SYMBOL_INFO);symbol->MaxNameLen=511;DWORD64 displacement=0;
      if(SymFromAddr(process,frame.AddrPC.Offset,&displacement,symbol))std::cerr<<"  "<<symbol->Name<<" + "<<displacement<<std::endl;
      if(!StackWalk64(IMAGE_FILE_MACHINE_AMD64,process,GetCurrentThread(),&frame,&context,nullptr,SymFunctionTableAccess64,SymGetModuleBase64,nullptr))break;
    }
    std::cerr.flush();
  });
#endif
  Application app(argc,argv);int font=QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");if(font>=0)app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(),9));QTemporaryDir temp;
  QCoreApplication::setOrganizationName("STA-Test");QCoreApplication::setApplicationName("home-screen-checks");
  QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,temp.path());
  ColorSchemeManager::instance().setColorScheme(DarkColorScheme());IconProvider::getInstance().setIconPack(StyledIconPack::createDefault());
  const auto args=QCoreApplication::arguments();if(args.size()==5&&args[1]=="--oblique-probe")return runObliqueProbe(args[2],args[3].toDouble(),args[4].toDouble());if(args.size()==4&&args[1]=="--deskew-frame")return runDeskewFrameCheck(args[2],args[3]);if(args.size()==3&&args[1]=="--content-box-holes")return runContentBoxHolesCheck(args[2]);if((args.size()==6||args.size()==7)&&args[1]=="--content-box-probe")return runContentBoxProbe(args[2],args[3].toDouble(),args[4].toDouble(),args[5],args.size()==7?args[6].toInt():0);
  if(args.size()==3&&args[1]=="--shutdown-project"){try{HomeScreenChecks::shutdown(args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--hotkeys-project"){try{MainWindow window;HomeScreenChecks::hotkeys(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--content-trim-project"){try{MainWindow window;HomeScreenChecks::contentTrim(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--perf-timings"){try{MainWindow window;HomeScreenChecks::perfTimings(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  // Qt's own texts from a qt_xx.qm next to STA's language file (1.0.94).
  if(args.size()>=3&&args[1]=="--qt-translations"){int bad=0;for(int i=2;i<args.size();++i){QTranslator t;const bool ok=t.load(args[i]);
      const QString cancel=t.translate("QPlatformTheme","Cancel"),copy=t.translate("QWidgetTextControl","&Copy"),yes=t.translate("QPlatformTheme","Yes");
      std::cout<<QFileInfo(args[i]).fileName().toStdString()<<": "<<(ok?"loaded":"NOT LOADED")<<", Cancel="<<cancel.toStdString()<<", Yes="<<yes.toStdString()<<", Copy="<<copy.toStdString()<<std::endl;
      if(!ok||cancel.isEmpty())++bad;}return bad?1:0;}
  // The File menu as drawn, and its entries (1.0.94: one divider looked different).
  if(args.size()==3&&args[1]=="--file-menu-shot"){if(qEnvironmentVariable("STA_SCHEME")=="light")ColorSchemeManager::instance().setColorScheme(LightColorScheme());MainWindow window;window.resize(1200,800);window.show();QTest::qWait(200);
    QMenu* menu=window.findChild<QMenu*>("menuFile");if(!menu)return 1;menu->popup(window.mapToGlobal(QPoint(10,30)));QTest::qWait(300);
    for(QAction* a:menu->actions())std::cout<<(a->isSeparator()?"----":a->text().toStdString())<<(a->isVisible()?"":" (hidden)")<<"  geometry y="<<menu->actionGeometry(a).y()<<" h="<<menu->actionGeometry(a).height()<<std::endl;
    const QImage shot=menu->grab().toImage();shot.save(args[2]);
    // Every divider is one screen pixel high, whatever the display scale (1.0.94).
    const qreal dpr=shot.devicePixelRatio();const int x=shot.width()-int(14*dpr);int bad=0;
    for(QAction* a:menu->actions()){if(!a->isSeparator()||!a->isVisible())continue;const QRect g=menu->actionGeometry(a);int lineRows=0;
      const QRgb bg=shot.pixel(x,std::max(0,int(g.top()*dpr)-3));
      for(int y=std::max(0,int(g.top()*dpr)-2);y<=std::min(shot.height()-1,int((g.bottom()+1)*dpr)+2);++y)if(qGray(shot.pixel(x,y))<qGray(bg)-20||qGray(shot.pixel(x,y))>qGray(bg)+20)++lineRows;
      std::cout<<"divider at "<<g.y()<<": "<<lineRows<<" screen rows"<<std::endl;if(lineRows!=1)++bad;}
    menu->hide();std::cout<<"saved "<<args[2].toStdString()<<" (scale "<<dpr<<")"<<std::endl;if(bad){std::cerr<<bad<<" dividers not one screen pixel"<<std::endl;return 1;}std::cout<<"menu dividers ok"<<std::endl;return 0;}
  if((args.size()==3||args.size()==4)&&args[1]=="--tab-order-project"){try{MainWindow window;HomeScreenChecks::tabOrder(window,args[2],args.size()==4?args[3].toInt():20);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if((args.size()==3||args.size()==4)&&args[1]=="--panel-steady-project"){try{MainWindow window;HomeScreenChecks::panelSteady(window,args[2],args.size()==4?args[3].toInt():20);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--deskew-instant-project"){try{MainWindow window;HomeScreenChecks::deskewPanelInstant(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--dialogs-ux"){try{HomeScreenChecks::dialogsUx(args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--thumb-dnd-project"){try{MainWindow window;HomeScreenChecks::thumbnailDragDrop(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--preview-fill-project"){try{MainWindow window;HomeScreenChecks::previewAfterFill(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==6&&args[1]=="--spot-at-project"){try{MainWindow window;HomeScreenChecks::spotAt(window,args[2],args[3],args[4].toDouble(),args[5].toDouble());return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--end-key-project"){try{MainWindow window;HomeScreenChecks::endKeySorted(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--select-all-project"){try{MainWindow window;HomeScreenChecks::selectAllShown(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--preview-project"){try{MainWindow window;HomeScreenChecks::previewMode(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--shift-step-project"){try{MainWindow window;HomeScreenChecks::shiftStep(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==4&&args[1]=="--spot-near-zone-project"){try{MainWindow window;HomeScreenChecks::spotNearZone(window,args[2],args[3]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--languages-project"){try{HomeScreenChecks::languages(args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--ui-consistency-project"){try{MainWindow window;HomeScreenChecks::uiConsistency(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--panel-style-project"){try{MainWindow window;HomeScreenChecks::panelStyle(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--geometry-project"){try{MainWindow window;HomeScreenChecks::geometry(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--oblique-kept-project"){try{MainWindow window;HomeScreenChecks::obliqueKept(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==4&&args[1]=="--deskew-frame-project"){try{MainWindow window;HomeScreenChecks::deskewFrame(window,args[2],args[3]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==4&&args[1]=="--fill-export-project"){try{MainWindow window;HomeScreenChecks::fillExport(window,args[2],args[3]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--wheel-project"){try{MainWindow window;HomeScreenChecks::wheel(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--fill-background-project"){try{MainWindow window;HomeScreenChecks::fillBackground(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--window-project"){try{HomeScreenChecks::windowProject(args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--project-info-project"){try{HomeScreenChecks::projectInfo(args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--comic-project"){try{HomeScreenChecks::comicBook(args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--insert-order-project"){try{HomeScreenChecks::insertOrder(args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if((args.size()==3||args.size()==4)&&args[1]=="--level-presets-project"){try{MainWindow window;HomeScreenChecks::levelPresetsProject(window,args[2],args.size()==4?args[3]:QString());return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--pdf-import"){try{HomeScreenChecks::pdfImport(args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--theme-project"){try{HomeScreenChecks::theme(args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==5&&args[1]=="--manual-scenes"){try{HomeScreenChecks::scenes(args[2],args[3],args[4]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if(args.size()==3&&args[1]=="--navigation-project"){try{MainWindow window;HomeScreenChecks::navigation(window,args[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
  if (args.size() == 3 && args[1] == "--sorted-endpoints") {
    try {
      MainWindow window;
      HomeScreenChecks::sortedEndpoints(window, args[2]);
      return 0;
    } catch (const std::exception& error) {
      std::cerr << error.what() << std::endl;
      return 1;
    }
  }
  if (args.size() >= 4 && args[1] == "--auto-content-project") {
    try {
      MainWindow window;
      HomeScreenChecks::autoContent(window, args[2], args.mid(3));
      return 0;
    } catch (const std::exception& error) {
      std::cerr << error.what() << std::endl;
      return 1;
    }
  }
  QDir().mkpath(temp.path()+"/out");QImage image(400,600,QImage::Format_RGB32);image.fill(Qt::white);image.setDotsPerMeterX(11811);image.setDotsPerMeterY(11811);image.save(temp.path()+"/page.png");
  const QString path=temp.path()+"/Recent project & test.ScanTailor";QFile file(path);file.open(QIODevice::WriteOnly);
  file.write("<project version=\"4\" outputDirectory=\"out\" layoutDirection=\"LTR\"><directories><directory id=\"1\" path=\".\"/></directories><files><file id=\"2\" dirId=\"1\" name=\"page.png\"/></files><images><image id=\"3\" fileId=\"2\" fileImage=\"0\" subPages=\"1\"><size width=\"400\" height=\"600\"/><dpi horizontal=\"300\" vertical=\"300\"/></image></images><pages><page id=\"4\" imageId=\"3\" subPage=\"single\"/></pages><filters/></project>");file.close();
  try{std::cerr<<"construct window"<<std::endl;MainWindow window;HomeScreenChecks::run(window,path);std::cout<<"Home/recent-project reopen cycles passed"<<std::endl;return 0;}
  catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
}
