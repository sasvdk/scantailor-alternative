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
#include <QStandardPaths>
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
#include "ComicBookDialogTestAccess.h"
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
using DialogAccess = ComicBookDialog::TestAccess;
using scenario::child;
using scenario::holdFor;
using scenario::require;
using scenario::settle;
using scenario::waitForIdle;
using scenario::waitUntil;

// Programs that read comic files independently of STA, to check what STA writes. Each one is optional: the check
// uses the ones this system has. libarchive's tar reads RAR 4 and ZIP; it is Windows' own tar.exe, the tar of
// macOS and bsdtar on Linux (libarchive-tools). WinRAR exists for Windows only; unrar and unzip are common elsewhere.
struct ArchiveReaders {
  QString rarTest;  // WinRAR's Rar.exe, which tests a RAR archive
  QString unrar;
  QString libarchiveTar;
  QString unzip;
  QString ditto;           // Apple's own ZIP reader (Archive Utility); macOS's unzip cannot read UTF-8 names
  bool dotNetZip = false;  // Windows PowerShell's .NET ZipFile
};

static QString existingFile(const QString& path) {
  return QFileInfo::exists(path) ? path : QString();
}

static ArchiveReaders findArchiveReaders() {
  ArchiveReaders readers;
#ifdef Q_OS_WIN
  readers.rarTest = existingFile("C:/Program Files/WinRAR/Rar.exe");
  readers.unrar = existingFile("C:/Program Files/WinRAR/UnRAR.exe");
  readers.libarchiveTar = existingFile("C:/Windows/System32/tar.exe");
  readers.dotNetZip = true;
#elif defined(Q_OS_MACOS)
  readers.unrar = QStandardPaths::findExecutable("unrar");
  readers.libarchiveTar = QStandardPaths::findExecutable("bsdtar");
  if (readers.libarchiveTar.isEmpty()) {
    readers.libarchiveTar = existingFile("/usr/bin/tar");  // the tar of macOS is libarchive's
  }
  readers.ditto = existingFile("/usr/bin/ditto");
#else
  readers.unrar = QStandardPaths::findExecutable("unrar");
  readers.unzip = QStandardPaths::findExecutable("unzip");
  readers.libarchiveTar = QStandardPaths::findExecutable("bsdtar");
#endif
  return readers;
}

void HomeScreenChecks::comicBook(const QString& path) {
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
    require(two.covers[FC] == "c/scan 2.jpg" && two.covers[BC] == "c/scan 10.jpg" && two.covers[IFC].isEmpty(),
            "two files: front and back, natural order");
    const auto lowerFirst = comic::assignCovers({"c/B.jpg", "c/a.jpg"}, none);
    require(lowerFirst.covers[FC] == "c/a.jpg" && lowerFirst.covers[BC] == "c/B.jpg",
            "two files: the order ignores upper and lower case");
    const auto three = comic::assignCovers({"c/a.jpg", "c/b.jpg", "c/c.jpg"}, none);
    require(three.covers[FC] == "c/a.jpg" && three.covers[IFC] == "c/b.jpg" && three.covers[IBC].isEmpty()
                && three.covers[BC] == "c/c.jpg",
            "three files");
    const auto four = comic::assignCovers({"c/d.jpg", "c/c.jpg", "c/b.jpg", "c/a.jpg"}, none);
    require(four.covers[FC] == "c/a.jpg" && four.covers[IFC] == "c/b.jpg" && four.covers[IBC] == "c/c.jpg"
                && four.covers[BC] == "c/d.jpg",
            "four files");
    const auto mixed = comic::assignCovers({"c/x back.jpg", "c/y.jpg", "c/z.jpg"}, none);
    require(mixed.covers[BC] == "c/x back.jpg" && mixed.covers[FC] == "c/y.jpg" && mixed.covers[IFC] == "c/z.jpg",
            "names first, then order");
    // 1.0.57: several files dropped on a slot fill that slot and the empty slots after it.
    const auto onFront = comic::assignCovers({"c/page-002.jpg", "c/page-001.tiff"}, none, FC);
    require(onFront.covers[FC] == "c/page-001.tiff" && onFront.covers[IFC] == "c/page-002.jpg"
                && onFront.covers[BC].isEmpty(),
            "two files on the front cover: front and inner front");
    std::array<QString, comic::kSlots> withIbc{};
    withIbc[IBC] = "c/ad.jpg";
    const auto skip = comic::assignCovers({"c/a.jpg", "c/b.jpg", "c/c.jpg"}, withIbc, FC);
    require(skip.covers[FC] == "c/a.jpg" && skip.covers[IFC] == "c/b.jpg" && skip.covers[IBC] == "c/ad.jpg"
                && skip.covers[BC] == "c/c.jpg",
            "filled slots are skipped");
    const auto onInnerBack = comic::assignCovers({"c/a.jpg", "c/b.jpg", "c/c.jpg"}, none, IBC);
    require(onInnerBack.covers[IBC] == "c/a.jpg" && onInnerBack.covers[BC] == "c/b.jpg"
                && onInnerBack.covers[FC] == "c/c.jpg",
            "after the last slot, earlier empty slots");
    const auto namedOnSlot = comic::assignCovers({"c/x back.jpg", "c/y.jpg"}, none, IFC);
    require(namedOnSlot.covers[BC] == "c/x back.jpg" && namedOnSlot.covers[IFC] == "c/y.jpg",
            "names still win on a slot drop");
    const auto replace = comic::assignCovers({"c/new1.jpg", "c/new2.jpg"}, four.covers, FC);
    require(replace.covers[FC] == "c/new1.jpg" && replace.unplaced == QStringList{"c/new2.jpg"},
            "the drop slot is replaced, no free slot for the rest");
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
    require(info.series == "Frontier Stories" && info.volume == "17" && info.number == "2" && info.year == "1948",
            "ComicInfo from the project name");
    require(comic::Settings().isDefault(), "default settings");
    // Name patterns with the issue details (1.0.41).
    comic::Settings bb;
    comic::fillInfoFromName(bb, "Big-Book Western v15 n04[1945-08]");
    require(bb.series == "Big-Book Western" && bb.volume == "15" && bb.number == "4" && bb.year == "1945"
                && bb.month == "08",
            "issue details from Big-Book Western v15 n04[1945-08]");
    const QString filePattern = "{series} v{volume} n{number:2} [{year}-{month}]";
    auto expand = [&](comic::Settings x, const QString& p) {
      return comic::expandPattern(p, x, "Big-Book Western v15 n04[1945-08]", false);
    };
    require(expand(bb, filePattern).text == "Big-Book Western v15 n04 [1945-08]"
                && expand(bb, filePattern).warnings.isEmpty(),
            "full pattern");
    comic::Settings noVolume = bb;
    noVolume.volume.clear();
    const auto nv = expand(noVolume, filePattern);
    require(
        nv.text == "Big-Book Western n04 [1945-08]" && nv.warnings.size() == 1 && nv.warnings[0].contains("{volume}"),
        "an empty code takes its letters along");
    comic::Settings noMonth = bb;
    noMonth.month.clear();
    require(expand(noMonth, filePattern).text == "Big-Book Western v15 n04 [1945]", "an empty month leaves [1945]");
    noMonth.year.clear();
    require(expand(noMonth, filePattern).text == "Big-Book Western v15 n04", "empty brackets go");
    const auto unknown = expand(bb, "{series} {pubisher}");
    require(unknown.text == "Big-Book Western" && unknown.warnings.size() == 1
                && unknown.warnings[0].contains("{pubisher}"),
            "an unknown code is named");
    require(expand(bb, "{project} {n}").warnings.size() == 1, "{n} only inside the comic");
    require(comic::expandPattern("{publisher} {series} p{n}{cover}", bb, "x", true, "003", QString()).text
                    == "Big-Book Western p003"
                && comic::expandPattern("{publisher} {series} p{n}{cover}", bb, "x", true, "001", "fc").text
                       == "Big-Book Western p001 fc",
            "pages and covers inside the comic");
    bb.filePattern = "  ";
    require(comic::comicFileName(bb, "Big-Book Western v15 n04[1945-08]") == "Big-Book Western v15 n04[1945-08]",
            "an empty file pattern uses the project name");
    require(comic::comicInfoXml(bb, {}).contains("<Month>8</Month>"), "ComicInfo.xml month");
    // A day for weeklies, one pattern for both (1.0.93).
    {
      require(bb.day.isEmpty() && !comic::comicInfoXml(bb, {}).contains("<Day>"), "a monthly has no day");
      const QString both = "{series} v{volume:2} n{number:2} [{year}-{month}-{day}] (sas)";
      const auto monthly = comic::expandPattern(both, bb, "x", false);
      require(monthly.text == "Big-Book Western v15 n04 [1945-08] (sas)" && monthly.warnings.isEmpty(),
              "an empty {day} goes with its dash, without a note");
      comic::Settings love;
      comic::fillInfoFromName(love, "Love Story Magazine v128 n01 [1936-10-03]");
      require(love.month == "10" && love.day == "03", "day from Love Story Magazine v128 n01 [1936-10-03]");
      require(comic::expandPattern(both, love, "x", false).text == "Love Story Magazine v128 n01 [1936-10-03] (sas)",
              "weekly name");
      const QByteArray xml = comic::comicInfoXml(love, {});
      require(xml.contains("<Month>10</Month>") && xml.contains("<Day>3</Day>")
                  && xml.indexOf("<Month>") < xml.indexOf("<Day>") && xml.indexOf("<Day>") < xml.indexOf("<PageCount>"),
              "ComicInfo.xml month and day, in schema order");
      comic::Settings typed = love;  // before 1.0.93 the day went into the Month field
      typed.month = "10-03";
      typed.day.clear();
      const QByteArray old = comic::comicInfoXml(typed, {});
      require(old.contains("<Month>10</Month>") && old.contains("<Day>3</Day>")
                  && comic::comicInfoWarnings(typed).isEmpty(),
              "Month 10-03 is month 10, day 3");
      typed.month = "Oct";
      require(!comic::comicInfoXml(typed, {}).contains("<Month>") && comic::comicInfoWarnings(typed).size() == 1,
              "an unusable month is named, not dropped silently");
    }
    std::cout << "patterns: " << expand(bb, filePattern).text.toStdString() << " | " << nv.text.toStdString()
              << std::endl;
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
    for (int line = 0; line < 28; ++line)
      p.fillRect(w / 12, h / 4 + line * (h / 40), w / 2 + (line * 37) % (w / 4), h / 120 + 1, QColor(25, 25, 25));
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
    require(
        TiffWriter::writeImage(inside, paint(700, 1000, QColor(230, 230, 210), QColor(90, 120, 160), "INSIDE FRONT")),
        "inside cover fixture");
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
        for (int x = 0; x < psd.width(); ++x)
          row[x] = char(c == 0 ? qRed(line[x]) : c == 1 ? qGreen(line[x]) : qBlue(line[x]));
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
  waitUntil([&] { return Access::isProjectLoaded(window); }, 10s, "the project to open");
  waitForIdle(window, 60s, "the project to open");
  auto* comicAction = child<QAction>(window, "actionComicBook");
  require(comicAction->isEnabled(), "Tools > Create comic book file missing or disabled");
  require(Access::session(window).comicBook().isDefault(), "a project without comic settings read some");
  // An existing project gets no <comic-book> element while nothing is set.
  require(Access::save(window, Access::session(window).projectFile()), "first save failed");
  auto projectXml = [&] {
    QFile f(path);
    f.open(QIODevice::ReadOnly);
    QDomDocument doc;
    doc.setContent(&f);
    return doc;
  };
  require(projectXml().documentElement().namedItem("comic-book").isNull(),
          "a comic-book element was written with default settings");

  require(comicAction->shortcut() == QKeySequence("Ctrl+B"), "Ctrl+B is not the comic book shortcut");
  scenario::activate(window);
  const auto comicWindowShown = [&] {
    ComicBookDialog* shown = Access::comicExporter(window).dialog();
    return shown && shown->isVisible();
  };
  QTest::keyClick(&window, Qt::Key_B, Qt::ControlModifier);  // Ctrl+B opens the window (1.0.44)
  settle();
  std::cout << "Ctrl+B opened the comic book window: "
            << (comicWindowShown() ? "yes" : "no (key not delivered off screen)") << std::endl;
  if (!comicWindowShown())
    comicAction->trigger();  // offscreen focus can swallow keys
  waitUntil(comicWindowShown, 10s, "the comic book window to open");
  ComicBookDialog* dialog = Access::comicExporter(window).dialog();
  require(dialog && dialog->isVisible(), "the comic book window did not open");
  auto* filePattern = child<QLineEdit>(*dialog, "comicFilePattern");
  auto* folder
      = static_cast<comic_ui::PathEdit*>(child<QLineEdit>(*dialog, "comicFolder"));  // PathEdit has no Q_OBJECT
  auto* filePreview = child<QLabel>(*dialog, "comicFilePreview");
  auto* fileWarnings = child<QLabel>(*dialog, "comicFileWarnings");
  auto* namePreview = child<QLabel>(*dialog, "comicNamePreview");
  auto* spaces = child<QComboBox>(*dialog, "comicSpaces");
  auto* projectDpiBox = child<QCheckBox>(*dialog, "comicProjectDpi");
  auto* innerCodes = child<QToolButton>(*dialog, "comicInnerCodes");
  auto* fileCodes = child<QToolButton>(*dialog, "comicFileCodes");
  auto* defaultsButton = child<QToolButton>(*dialog, "comicDefaults");
  auto* assignedNote = child<QFrame>(*dialog, "comicAssigned");
  auto* warningFrame = child<QFrame>(*dialog, "comicWarning");
  const QStringList pages = Access::comicExporter(window).finishedPageFiles();
  require(pages.size() == 126, "the comic does not see 126 pages");
  require(warningFrame->isVisible() && DialogAccess::warningText(*dialog)->text().contains("no finished file"),
          "no warning about pages without a finished file");
  // Finished pages: gray, colour and black-and-white TIFF at 300 dpi, where the Output stage puts them.
  QVector<QRgb> grays;
  for (int g = 0; g < 256; ++g)
    grays << qRgb(g, g, g);
  for (int i = 0; i < pages.size(); ++i) {
    const QImage rgb = paint(900, 1350, i % 3 == 1 ? QColor(250, 236, 210) : QColor(245, 245, 245),
                             i % 3 == 1 ? QColor(120, 40, 30) : QColor(70, 70, 70), QString("Page %1").arg(i + 1));
    QImage page;
    if (i % 3 == 0) {
      const QImage gray = rgb.convertToFormat(QImage::Format_Grayscale8);
      page = QImage(gray.size(), QImage::Format_Indexed8);
      page.setColorTable(grays);
      for (int y = 0; y < gray.height(); ++y)
        memcpy(page.scanLine(y), gray.constScanLine(y), size_t(gray.width()));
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
  DialogAccess::refreshPagesState(*dialog);
  std::cout << "warning after the pages exist: " << DialogAccess::warningText(*dialog)->text().toStdString()
            << std::endl;
  require(!DialogAccess::warningText(*dialog)->text().contains("no finished file"), "pages still reported missing");

  // Drops: several files on the row, Undo, several on one slot, tiles dragged onto each other.
  auto dropFiles = [&](QWidget* target, const QStringList& files) {
    QMimeData mime;
    QList<QUrl> urls;
    for (const QString& f : files)
      urls << QUrl::fromLocalFile(f);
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
  require(assignedNote->isVisible(), "the assignment note is not shown");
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
    for (int s = 0; s < comic::kSlots; ++s)
      dialog->setCoverFile(s, QString());
    dropFiles(tile("fc"), {second, scan});
    std::cout << "two files on the front cover: " << dialog->assignmentText().toStdString() << std::endl;
    require(covers()[FC] == second && covers()[IFC] == scan && covers()[IBC].isEmpty() && covers()[BC].isEmpty(),
            "two files dropped on the front cover did not fill front and inner front");
    for (int s = 0; s < comic::kSlots; ++s)
      dialog->setCoverFile(s, expected[size_t(s)]);
    require(covers() == expected, "covers not restored");
  }
  require(Access::session(window).comicBook().covers == expected, "the project does not hold the covers");
  const QString shots = qEnvironmentVariable("STA_COMIC_SHOTS");

  // Double-click opens a cover in its program; holding the mouse button shows it large.
  {
    QStringList opened;
    DialogAccess::openFileHook(*dialog) = [&](const QString& file) { opened << file; };
    QTest::mouseDClick(tile("fc"), Qt::LeftButton, Qt::NoModifier, tile("fc")->rect().center());
    settle();
    require(opened == QStringList{front}, "double-click did not open the front cover");
    QTest::mousePress(tile("ibc"), Qt::LeftButton, Qt::NoModifier, tile("ibc")->rect().center());
    holdFor(600ms, "press-and-hold opens the cover preview");
    QLabel* big = DialogAccess::coverPreview(*dialog);
    require(big && big->isVisible(), "holding the mouse button on a cover shows no preview");
    const QSize shown = big->pixmap().deviceIndependentSize().toSize();
    std::cout << "cover preview " << shown.width() << "x" << shown.height() << " on a screen of "
              << big->screen()->availableGeometry().height() << " px" << std::endl;
    require(shown.height() > 300 && shown.height() <= big->screen()->availableGeometry().height(),
            "the cover preview has the wrong size");
    QTest::mouseRelease(tile("ibc"), Qt::LeftButton, Qt::NoModifier, tile("ibc")->rect().center());
    settle();
    require(!big->isVisible(), "the cover preview stays after the mouse button is released");
    require(covers() == expected, "holding a cover changed the covers");
    DialogAccess::openFileHook(*dialog) = nullptr;
  }

  // A large cover fills most of the screen while held (1.0.40 cut it at two thirds).
  {
    const QString bigCover = work + "/covers/big front.jpg";
    require(paint(1600, 2400, QColor(240, 200, 60), QColor(160, 30, 30), "BIG").save(bigCover, "jpg", 85),
            "big cover fixture");
    dialog->setCoverFile(FC, bigCover);
    QTest::mousePress(tile("fc"), Qt::LeftButton, Qt::NoModifier, tile("fc")->rect().center());
    holdFor(600ms, "press-and-hold opens the cover preview");
    QLabel* big = DialogAccess::coverPreview(*dialog);
    const int screenH = big->screen()->availableGeometry().height();
    const QSize picture = big->pixmap().deviceIndependentSize().toSize();
    std::cout << "large cover preview: window " << big->width() << "x" << big->height() << ", picture "
              << picture.width() << "x" << picture.height() << ", screen " << screenH << " px" << std::endl;
    require(big->isVisible() && picture.height() > screenH * 2 / 3 + 10 && big->height() >= picture.height()
                && big->width() >= picture.width(),
            "a large cover preview is cut off or smaller than two thirds of the screen");
    QTest::mouseRelease(tile("fc"), Qt::LeftButton, Qt::NoModifier, tile("fc")->rect().center());
    settle();
    dialog->setCoverFile(FC, front);
    require(covers() == expected, "restoring the front cover failed");
  }

  // The comic book file: a name pattern and a folder; the project's own folder is stored as empty.
  {
    require(filePattern->text() == "{project}" && filePreview->text() == "trs.cbr", "default comic file name");
    filePattern->setText("My comic");
    emit filePattern->textEdited("My comic");
    require(dialog->settings().filePattern == "My comic" && dialog->archivePath() == root + "/My comic.cbr",
            "a typed file name is not used");
    const QString longFolder = QDir::toNativeSeparators(
        work
        + "/A long folder name to show the elided display/and another long folder/Big-Book Western v15 n04[1945-08]");
    folder->setPath(longFolder);
    folder->edited(longFolder);
    require(dialog->settings().folder == QDir::fromNativeSeparators(longFolder)
                && dialog->archivePath() == QDir::fromNativeSeparators(longFolder) + "/My comic.cbr",
            "a typed folder is not used");
    std::cout << "folder shown as: " << folder->text().toStdString() << std::endl;
    require(folder->text().contains(QChar(0x2026)) && folder->path() == longFolder && folder->toolTip() == longFolder,
            "a long folder is not shown shortened in the middle");
    folder->edited(QDir::toNativeSeparators(root));
    require(dialog->settings().folder.isEmpty(), "the project's own folder is not stored as the default");
    // Codes ▾ lists the codes with their values and adds one; an unknown code is named; Reset.
    QMenu* codesMenu = fileCodes->menu();
    emit codesMenu->aboutToShow();
    QAction* seriesCode = nullptr;
    QStringList shownCodes;
    for (QAction* a : codesMenu->actions()) {
      shownCodes << a->text().section('\t', 0, 0);
      if (a->text().startsWith("{series}\t"))
        seriesCode = a;
    }
    std::cout << "codes: " << shownCodes.join(" ").toStdString() << "; {series} shows "
              << (seriesCode ? seriesCode->text().section('\t', 1).toStdString() : std::string("?")) << std::endl;
    require(seriesCode && seriesCode->text().endsWith("\ttrs") && shownCodes.contains("{number:2}")
                && !shownCodes.contains("{n}"),
            "the Codes menu of the file name is wrong");
    filePattern->setCursorPosition(filePattern->text().size());
    filePattern->insert(" - ");
    emit filePattern->textEdited(filePattern->text());
    seriesCode->trigger();
    require(dialog->settings().filePattern == "My comic - {series}" && filePreview->text() == "My comic - trs.cbr",
            "a code from the menu is not added");
    filePattern->setText("{project} {pubisher}");
    emit filePattern->textEdited(filePattern->text());
    require(fileWarnings->isVisible() && fileWarnings->text().contains("{pubisher}"), "an unknown code is not named");
    for (QToolButton* b : dialog->findChildren<QToolButton*>()) {
      if (b->text() == "Reset" && b->parentWidget() == filePattern->parentWidget()
          && filePattern->geometry().top() - 6 < b->geometry().top()
          && b->geometry().top() < filePattern->geometry().bottom()) {
        b->click();
      }
    }
    require(dialog->settings().filePattern == "{project}" && !fileWarnings->isVisible(),
            "Reset did not bring back the file name pattern");
    emit innerCodes->menu()->aboutToShow();
    bool innerHasN = false;
    for (QAction* a : innerCodes->menu()->actions())
      innerHasN |= a->text().startsWith("{n}\t");
    require(innerHasN, "the Codes menu of the files inside lacks {n}");
  }

  // Defaults for new projects: save, STA's original, back to mine.
  {
    QLineEdit* publisher = dialog->findChild<QLineEdit*>("comicInfoPublisher");
    require(publisher != nullptr, "publisher field missing");
    publisher->setText("Popular Publications");
    emit publisher->textEdited(publisher->text());
    filePattern->setText("{series} v{volume} n{number:2} [{year}-{month}]");
    emit filePattern->textEdited(filePattern->text());
    const QList<QAction*> actions = defaultsButton->menu()->actions();
    require(actions.size() == 4, "Defaults menu");
    actions[0]->trigger();
    const comic::Settings mine = comic::loadDefaults();
    require(mine.filePattern == "{series} v{volume} n{number:2} [{year}-{month}]"
                && mine.publisher == "Popular Publications" && mine.pattern == dialog->settings().pattern,
            "Save as default did not store the patterns and publisher");
    actions[3]->trigger();
    require(dialog->settings().filePattern == "{project}" && dialog->settings().pattern == "{project} {n}{cover}"
                && dialog->settings().covers == expected,
            "STA's original settings are wrong or touched the covers");
    actions[1]->trigger();
    require(dialog->settings().filePattern == mine.filePattern && dialog->settings().covers == expected,
            "Reset to my defaults is wrong");
    const comic::Settings fresh = comic::withDefaults(comic::Settings(), comic::loadDefaults());
    require(fresh.filePattern == mine.filePattern && fresh.publisher == "Popular Publications"
                && fresh.covers == comic::Settings().covers,
            "a new project does not start with the defaults");
    std::cout << "defaults ok; file name with them: " << filePreview->text().toStdString() << std::endl;
    // 1.0.42: three-digit padding, Folder above Name, Edit to the image editor, readable hints.
    comic::Settings many;
    many.volume = "7";
    many.number = "112";
    require(comic::expandPattern("v{volume:3} n{number:3}", many, "x", false).text == "v007 n112",
            "padding with three digits");
    require(folder->mapTo(dialog, QPoint(0, 0)).y() < filePattern->mapTo(dialog, QPoint(0, 0)).y(),
            "Folder is not above Name");
    QStringList edited;
    DialogAccess::editFileHook(*dialog) = [&](const QString& file) { edited << file; };
    DialogAccess::editCover(*dialog, BC);
    DialogAccess::editFileHook(*dialog) = nullptr;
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
    spaces->setCurrentIndex(2);
    emit spaces->activated(2);
    require(dialog->settings().spaces == 2 && !namePreview->text().contains(' '),
            "the Spaces choice does not reach the preview");
    std::cout << "spaces as _: " << namePreview->text().section('\n', 0, 0).toStdString() << std::endl;
    spaces->setCurrentIndex(0);
    emit spaces->activated(0);
    const int projectDpi = Access::comicExporter(window).dialog() && DialogAccess::context(*dialog).projectDpi
                               ? DialogAccess::context(*dialog).projectDpi()
                               : 0;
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
    projectDpiBox->setChecked(true);
    {
      QString error;
      const ComicExportJob dpiJob = dialog->buildJob(true, &error);
      require(error.isEmpty() && dpiJob.projectDpi == projectDpi && !dpiJob.entries[0].copyAsIs
                  && dpiJob.entries[0].source == hiJpg,
              "a 600 dpi JPG cover is copied as is although it must be converted");
    }
    projectDpiBox->setChecked(false);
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
    for (const auto& [source, name] :
         std::vector<std::pair<QString, QString>>{{hiTif, "tif.jpg"}, {hiJpg, "jpg.jpg"}}) {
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
      std::cout << "600 dpi " << n << " -> " << out.width() << "x" << out.height() << " at " << density << " dpi"
                << std::endl;
      require(out.width() == 600 && out.height() == 900 && density == 300,
              std::string("a 600 dpi cover was not converted to 300 dpi: ") + n);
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
    settle();
    const int contentMin = DialogAccess::content(*dialog)->layout()->totalMinimumSize().width();
    if (!shots.isEmpty() && QDir().mkpath(shots))
      dialog->grab().save(shots + "/comic-minimum.png");
    std::cout << "window " << dialog->width() << "x" << dialog->height() << ", minimum " << dialog->minimumWidth()
              << "x" << dialog->minimumHeight() << ", content needs " << contentMin << " wide, viewport "
              << DialogAccess::scroll(*dialog)->viewport()->width() << std::endl;
    require(DialogAccess::scroll(*dialog)->horizontalScrollBarPolicy() == Qt::ScrollBarAlwaysOff,
            "horizontal scrolling");
    require(DialogAccess::scroll(*dialog)->viewport()->width() >= contentMin, "the content is clipped at the right");
    const int before = dialog->minimumHeight();
    DialogAccess::more(*dialog)->setChecked(true);
    settle();
    const int screenH = dialog->screen()->availableGeometry().height();
    std::cout << "with More options: minimum height " << before << " -> " << dialog->minimumHeight() << " (screen "
              << screenH << ")" << std::endl;
    require(dialog->minimumHeight() > before || dialog->minimumHeight() >= screenH - 200,
            "the window does not grow with More options");
    require(dialog->height() >= dialog->minimumHeight(), "the window is smaller than its minimum");
    DialogAccess::more(*dialog)->setChecked(false);
    dialog->resize(800, 700);
    settle();
  }

  // Names with characters outside Latin-1 (an en dash) and inside it (u umlaut).
  comic::Settings named = Access::session(window).comicBook();
  named.pattern = QString::fromUtf8("{project} \u2013 {n}{cover}");
  named.labels[BC] = QString::fromUtf8("r\u00fcck");
  named.keepJpg = true;
  Access::session(window).setComicBook(named);
  dialog->hide();
  dialog->show();
  settle();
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
    for (const auto& e : job.entries)
      names << e.name;
    require(names.size() == 130, "130 files expected");
    require(names.first() == QString::fromUtf8("trs \u2013 001 fc.jpg")
                && names[1] == QString::fromUtf8("trs \u2013 002 ifc.jpg"),
            "cover names");
    require(
        names[2] == QString::fromUtf8("trs \u2013 003.jpg") && names[127] == QString::fromUtf8("trs \u2013 128.jpg"),
        "page names");
    require(names[128] == QString::fromUtf8("trs \u2013 129 ibc.jpg")
                && names[129] == QString::fromUtf8("trs \u2013 130 r\u00fcck.jpg"),
            "back cover names");
    require(
        job.entries[0].copyAsIs && !job.entries[1].copyAsIs && !job.entries[128].copyAsIs && job.entries[129].copyAsIs,
        "JPG covers copied, others converted");
  }

  // Answers the questions the export asks (pages not up to date, replace) with Yes.
  QStringList questions, warnings;
  QTimer answer;
  QObject::connect(&answer, &QTimer::timeout, [&] {
    auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
    if (!box)
      return;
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
    DialogAccess::startExport(*dialog, archive);
    if (!shots.isEmpty() && !QFileInfo::exists(shots + "/comic-progress.png"))
      dialog->grab().save(shots + "/comic-progress.png");
    waitUntil([&] { return !dialog->exportRunning(); }, 120s, "the comic export to finish");
    settle();
    require(warnings.isEmpty(), "export warning: " + warnings.join(" | ").toStdString());
    waitUntil([&] { return DialogAccess::stack(*dialog)->currentIndex() == 2; }, 5s, "the finished page to show");
    if (!shots.isEmpty() && !QFileInfo::exists(shots + "/comic-done.png"))
      dialog->grab().save(shots + "/comic-done.png");
    {
      // Show in Explorer selects the file (1.0.45; 1.0.39 to 1.0.44 opened Documents for paths with spaces).
      QString program, arguments;
      explorer::setLaunchHookForChecks([&](const QString& p, const QString& a) {
        program = p;
        arguments = a;
      });
      dialog->findChild<QPushButton*>("comicShowInExplorer")->click();
      explorer::setLaunchHookForChecks(nullptr);
      const QString done = DialogAccess::donePath(*dialog);
      if (QFileInfo(done).isFile())
        require(explorer::isSelectLaunch(program, arguments, done),
                "Show in Explorer does not select the comic book file");
      else
        require(program.isEmpty() && arguments == QUrl::fromLocalFile(done).toString(),
                "Show in Explorer does not open the JPG folder");
    }
    std::cout << DialogAccess::doneTitle(*dialog)->text().toStdString() << ": "
              << DialogAccess::doneDetails(*dialog)->text().replace('\n', " | ").toStdString() << std::endl;
    return DialogAccess::donePath(*dialog);
  };
  auto run = [&](const QString& exe, const QStringList& args) {
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(exe, args);
    if (!process.waitForFinished(180000))
      return std::make_pair(-1, QString("did not finish"));
    return std::make_pair(process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -2,
                          QString::fromLocal8Bit(process.readAll()));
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
      std::cout << what << ": " << found.size() << " files, first "
                << (found.isEmpty() ? std::string() : found.first().toStdString()) << std::endl;
      require(false, std::string(what) + ": names differ");
    }
    for (const QString& name : wanted) {
      if (name == "ComicInfo.xml")
        continue;
      require(readAll(folder + "/" + name) == readAll(reference + "/" + name),
              std::string(what) + ": bytes differ in " + name.toStdString());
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
      if (uchar(b[i]) != 0xFF) {
        ++i;
        continue;
      }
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
  const ArchiveReaders readers = findArchiveReaders();

  // A cover cut short by a failed copy (1.0.120): its tile says so, and the export stops and names it.
  {
    QFile whole(front);
    require(whole.open(QIODevice::ReadOnly), "cannot read the front cover fixture");
    const QByteArray half = whole.readAll().left(int(whole.size() / 2));
    const QString damaged = work + "/covers/damaged front.jpg";
    QFile cut(damaged);
    require(cut.open(QIODevice::WriteOnly) && cut.write(half) == half.size(), "cannot write the damaged cover");
    cut.close();
    dialog->setCoverFile(FC, damaged);
    bool flagged = false;
    for (const QLabel* label : tile("fc")->findChildren<QLabel*>()) {
      flagged = flagged || label->text() == "can't be read";
    }
    require(flagged, "the tile of a damaged cover does not say it can't be read");
    DialogAccess::startExport(*dialog, true);
    waitUntil([&] { return !warnings.isEmpty(); }, 5s, "the damaged cover warning");
    require(warnings.last().contains("damaged front.jpg") && !dialog->exportRunning(),
            "the export of a damaged cover did not stop with its name: " + warnings.join(" | ").toStdString());
    warnings.clear();
    dialog->setCoverFile(FC, front);
    require(covers() == expected, "restoring the front cover after the damaged cover check failed");
  }

  // CBR, JPG files kept.
  const QString cbr = exportNow(true);
  require(cbr == root + "/trs.cbr", "the CBR is not next to the project, named after it: " + cbr.toStdString());
  require(!questions.isEmpty() && questions.first().contains("not up to date"),
          "no question about pages that are not up to date");
  const QString kept = root + "/trs jpg";
  require(QDir(kept).entryList(QDir::Files).size() == 130, "the kept JPG folder does not hold 130 files");
  require(readAll(cbr).startsWith(QByteArray("Rar!\x1a\x07\x00", 7)), "not a RAR 4 file");
  require(readAll(kept + "/" + names[0]) == readAll(front) && readAll(kept + "/" + names[129]) == readAll(back),
          "JPG covers were not copied byte for byte");
  {
    const JpegInfo gray = jpegInfo(readAll(kept + "/" + names[2])), color = jpegInfo(readAll(kept + "/" + names[3])),
                   mono = jpegInfo(readAll(kept + "/" + names[4]));
    const JpegInfo tiffCover = jpegInfo(readAll(kept + "/" + names[1])),
                   psdCover = jpegInfo(readAll(kept + "/" + names[128]));
    std::cout << "JPG components gray " << gray.components << ", colour " << color.components << " sampling 0x"
              << std::hex << color.sampling << std::dec << ", black-and-white " << mono.components << ", TIFF cover "
              << tiffCover.components << ", PSD cover " << psdCover.components << "; dpi " << gray.density << " unit "
              << gray.unit << ", progressive " << color.progressive << std::endl;
    require(gray.components == 1 && mono.components == 1, "grayscale pages are not grayscale JPG");
    require(color.components == 3 && color.sampling == 0x22 && !color.progressive,
            "colour pages are not 4:2:0 baseline (Reading copy)");
    require(tiffCover.components == 3 && psdCover.components == 3, "TIFF or PSD cover not converted to colour JPG");
    require(gray.unit == 1 && gray.density == 300, "the DPI was not kept");
    require(psdCover.unit == 0, "a PSD without a resolution got a made-up DPI (Qt's 96 dpi default)");
    const QImage decoded(kept + "/" + names[3]);
    require(decoded.width() == 900 && decoded.height() == 1350, "converted page has the wrong size");
  }
  {
    QStringList used;
    if (!readers.rarTest.isEmpty()) {
      const auto test = run(readers.rarTest, {"t", "-idq", QDir::toNativeSeparators(cbr)});
      std::cout << "Rar.exe t: exit " << test.first << " " << test.second.trimmed().toStdString() << std::endl;
      require(test.first == 0, "WinRAR's test of the CBR failed");
      used << "Rar.exe t";
    }
    if (!readers.unrar.isEmpty()) {
      const QString out = work + "/unrar";
      QDir().mkpath(out);
      const auto x
          = run(readers.unrar, {"x", "-y", "-idq", QDir::toNativeSeparators(cbr), QDir::toNativeSeparators(out + "/")});
      require(x.first == 0, "UnRAR could not extract the CBR: " + x.second.toStdString());
      sameFiles(out, names, kept, "UnRAR");
      used << "UnRAR";
    }
    if (!readers.libarchiveTar.isEmpty()) {
      const QString viaTar = work + "/tar-cbr";
      QDir().mkpath(viaTar);
      const auto t
          = run(readers.libarchiveTar, {"-xf", QDir::toNativeSeparators(cbr), "-C", QDir::toNativeSeparators(viaTar)});
      require(t.first == 0, "tar (libarchive) could not extract the CBR: " + t.second.toStdString());
      sameFiles(viaTar, names, kept, "tar on the CBR");
      used << "tar (libarchive)";
    }
    std::cout << "CBR checked with "
              << (used.isEmpty() ? std::string("its RAR 4 signature only: no RAR reader on this system")
                                 : used.join(", ").toStdString())
              << std::endl;
  }

  // Huffman tables are fitted to the image (not libjpeg's standard ones), and the files match
  // IrfanView's at the same settings byte for byte (when IrfanView is installed; it runs with
  // its own settings file in the check folder, never the user's).
  {
    auto standardAcLuma = [](const QByteArray& b) {
      static const QByteArray standard("\x00\x02\x01\x03\x03\x02\x04\x03\x05\x05\x04\x04\x00\x00\x01\x7d", 16);
      for (int i = 2; i + 4 < b.size();) {
        if (uchar(b[i]) != 0xFF)
          return false;
        const int marker = uchar(b[i + 1]), length = (uchar(b[i + 2]) << 8) | uchar(b[i + 3]);
        if (marker == 0xDA)
          return false;
        if (marker == 0xC4) {
          for (int j = i + 4; j + 17 <= i + 2 + length;) {
            const QByteArray bits = b.mid(j + 1, 16);
            int count = 0;
            for (char c : bits)
              count += uchar(c);
            if (uchar(b[j]) == 0x10)
              return bits == standard;
            j += 17 + count;
          }
        }
        i += 2 + length;
      }
      return false;
    };
    require(!standardAcLuma(readAll(kept + "/" + names[2])) && !standardAcLuma(readAll(kept + "/" + names[3])),
            "JPG files use libjpeg's standard Huffman tables");
#ifdef Q_OS_WIN
    // IrfanView and QProcess::setNativeArguments exist on Windows only.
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
      const std::vector<std::pair<QString, int>> sources{
          {pages[0], 2}, {pages[1], 3}, {pages[2], 4}, {inside, 1}, {scan, 128}};
      for (const auto& [source, entry] : sources) {
        const QString target = out + "/" + QFileInfo(names[entry]).completeBaseName() + ".jpg";
        QProcess process;
        process.setProgram(irfan);
        process.setNativeArguments(QString("\"%1\" /ini=\"%2\\\" /jpgq=80 /convert=\"%3\"")
                                       .arg(QDir::toNativeSeparators(source), QDir::toNativeSeparators(ini),
                                            QDir::toNativeSeparators(target)));
        process.start();
        require(process.waitForFinished(60000) && QFileInfo::exists(target),
                "IrfanView did not convert " + QFileInfo(source).fileName().toStdString());
        // IrfanView copies "Exif" from some TIFFs (for STA's 1-bit pages: 2 KB from the start of
        // the file, image data, as the TIFF has no EXIF). Compare without APP1..APP15 and COM.
        auto withoutMetadata = [](const QByteArray& b) {
          QByteArray out = b.left(2);
          int i = 2;
          while (i + 4 <= b.size() && uchar(b[i]) == 0xFF) {
            const int marker = uchar(b[i + 1]), length = (uchar(b[i + 2]) << 8) | uchar(b[i + 3]);
            if (marker == 0xDA)
              break;
            if (!((marker >= 0xE1 && marker <= 0xEF) || marker == 0xFE))
              out += b.mid(i, 2 + length);
            i += 2 + length;
          }
          return out + b.mid(i);
        };
        const QByteArray ours = readAll(kept + "/" + names[entry]), theirs = readAll(target);
        const bool identical = ours == theirs, sameCoding = withoutMetadata(ours) == withoutMetadata(theirs);
        std::cout << "IrfanView " << QFileInfo(source).fileName().toStdString() << ": STA " << ours.size()
                  << " bytes, IrfanView " << theirs.size()
                  << (identical    ? ", identical"
                      : sameCoding ? ", identical apart from IrfanView's metadata block"
                                   : ", DIFFERENT")
                  << std::endl;
        require(withoutMetadata(ours) == ours, "STA's JPG holds a metadata block");
        require(sameCoding, "STA's JPG differs from IrfanView's for " + QFileInfo(source).fileName().toStdString());
      }
    }
#else
    std::cout << "IrfanView runs on Windows only: byte comparison skipped" << std::endl;
#endif
  }

  // CBZ with ComicInfo.xml, no JPG files kept.
  DialogAccess::stack(*dialog)->setCurrentIndex(0);
  DialogAccess::cbz(*dialog)->click();
  DialogAccess::keepJpg(*dialog)->setChecked(false);
  DialogAccess::comicInfo(*dialog)->setChecked(true);
  require(dialog->settings().cbz && !dialog->settings().keepJpg && dialog->settings().comicInfo,
          "the CBZ settings did not apply");
  require(QDir().rename(kept, work + "/kept-from-cbr"), "could not move the kept JPG folder aside");
  const QString keptCbr = work + "/kept-from-cbr";
  const QString cbz = exportNow(true);
  require(cbz == root + "/trs.cbz" && readAll(cbz).startsWith("PK\x03\x04"), "not a ZIP file next to the project");
  require(!QFileInfo::exists(kept), "JPG files were kept although Keep was off");
  require(QDir(root).entryList({".sta-comic-*"}, QDir::Dirs | QDir::Hidden).isEmpty(),
          "the temporary JPG folder was left behind");
  {
    QStringList withInfo = names;
    withInfo << "ComicInfo.xml";
    QStringList used;
    QString extracted;
    if (!readers.libarchiveTar.isEmpty()) {
      const QString viaTar = work + "/tar-cbz";
      QDir().mkpath(viaTar);
      const auto t
          = run(readers.libarchiveTar, {"-xf", QDir::toNativeSeparators(cbz), "-C", QDir::toNativeSeparators(viaTar)});
      require(t.first == 0, "tar could not extract the CBZ: " + t.second.toStdString());
      sameFiles(viaTar, withInfo, keptCbr, "tar on the CBZ");
      used << "tar";
      extracted = viaTar;
    }
    if (!readers.unzip.isEmpty()) {
      const QString viaUnzip = work + "/unzip-cbz";
      const auto u = run(readers.unzip, {"-q", "-o", cbz, "-d", viaUnzip});
      require(u.first == 0, "unzip could not extract the CBZ: " + u.second.toStdString());
      sameFiles(viaUnzip, withInfo, keptCbr, "unzip on the CBZ");
      used << "unzip";
      extracted = extracted.isEmpty() ? viaUnzip : extracted;
    }
    if (!readers.ditto.isEmpty()) {
      const QString viaDitto = work + "/ditto-cbz";
      const auto d = run(readers.ditto, {"-x", "-k", cbz, viaDitto});
      require(d.first == 0, "ditto could not extract the CBZ: " + d.second.toStdString());
      sameFiles(viaDitto, withInfo, keptCbr, "ditto on the CBZ");
      used << "ditto";
      extracted = extracted.isEmpty() ? viaDitto : extracted;
    }
    if (readers.dotNetZip) {
      const QString shellOut = work + "/dotnet-cbz";
      const auto z
          = run("powershell.exe", {"-NoProfile", "-Command",
                                   QString("Add-Type -AssemblyName System.IO.Compression.FileSystem; "
                                           "[IO.Compression.ZipFile]::ExtractToDirectory('%1','%2')")
                                       .arg(QDir::toNativeSeparators(cbz), QDir::toNativeSeparators(shellOut))});
      require(z.first == 0, ".NET could not extract the CBZ: " + z.second.toStdString());
      sameFiles(shellOut, withInfo, keptCbr, ".NET ZipFile on the CBZ");
      used << ".NET ZipFile";
      extracted = extracted.isEmpty() ? shellOut : extracted;
    }
    require(!extracted.isEmpty(), "no program on this system extracts a ZIP file (tar, unzip or ditto)");
    QFile info(extracted + "/ComicInfo.xml");
    info.open(QIODevice::ReadOnly);
    QDomDocument doc;
    require(bool(doc.setContent(&info)), "ComicInfo.xml is not XML");
    const QDomElement top = doc.documentElement();
    require(top.tagName() == "ComicInfo" && top.firstChildElement("PageCount").text() == "130",
            "ComicInfo.xml page count");
    QStringList types;
    for (QDomElement p = top.firstChildElement("Pages").firstChildElement("Page"); !p.isNull();
         p = p.nextSiblingElement("Page"))
      types << p.attribute("Image") + ":" + p.attribute("Type");
    std::cout << "ComicInfo pages: " << types.join(", ").toStdString() << ", series "
              << top.firstChildElement("Series").text().toStdString() << std::endl;
    require(types == QStringList({"0:FrontCover", "1:InnerCover", "128:InnerCover", "129:BackCover"}),
            "ComicInfo.xml cover pages");
    std::cout << "CBZ checked with " << used.join(", ").toStdString() << std::endl;
  }

  // Convert to JPG only: a folder, no comic file.
  DialogAccess::stack(*dialog)->setCurrentIndex(0);
  const QString jpgOnly = exportNow(false);
  require(jpgOnly == root + "/trs jpg" && QDir(jpgOnly).entryList(QDir::Files).size() == 130,
          "Convert to JPG only did not make the folder");
  sameFiles(jpgOnly, names, keptCbr, "JPG only");

  // Cancel: nothing half-written stays.
  DialogAccess::stack(*dialog)->setCurrentIndex(0);
  comic::Settings cancelled = dialog->settings();
  cancelled.folder = work;
  cancelled.filePattern = "cancelled";
  cancelled.cbz = false;
  Access::session(window).setComicBook(cancelled);
  dialog->hide();
  dialog->show();
  settle();
  DialogAccess::startExport(*dialog, true);
  // The cancel deliberately races a starting export; the check below tolerates both outcomes.
  holdFor(1ms, "cancel races a starting export");
  DialogAccess::exporter(*dialog)->cancel();
  waitUntil([&] { return !dialog->exportRunning(); }, 60s, "the cancelled export to end");
  settle();
  const bool finishedAnyway = DialogAccess::stack(*dialog)->currentIndex() == 2;
  std::cout << "cancel: " << (finishedAnyway ? "finished before the cancel arrived" : "stopped") << std::endl;
  if (!finishedAnyway) {
    require(QDir(work).entryList({"cancelled.cbr*"}, QDir::Files | QDir::Hidden).isEmpty(),
            "a cancelled export left a file");
    require(QDir(work).entryList({".sta-comic-*"}, QDir::Dirs | QDir::Hidden).isEmpty(),
            "a cancelled export left its temporary folder");
  }
  answer.stop();
  if (!shots.isEmpty()) {
    DialogAccess::stack(*dialog)->setCurrentIndex(0);
    DialogAccess::more(*dialog)->setChecked(true);
    settle();
    dialog->grab().save(shots + "/comic-setup-cbz.png");
  }

  // The settings are kept in the project file and come back on reopening.
  const comic::Settings saved = Access::session(window).comicBook();
  require(Access::save(window, Access::session(window).projectFile()), "save failed");
  {
    const QDomDocument doc = projectXml();  // the element needs its document alive
    const QDomElement el = doc.documentElement().namedItem("comic-book").toElement();
    require(!el.isNull(), "no comic-book element in the project file");
    QString text;
    QTextStream stream(&text);
    el.save(stream, 1);
    std::cout << text.toStdString();
  }
  Access::closeWithoutSaving(window);
  settle();
  {
    MainWindow again;
    again.show();
    again.openProject(path);
    waitUntil([&] { return Access::isProjectLoaded(again); }, 10s, "the project to open again");
    require(Access::session(again).comicBook() == saved, "the comic settings did not come back from the project file");
    require(!Access::projectInfo(again).unsaved, "a reopened project with comic settings reports unsaved changes");
    {
      // 1.0.59: Process pages runs in the background and the comic book window stays open.
      child<QAction>(again, "actionComicBook")->trigger();
      waitUntil(
          [&] {
            ComicBookDialog* shown = Access::comicExporter(again).dialog();
            return shown && shown->isVisible();
          },
          10s, "the comic book window to open again");
      ComicBookDialog* box = Access::comicExporter(again).dialog();
      require(box && box->isVisible(), "the comic book window did not open again");
      DialogAccess::refreshPagesState(*box);
      const int before = DialogAccess::notCurrentCount(*box);
      require(before > 2 && child<QFrame>(*box, "comicWarning")->isVisible(),
              "no pages to process for the background check");
      auto* process = box->findChild<QPushButton*>("comicProcessPages");
      require(process, "Process pages button missing");
      process->click();
      settle();
      require(box->isVisible() && box->processingRunning(), "Process pages closed the window or did not start");
      require(!DialogAccess::create(*box)->isEnabled() && !DialogAccess::jpgOnly(*box)->isEnabled(),
              "export buttons stay on while pages are processed");
      require(!Access::batchInProgress(again), "Process pages started the batch in the main window");
      waitUntil([&] { return Access::comicExporter(again).pagesDone() >= 2; }, 180s,
                "the background processing to finish two pages");
      std::cout << "background processing: " << DialogAccess::warningText(*box)->text().toStdString() << std::endl;
      require(DialogAccess::warningText(*box)->text().contains(QString(" of %1 done").arg(before)),
              "no progress in the warning");
      process->click();  // Stop
      waitUntil([&] { return !box->processingRunning(); }, 120s, "Stop to end the processing");
      require(!box->processingRunning() && box->isVisible(), "Stop did not end the processing");
      require(DialogAccess::notCurrentCount(*box) <= before - 2 && DialogAccess::notCurrentCount(*box) >= 0,
              "processed pages still count as not up to date");
      require(DialogAccess::create(*box)->isEnabled(), "export buttons stay off after processing");
      std::cout << "after Stop: " << DialogAccess::notCurrentCount(*box) << " of " << before
                << " pages still not up to date; window open" << std::endl;
      box->close();
    }
    Access::closeWithoutSaving(again);
  }
  std::cout << "comic book check ok" << std::endl;
}

void scenario::registerComicModes(std::vector<ScenarioMode>& modes) {
  modes.push_back(pathMode("--comic-project", &HomeScreenChecks::comicBook));
}
