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

// Deskew frame view: renders the grid and frame views of one page and drags the
// frame's bottom-left corner, checking the angles the view reports.
// Content box probe: runs the Select Content detector on one image with its debug images
// saved as numbered PNGs. angle/oblique are the page's deskew settings from the project.
namespace {
class SavingDebugImages : public DebugImages {
 public:
  explicit SavingDebugImages(QString dir) : m_dir(std::move(dir)) {}
  void add(const QImage& image, const QString& label, const boost::function<QWidget*(const QImage&)>&) override {
    QString name = label.section(' ', 0, 0);
    if (label.startsWith("box_"))
      name = label;
    name.replace(QRegularExpression("[^A-Za-z0-9_,x ]"), "_");
    image.save(QStringLiteral("%1/%2-%3.png").arg(m_dir).arg(++m_count, 2, 10, QLatin1Char('0')).arg(name));
    if (label.startsWith("box_") || label.contains("trim"))
      std::cout << label.toStdString() << std::endl;
  }
  void add(const imageproc::BinaryImage& image,
           const QString& label,
           const boost::function<QWidget*(const QImage&)>& f) override {
    add(image.toQImage(), label, f);
  }
  bool empty() const override { return true; }
  AutoRemovingFile retrieveNext(QString*, boost::function<QWidget*(const QImage&)>*) override {
    return AutoRemovingFile();
  }

 private:
  QString m_dir;
  int m_count = 0;
};
}  // namespace

static int runContentBoxProbe(const QString& imagePath,
                              double angle,
                              double oblique,
                              const QString& outDir,
                              int dpi = 0) {
  QImage image = ImageLoader::load(imagePath);
  if (dpi > 0) {  // The project's DPI for the image, which can differ from the file's own.
    image.setDotsPerMeterX(qRound(dpi / 0.0254));
    image.setDotsPerMeterY(qRound(dpi / 0.0254));
  }
  if (image.isNull()) {
    std::cerr << "cannot load " << imagePath.toStdString() << std::endl;
    return 1;
  }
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
    const QStringList words
        = QString(
              "she stopped the pinto threw the reins over his head and slid down then started running up the path that "
              "led to the top of the cliff a slim little figure in faded levis")
              .split(' ');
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
    std::cerr << "content box reaches the faint scratch left of the text (text starts near 200, scratch at 118-150)"
              << std::endl;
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
  scenario::settle();
  view.grab().save(outDir + "/1-grid.png");
  view.setFrameView(true);
  scenario::settle();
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
  scenario::settle();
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
  scenario::settle();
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
  if (image.isNull())
    return 1;
  ImageTransformation xform(QRectF(image.rect()), Dpi(300, 300));
  xform.setPostRotation(rotation);
  xform.setPostOblique(oblique);
  const GrayImage straight(
      transformToGray(image, xform.transform(), xform.resultingRect().toRect(), OutsidePixels::assumeColor(Qt::white)));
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
              << (byEdges ? -*byEdges : 0.0) << ", needed " << (-2.0 * std::atan(k) * 180.0 / M_PI)
              << " (horizontal skew " << h.angle() << ", confidence " << h.confidence() << ")" << std::endl;
  }
  return 0;
}

static int obliqueProbeMode(const QStringList& args) {
  return runObliqueProbe(args[2], args[3].toDouble(), args[4].toDouble());
}

static int contentBoxProbeMode(const QStringList& args) {
  return runContentBoxProbe(args[2], args[3].toDouble(), args[4].toDouble(), args[5],
                            args.size() == 7 ? args[6].toInt() : 0);
}

static int deskewFrameMode(const QStringList& args) {
  return runDeskewFrameCheck(args[2], args[3]);
}

static int contentBoxHolesMode(const QStringList& args) {
  return runContentBoxHolesCheck(args[2]);
}

void scenario::registerDetectionModes(std::vector<ScenarioMode>& modes) {
  modes.push_back({"--oblique-probe", 3, 3, "<image> <rotation> <oblique>", obliqueProbeMode});
  modes.push_back({"--deskew-frame", 2, 2, "<image> <output folder>", deskewFrameMode});
  modes.push_back({"--content-box-holes", 1, 1, "<folder>", contentBoxHolesMode});
  modes.push_back(
      {"--content-box-probe", 4, 5, "<image> <angle> <oblique> <output folder> [<number>]", contentBoxProbeMode});
}
