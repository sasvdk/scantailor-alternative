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
#include <QTextStream>
#include <QThread>
#include <QToolButton>
#include <QToolTip>
#include <QTranslator>
#include <QWheelEvent>
#include <QtPdf/QPdfDocument>
#include <QtPdf/QPdfDocumentRenderOptions>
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
#include "RelinkingDialog.h"
#include "RelinkingDialogTestAccess.h"
#include "ScenarioHarness.h"
#include "ScenarioModes.h"
#include "SerializableSpline.h"
#include "SettingsDialog.h"
#include "ShowInExplorer.h"
#include "StageListView.h"
#include "StageSequence.h"
#include "StyledIconPack.h"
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
using scenario::require;
using scenario::settle;
using scenario::waitUntil;

void HomeScreenChecks::pdfImport(const QString& workDirArg) {
  const QString workDir = QDir::cleanPath(QDir::fromNativeSeparators(workDirArg));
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
      if (i > 0)
        writer.newPage();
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
  require(pdf_import::fileNames(1200, "page-").last() == "page-1200.tif"
              && pdf_import::fileNames(3, "page-").first() == "page-001.tif",
          "file names");

  MainWindow window;
  window.resize(1000, 700);
  window.show();
  settle();
  require(window.findChild<QAction*>("actionImportPdf") != nullptr, "File > Import PDF…");
  require(window.findChild<QPushButton*>("importPdfButton") != nullptr, "Import PDF on the home screen");

  QString folder;
  const QString shots = qEnvironmentVariable("STA_PDF_SHOTS");
  folder = Access::importPdf(window, pdfPath, [&](PdfImportDialog& dialog) {
    dialog.show();
    settle();
    if (!shots.isEmpty()) {
      QDir().mkpath(shots);
      dialog.grab().save(shots + "/pdf-import-dialog.png");
    }
    require(QDir::fromNativeSeparators(child<QLineEdit>(dialog, "pdfFolder")->text()) == workDir + "/scan test",
            "default folder");
    require(child<QSpinBox>(dialog, "pdfDpi")->value() == 300, "dialog DPI");
    require(dialog.options().exactPixels, "exact pixels at the scans' DPI");
    static_cast<QDialog&>(dialog).accept();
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
        const int d
            = std::max({std::abs(qRed(p) - qRed(q)), std::abs(qGreen(p) - qGreen(q)), std::abs(qBlue(p) - qBlue(q))});
        maxDiff = std::max(maxDiff, d);
        sum += d;
      }
    }
    std::cerr << names[i] << ": format " << int(got.format()) << ", max difference " << maxDiff << ", mean "
              << sum / (600.0 * 900.0) << std::endl;
    if (i == 0)
      require(!got.isGrayscale(), "colour page stays colour");
    if (i == 1)
      require(got.format() == QImage::Format_Indexed8 && got.isGrayscale(), "grey page is 8-bit grey");
    if (i == 2)
      require(got.depth() == 1, "black and white page is 1-bit");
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
    while (bytes[start] == '\r' || bytes[start] == '\n')
      ++start;
    const qsizetype end = bytes.indexOf("\xff\xd9", start);
    require(end > start, "JPEG end marker");
    const QImage jpeg
        = QImage::fromData(bytes.mid(start, end + 2 - start), "JPG").convertToFormat(QImage::Format_RGB32);
    require(jpeg.size() == QSize(600, 900), "embedded JPEG decodes");
    pdf_import::Options o;
    o.dpi = 300;
    o.exactPixels = true;
    const QImage page = pdf_import::renderPage(jpegPdf, 0, o).convertToFormat(QImage::Format_RGB32);
    int maxDiff = 0;
    for (int y = 0; y < 900; ++y)
      for (int x = 0; x < 600; ++x) {
        const QRgb p = page.pixel(x, y), q = jpeg.pixel(x, y);
        maxDiff = std::max(
            {maxDiff, std::abs(qRed(p) - qRed(q)), std::abs(qGreen(p) - qGreen(q)), std::abs(qBlue(p) - qBlue(q))});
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
    child<QLineEdit>(dialog, "pdfFolder")->setText(QDir::toNativeSeparators(folder));
    QTimer::singleShot(300, [] {
      if (QWidget* w = QApplication::activeModalWidget())
        w->close();
    });
    static_cast<QDialog&>(dialog).accept();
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
  waitUntil([] { return scenario::findTopLevel<ProjectFilesDialog>() != nullptr; }, 10s, "the New project window");
  ProjectFilesDialog* files = scenario::findTopLevel<ProjectFilesDialog>();
  require(files != nullptr, "New project window opens");
  waitUntil([&] { return files->inProjectFiles().size() >= 3; }, 5s, "the three pages in the new project");
  require(files->inProjectFiles().size() == 3, "the three pages are in the new project");
  require(QDir::fromNativeSeparators(files->inputDirectory()) == folder, "input folder");
  if (!shots.isEmpty())
    files->grab().save(shots + "/pdf-new-project.png");
  files->reject();
  settle();
  (void) context;
  std::cerr << "pdf import checks passed" << std::endl;
}

// 1.0.83: the New project dialog's progress bar shows only while files load (UI-027); the
// Relinking dialog says what to do, shows each row's status in words and icon, and has Relink
// folder… / Relink file… buttons (UI-025).
void HomeScreenChecks::dialogsUx(const QString& dir) {
  {
    ProjectFilesDialog files;
    files.show();
    settle();
    require(!child<QProgressBar>(files, "progressBar")->isVisible(),
            "the New project progress bar shows before any files load");
  }
  QDir().mkpath(dir);
  const QString present = dir + "/present.png";
  {
    QImage img(10, 10, QImage::Format_RGB32);
    img.fill(Qt::white);
    require(img.save(present), "cannot write test file");
  }
  RelinkingDialog relink(dir + "/x.ScanTailor");
  auto collect = relink.pathCollector();
  collect(RelinkablePath(present, RelinkablePath::File));
  collect(RelinkablePath(dir + "/gone/missing.png", RelinkablePath::File));
  relink.show();
  waitUntil([&] { return RelinkAccess::missingCount(relink) != 0; }, 5s,
            "the Relinking dialog to find the missing file");
  auto* listView = child<QListView>(relink, "listView");
  auto* relinkFolderButton = child<QPushButton>(relink, "relinkFolderButton");
  auto* relinkFileButton = child<QPushButton>(relink, "relinkFileButton");
  const QString summary = child<QLabel>(relink, "relinkSummary")->text();
  std::cout << "relink summary: " << summary.left(60).toStdString() << std::endl;
  require(summary.startsWith("1 file or folder is missing."), "Relinking summary does not count the missing file");
  QStringList rows;
  for (int i = 0; i < listView->model()->rowCount(); ++i)
    rows << listView->model()->index(i, 0).data().toString();
  std::cout << "relink rows: " << rows.join(" | ").toStdString() << std::endl;
  require(rows.size() == 2
              && std::any_of(rows.begin(), rows.end(), [](const QString& r) { return r.startsWith("Missing"); })
              && std::any_of(rows.begin(), rows.end(), [](const QString& r) { return r.startsWith("Found"); }),
          "rows do not say Found / Missing");
  require(!relinkFolderButton->isEnabled() && !relinkFileButton->isEnabled(),
          "relink buttons enabled without a selection");
  listView->setCurrentIndex(listView->model()->index(0, 0));
  settle();
  require(relinkFolderButton->isEnabled() && relinkFileButton->isEnabled(),
          "relink buttons disabled with a file selected");
  std::cout << "dialog UX checks passed" << std::endl;
}

void scenario::registerImportAndDialogModes(std::vector<ScenarioMode>& modes) {
  modes.push_back(pathMode("--dialogs-ux", &HomeScreenChecks::dialogsUx, "<folder>"));
  modes.push_back(pathMode("--pdf-import", &HomeScreenChecks::pdfImport, "<folder>"));
}
