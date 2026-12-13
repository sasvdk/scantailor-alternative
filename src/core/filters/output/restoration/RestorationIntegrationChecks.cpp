#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSpinBox>
#include <QThread>
#include "ImageLoader.h"
#include "PaperTexture.h"
#include "PerformanceDiagnostics.h"
#include "Zone.h"
#include "ZoneSet.h"
#include "filters/output/FillColorProperty.h"
#include "filters/output/editing/ImageView.h"
#include "filters/output/editing/IsolatedSpot.h"
#include "filters/output/render/FillCoverage.h"
#include "filters/output/render/FillEditingCache.h"
#include "filters/output/render/GrayscaleTone.h"
#include "filters/output/render/GrayscaleTonePreview.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include <tiffio.h>
#include <QApplication>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFontDatabase>
#include <QPainter>
#include <QTemporaryDir>
#include <iostream>
#include <opencv2/imgproc.hpp>
#include <stdexcept>
#include "CollapsibleGroupBox.h"
#include "FilterData.h"
#include "NullTaskStatus.h"
#include "TiffFileOpen.h"
#include "TiffReader.h"
#include "TiffWriter.h"
#include "filters/output/OptionsWidget.h"
#include "filters/output/OutputImageParams.h"
#include "filters/output/RenderParams.h"
#include "filters/output/Settings.h"
#include "filters/output/render/OutputGenerator.h"
#include "filters/output/restoration/Restoration.h"

static void require(bool ok, const char* why) {
  if (!ok)
    throw std::runtime_error(why);
}
static QImage generate(const QImage& input,
                       bool enabled,
                       output::ColorMode mode = output::PAPER_GRAYSCALE,
                       bool dewarp = false,
                       int tone = 0,
                       int whitePoint = 255,
                       QRectF alignmentBox = {},
                       int edgeMode = 1) {
  FilterData data(input);
  auto settings = std::make_shared<output::Settings>();
  PageId page(ImageId(QStringLiteral("restoration-fixture.tif")));
  output::Params params;
  params.setOutputDpi(Dpi(300, 300));
  params.setBlackOnWhite(true);
  output::ColorParams color;
  color.setColorMode(mode);
  auto common = color.colorCommonOptions();
  common.setFillMargins(false);
  common.setFillOffcut(false);
  output::PaperRestorationOptions paper;
  paper.enabled = enabled;
  paper.tone = tone;
  paper.whitePoint = whitePoint;
  paper.margins = edgeMode;
  common.setPaperRestoration(paper);
  color.setColorCommonOptions(common);
  params.setColorParams(color);
  settings->setParams(page, params);
  settings->setBlackOnWhite(page, true);
  output::OutputGenerator generator(data.xform(),
                                    QPolygonF(alignmentBox.isEmpty() ? QRectF(input.rect()) : alignmentBox));
  ZoneSet pictures, fills;
  dewarping::DistortionModel distortion;
  NullTaskStatus status;
  if (dewarp) {
    distortion.setTopCurve(dewarping::Curve(std::vector<QPointF>{{0, 0}, {double(input.width()), 0}}));
    distortion.setBottomCurve(dewarping::Curve(
        std::vector<QPointF>{{0, double(input.height())}, {double(input.width()), double(input.height())}}));
    require(distortion.isValid(), "Invalid dewarping fixture");
    settings->setDewarpingOptions(page, output::DewarpingOptions(output::MANUAL, false));
  }
  return generator
      .process(status, data, pictures, fills, distortion, params.depthPerception(), nullptr, nullptr, nullptr, page,
               settings)
      ->toImage();
}
int main(int argc, char** argv) {
  QApplication app(argc, argv);
  // Headless Windows test sessions may expose no system font database.
  int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
  if (font >= 0)
    app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(), 9));
  try {
    if (qEnvironmentVariableIsSet("STA_TONE_BENCH_BASE")) {
      PerformanceDiagnostics::startSampling();
      auto base = ImageLoader::load(qEnvironmentVariable("STA_TONE_BENCH_BASE"));
      require(!base.isNull(), "Cannot load tone benchmark base");
      auto bg = output::loadPaperTexture(qEnvironmentVariable("STA_TONE_BENCH_BACKGROUND"));
      ZoneSet fills;
      NullTaskStatus status;
      auto zero = output::composeGrayscaleTone(base, 0, 255, false, fills, QTransform(), bg, 89, status);
      output::ImageView view(zero, ImageViewBase::createDownscaledImage(zero));
      view.resize(900, 1100);
      view.show();
      app.processEvents();
      output::GrayscaleTonePreview preview(base, fills, QTransform(), bg, 89, false, &view);
      QElapsedTimer timer;
      int received = 0;
      QJsonArray timings;
      QObject::connect(&preview, &output::GrayscaleTonePreview::ready,
                       [&](const QImage& image, const QImage& downscaled, const QImage&, int tone, int white) {
                         require(view.replaceImage(image, downscaled), "Benchmark did not install preview");
                         timings.append(QJsonObject{
                             {"tone", tone}, {"white_point", white}, {"gui_installed_ms", timer.nsecsElapsed() / 1e6}});
                         ++received;
                       });
      for (int value : {0, 1, 2, 1, 0, -1, 0, 1, 2, 1, 0, -1}) {
        int before = received;
        timer.restart();
        preview.request(value, 255);
        while (received == before && timer.elapsed() < 10000) {
          app.processEvents();
          QThread::msleep(1);
        }
        require(received == before + 1, "Tone latency benchmark timed out");
      }
      QFile file(qEnvironmentVariable("STA_TONE_BENCH_REPORT"));
      require(file.open(QIODevice::WriteOnly), "Cannot write tone latency report");
      file.write(QJsonDocument(QJsonObject{{"width", base.width()},
                                           {"height", base.height()},
                                           {"runs", timings},
                                           {"includes_background", true},
                                           {"no_file_load_or_export_per_step", true}})
                     .toJson());
      return 0;
    }
    if (argc == 4 && QString::fromLocal8Bit(argv[1]) == "--profile-paper") {
      auto input = ImageLoader::load(QString::fromLocal8Bit(argv[2])).convertToFormat(QImage::Format_RGB888);
      require(!input.isNull(), "Cannot load profile input");
      cv::Mat pixels(input.height(), input.width(), CV_8UC3, input.bits(), input.bytesPerLine());
      restoration::Options options;
      options.diagnostics = false;
      QJsonObject stages;
      auto result = restoration::process(pixels, options, {},
                                         [&](const char* name, double ms) { stages[QString::fromLatin1(name)] = ms; });
      QByteArray raw;
      for (int y = 0; y < result.gray.rows; ++y)
        raw.append(reinterpret_cast<const char*>(result.gray.ptr(y)), result.gray.cols);
      QJsonObject report{
          {"stages", stages},
          {"width", input.width()},
          {"height", input.height()},
          {"pixel_sha256", QString::fromLatin1(QCryptographicHash::hash(raw, QCryptographicHash::Sha256).toHex())}};
      QFile file(QString::fromLocal8Bit(argv[3]));
      require(file.open(QIODevice::WriteOnly), "Cannot write profile");
      file.write(QJsonDocument(report).toJson());
      return 0;
    }
    if (argc == 4 && QString::fromLocal8Bit(argv[1]) == "--local-paper") {
      QFile source(QString::fromLocal8Bit(argv[2]));
      require(source.open(QIODevice::ReadOnly), "Cannot read diagnostic input");
      QImage input = TiffReader::readImage(source);
      require(!input.isNull(), "Cannot decode diagnostic TIFF");
      input = input.convertToFormat(QImage::Format_RGB888);
      cv::Mat pixels(input.height(), input.width(), CV_8UC3, input.bits(), input.bytesPerLine());
      restoration::Options options;
      options.marginCleanup = false;
      options.diagnostics = false;
      auto result = restoration::process(pixels, options);
      QImage output(result.gray.data, result.gray.cols, result.gray.rows, int(result.gray.step),
                    QImage::Format_Grayscale8);
      require(output.save(QString::fromLocal8Bit(argv[3])), "Cannot save diagnostic output");
      return 0;
    }
    // Shaded paper must clear without flattening distinct faint or dark ink.
    cv::Mat scan(480, 640, CV_8UC3);
    for (int y = 0; y < scan.rows; ++y)
      for (int x = 0; x < scan.cols; ++x) {
        const int paper = 155 + x * 45 / scan.cols + y * 12 / scan.rows;
        scan.at<cv::Vec3b>(y, x) = {uchar(paper + 30), uchar(paper), uchar(paper - 25)};
      }
    cv::line(scan, {70, 100}, {550, 100}, {45, 30, 20}, 3);
    cv::line(scan, {70, 200}, {550, 200}, {115, 85, 65}, 2);
    // Dense engraved / halftone block, distinct from scattered paper grain.
    for (int y = 300; y < 440; ++y)
      for (int x = 100; x < 500; ++x)
        if ((x + y) % 4 < 2)
          scan.at<cv::Vec3b>(y, x) = {60, 50, 40};
    restoration::Options opts;
    opts.marginCleanup = false;
    opts.diagnostics = false;
    auto clean = restoration::process(scan, opts);
    opts.interiorCleanup = false;
    auto prior = restoration::process(scan, opts);
    require(clean.gray.at<uchar>(40, 40) >= 250, "Local shaded paper did not clear");
    require(clean.gray.at<uchar>(100, 200) < 80, "Dark ink removed");
    require(clean.gray.at<uchar>(200, 200) < 220, "Faint ink removed");
    for (int y = 330; y < 410; ++y)
      for (int x = 150; x < 450; ++x)
        require(std::abs(int(clean.gray.at<uchar>(y, x)) - int(prior.gray.at<uchar>(y, x))) <= 1,
                "Dense artwork changed by local cleanup");
    // A low-contrast stroke must survive the stronger transition near ink.
    cv::Mat faint(300, 400, CV_8UC3, cv::Scalar(210, 180, 150));
    cv::line(faint, {30, 120}, {370, 120}, {180, 150, 120}, 2);
    cv::rectangle(faint, {80, 180, 200, 90}, {100, 100, 100}, cv::FILLED);
    opts.interiorCleanup = true;
    opts.tolerance = 8;
    auto faintResult = restoration::process(faint, opts);
    opts.interiorCleanup = false;
    auto faintReference = restoration::process(faint, opts);
    require(faintResult.gray.at<uchar>(120, 200) < 250, "Low contrast stroke disappeared");
    require(faintResult.gray.at<uchar>(220, 150) == faintReference.gray.at<uchar>(220, 150),
            "Solid gray artwork lightened");
    // Damage at the Photoshop action's fixed seed and wrong-colored patches
    // elsewhere must not dictate the sample or destroy the page's ink.
    cv::Mat paper(480, 640, CV_8UC3, cv::Scalar(210, 175, 135));
    cv::line(paper, {80, 240}, {550, 240}, {55, 35, 20}, 3);
    restoration::Options consensusOptions;
    consensusOptions.marginCleanup = false;
    consensusOptions.diagnostics = false;
    const auto undamaged = restoration::process(paper, consensusOptions);
    for (const auto damage : {cv::Scalar(0, 0, 0), cv::Scalar(255, 255, 255)}) {
      auto damaged = paper.clone();
      cv::rectangle(damaged, {60, 20, 50, 50}, damage, cv::FILLED);
      cv::rectangle(damaged, {0, 0, 640, 15}, cv::Scalar(255, 255, 255), cv::FILLED);
      cv::rectangle(damaged, {450, 350, 100, 70}, cv::Scalar(140, 90, 50), cv::FILLED);
      auto repaired = restoration::process(damaged, consensusOptions);
      require(repaired.gray.at<uchar>(180, 180) > 250, "Damaged seed corrupted paper consensus");
      require(repaired.gray.at<uchar>(240, 250) < 80, "Damaged seed removed ink");
    }
    cv::Mat blackPage(200, 240, CV_8UC3, cv::Scalar(0, 0, 0));
    auto noPaper = restoration::process(blackPage, consensusOptions);
    require(!noPaper.warnings.empty() && noPaper.gray.at<uchar>(100, 100) < 128,
            "Missing consensus erased a dark page");
    restoration::Options contextOptions;
    contextOptions.preserveMarginMarks = false;
    contextOptions.contextContent = {70, 60, 260, 470};
    cv::Mat contextScan(600, 400, CV_8UC3, cv::Scalar(210, 185, 155));
    for (int y = 70; y < 515; y += 20)
      cv::line(contextScan, {80, y}, {320, y}, {20, 20, 20}, 2);
    cv::circle(contextScan, {10, 300}, 3, {10, 10, 10}, cv::FILLED);
    cv::rectangle(contextScan, {190, 565, 12, 18}, {10, 10, 10}, 2);
    cv::rectangle(contextScan, {209, 565, 12, 18}, {10, 10, 10}, 2);
    cv::rectangle(contextScan, {340, 300, 3, 3}, {15, 15, 15},
                  cv::FILLED);  // Inside the former blanket protection band.
    cv::rectangle(contextScan, {52, 350, 8, 9}, {110, 65, 40}, cv::FILLED);  // Brown stain close to print.
    auto contextResult = restoration::process(contextScan, contextOptions);
    require(contextResult.marginMask.at<uchar>(300, 10) != 0, "Combined context did not remove isolated margin defect");
    require(contextResult.marginMask.at<uchar>(301, 341) != 0, "Tiny margin speck survived former safety band");
    require(contextResult.marginMask.at<uchar>(354, 55) != 0, "Brown margin stain survived colour comparison");
    contextOptions.marginCleanup = false;
    auto contextNoEdge = restoration::process(contextScan, contextOptions);
    require(cv::countNonZero(contextResult.gray(cv::Rect(180, 560, 50, 30))
                             != contextNoEdge.gray(cv::Rect(180, 560, 50, 30)))
                == 0,
            "Combined context erased plausible folio");
    require(cv::countNonZero(contextResult.gray(cv::Rect(80, 70, 240, 440))
                             != contextNoEdge.gray(cv::Rect(80, 70, 240, 440)))
                == 0,
            "Combined context changed protected print");
    // The original scan edge may sit well inside the expanded output canvas.
    restoration::Options shiftedOptions;
    shiftedOptions.preserveMarginMarks = false;
    shiftedOptions.contextContent = {70, 100, 260, 430};
    shiftedOptions.sourceBoundary = {{0, 55}, {400, 55}, {400, 600}, {0, 600}};
    cv::Mat shiftedScan(600, 400, CV_8UC3, cv::Scalar(210, 185, 155));
    for (int y = 110; y < 515; y += 20)
      cv::line(shiftedScan, {80, y}, {320, y}, {20, 20, 20}, 2);
    cv::rectangle(shiftedScan, {80, 55, 80, 5}, {40, 30, 20}, cv::FILLED);
    for (int y = 58; y < 80; y += 3)
      for (int x = 340; x < 390; x += 3)
        shiftedScan.at<cv::Vec3b>(y, x) = {145, 100, 70};
    auto shiftedResult = restoration::process(shiftedScan, shiftedOptions);
    require(shiftedResult.gray.at<uchar>(57, 100) == 255, "Moved original scan edge survived expanded output margin");
    require(shiftedResult.gray.at<uchar>(64, 352) == 255, "Weak contamination at moved source corner survived");
    shiftedOptions.marginCleanup = false;
    auto shiftedNoEdge = restoration::process(shiftedScan, shiftedOptions);
    require(cv::countNonZero(shiftedResult.gray(cv::Rect(80, 110, 240, 400))
                             != shiftedNoEdge.gray(cv::Rect(80, 110, 240, 400)))
                == 0,
            "Source-edge cleanup altered nearby printing");
    cv::Mat largeFooter(600, 600, CV_8UC3, cv::Scalar(210, 185, 155));
    for (int y = 100; y < 480; y += 20)
      cv::line(largeFooter, {80, y}, {520, y}, {20, 20, 20}, 2);
    cv::putText(largeFooter, "HUMOR", {110, 575}, cv::FONT_HERSHEY_SIMPLEX, 2, {95, 55, 30}, 4, cv::LINE_AA);
    restoration::Options footerOptions;
    footerOptions.preserveMarginMarks = false;
    footerOptions.contextContent = {70, 80, 460, 420};
    footerOptions.sourceBoundary = {{0, 0}, {600, 0}, {600, 600}, {0, 600}};
    auto footerClean = restoration::process(largeFooter, footerOptions);
    footerOptions.marginCleanup = false;
    auto footerReference = restoration::process(largeFooter, footerOptions);
    require(cv::countNonZero(footerClean.gray(cv::Rect(90, 520, 400, 70))
                             != footerReference.gray(cv::Rect(90, 520, 400, 70)))
                == 0,
            "Large footer lettering outside body guides was altered");
    int calls = 0;
    bool cancelled = false;
    try {
      restoration::process(scan, opts, [&] {
        if (++calls == 5)
          throw std::runtime_error("cancel");
      });
    } catch (const std::runtime_error&) {
      cancelled = true;
    }
    require(cancelled, "Restoration ignored cancellation");
    QDomDocument cacheDoc;
    auto cache = cacheDoc.createElement("output-image");
    output::OutputImageParams oldCache(cache);
    cache.setAttribute("paperCleanupRevision", 1);
    output::OutputImageParams newCache(cache);
    require(!oldCache.matches(newCache), "Old paper cleanup cache was accepted");
    require(newCache.matches(output::OutputImageParams(newCache.toXml(cacheDoc, "output-image"))),
            "Paper cleanup cache revision lost");
    {
      for (double scale : {1., 2.}) {
        QImage page(int(300 * scale), int(300 * scale), QImage::Format_RGB32);
        page.fill(QColor(210, 180, 140));
        QPainter p(&page);
        p.fillRect(QRectF(140 * scale, 140 * scale, 4 * scale, 4 * scale), QColor(120, 90, 65));
        p.end();
        auto zone = output::isolatedSpotZone(page, QPointF(142 * scale, 142 * scale), 12 * scale);
        require(zone.boundingRect().contains(QRectF(140 * scale, 140 * scale, 4 * scale, 4 * scale)),
                "Spot not fully covered");
        require(zone.boundingRect().width() < 12 * scale, "Spot zone is too broad");
        bool refused = false;
        try {
          output::isolatedSpotZone(page, QPointF(30, 30), 12 * scale);
        } catch (const std::runtime_error&) {
          refused = true;
        }
        require(refused, "Blank paper produced spot fill");
        QPainter near(&page);
        near.fillRect(QRectF(148 * scale, 140 * scale, 4 * scale, 8 * scale), Qt::black);
        near.end();
        refused = false;
        try {
          output::isolatedSpotZone(page, QPointF(142 * scale, 142 * scale), 12 * scale);
        } catch (const std::runtime_error&) {
          refused = true;
        }
        require(refused, "Nearby content was not protected");
      }
      QImage glyph(300, 300, QImage::Format_RGB32);
      glyph.fill(Qt::white);
      QPainter p(&glyph);
      p.fillRect(QRect(140, 140, 5, 16), Qt::black);
      p.end();
      // 1.0.79: stacked frames. A frame that a later, wider frame covers (with its feather) is
      // skipped; the wider one first and the narrower on top keeps both; a partial overlap keeps both.
      {
        auto frame = [](double m) {
          const double w = 1000, h = 1400;
          return QPolygonF{{m, h - m}, {m, m}, {0, 0}, {0, h},     {w, h},         {w, 0},
                           {0, 0},     {0, 0}, {m, m}, {w - m, m}, {w - m, h - m}, {m, h - m}};
        };
        const QSize page(1000, 1400);
        auto hidden = output::fillZonesHiddenByLater({frame(40), frame(100), frame(160)}, {24, 24, 24}, page);
        require(hidden[0] && hidden[1] && !hidden[2], "Covered stacked frames were not skipped");
        hidden = output::fillZonesHiddenByLater({frame(160), frame(40)}, {24, 24}, page);
        require(!hidden[0] && !hidden[1], "A wider frame under a narrower one was skipped");
        hidden = output::fillZonesHiddenByLater({frame(40), frame(60)}, {24, 24}, page);
        require(!hidden[0], "A frame whose feather shows past the next one was skipped");
        hidden = output::fillZonesHiddenByLater(
            {QPolygonF(QRectF(100, 100, 200, 200)), QPolygonF(QRectF(250, 100, 200, 200))}, {0, 0}, page);
        require(!hidden[0], "A partly covered zone was skipped");
        hidden = output::fillZonesHiddenByLater(
            {QPolygonF(QRectF(100, 100, 200, 200)), QPolygonF(QRectF(90, 90, 220, 220))}, {0, 0}, page);
        require(hidden[0], "A solid zone inside a later solid zone was not skipped");
      }
      // 1.0.78: Ctrl-click is the user's decision; a letter-sized mark on clean paper is removed too.
      auto bar = output::isolatedSpotZone(glyph, QPointF(142, 145), 12);
      require(bar.boundingRect().contains(QRectF(140, 140, 5, 16)), "Clicked letter-sized speck was not covered");
      // Larger than 5 mm: a hand-drawn zone is needed.
      QImage big(400, 400, QImage::Format_RGB32);
      big.fill(Qt::white);
      {
        QPainter q(&big);
        q.fillRect(QRect(150, 150, 70, 20), Qt::black);
      }
      bool refused = false;
      std::string why;
      try {
        output::isolatedSpotZone(big, QPointF(160, 160), 12);
      } catch (const std::runtime_error& e) {
        refused = true;
        why = e.what();
      }
      require(refused && why.find("5 mm") != std::string::npos, "Mark over 5 mm was not refused with its reason");
    }
    {
      QImage page(300, 300, QImage::Format_RGB32);
      page.fill(Qt::white);
      QPainter paint(&page);
      paint.drawEllipse(QRect(141, 141, 16, 16));
      paint.setPen(Qt::NoPen);
      paint.setBrush(Qt::black);
      for (int x = 100; x < 230; x += 24)
        paint.drawRect(QRect(x, 200, 12, 30));
      paint.end();
      auto zone = output::isolatedSpotZone(page, QPointF(150, 150), 12);
      require(zone.boundingRect().contains(QRectF(141, 141, 16, 16)),
              "Small black fragment misclassified as surrounding large text");
      auto near = output::isolatedSpotZone(page, QPointF(165, 149), 12);
      require(near == zone, "Near-miss click did not find same spot");
      bool refused = false;
      try {
        output::isolatedSpotZone(page, QPointF(210, 150), 12);
      } catch (const std::runtime_error&) {
        refused = true;
      }
      require(refused, "Search jumped to distant mark");
      if (qEnvironmentVariableIsSet("STA_SPOT_REAL_IMAGE")) {
        QImage real(qEnvironmentVariable("STA_SPOT_REAL_IMAGE"));
        require(!real.isNull(), "Real spot test image cannot load");
        for (auto click : {QPointF(1495, 167), QPointF(1512, 167), QPointF(1495, 152)}) {
          auto actual = output::isolatedSpotZone(real, click, 300. / 25.4, 20);
          require(actual.boundingRect().contains(QRectF(1488, 160, 17, 16)), "p634 speck not detected/fully covered");
          require(actual.boundingRect().bottom() < 200, "p634 repair touches printed line");
        }
      }
    }
    auto dark = output::grayscaleToneLut(1), light = output::grayscaleToneLut(-1),
         identity = output::grayscaleToneLut(0);
    for (int v = 0; v < 256; ++v) {
      require(identity[v] == v, "Zero tone is not identity");
      require(dark[v] <= v && light[v] >= v, "Levels direction reversed");
      require(std::abs(int(light[255 - v]) - (255 - int(dark[v]))) <= 1, "Lighten is not mirrored Darken");
    }
    require(dark[0] == 0 && dark[255] == 255 && light[0] == 0 && light[255] == 255, "Levels endpoints wrong");
    for (int v = 0; v < 256; ++v) {
      int oldDark = std::clamp(((v - 60) * 255 + 97) / 195, 0, 255),
          oldLight = std::clamp((v * 255 + 97) / 195, 0, 255);
      require(dark[v] == (v + oldDark + 1) / 2 && light[v] == (v + oldLight + 1) / 2,
              "Tone step is not half the previous pixel change");
    }
    auto white225 = output::grayscaleToneLut(0, 225);
    for (int v = 0; v < 256; ++v)
      require(white225[v] == std::min(255, (v * 255 + 112) / 225), "White-point Levels differs from test image");
    require(white225[0] == 0 && white225[225] == 255 && white225[255] == 255, "White-point endpoints changed");
    output::ColorCommonOptions original;
    require(!original.paperRestoration().enabled, "Default must be disabled");
    QDomDocument doc;
    auto xml = original.toXml(doc, "color-common-options");
    xml.removeChild(xml.namedItem("paper-restoration"));
    require(!output::ColorCommonOptions(xml).paperRestoration().enabled, "Old project enabled restoration");
    output::PaperRestorationOptions p;
    p.enabled = true;
    p.margins = 2;
    p.interior = false;
    p.tolerance = 25.5;
    p.tone = 2;
    p.whitePoint = 225;
    original.setPaperRestoration(p);
    require(output::ColorCommonOptions(original.toXml(doc, "options")) == original, "XML round trip failed");
    auto changed = original;
    p.tolerance = 26;
    changed.setPaperRestoration(p);
    require(changed != original, "Cache comparison ignores restoration");
    auto oldPaper = p.toXml(doc);
    oldPaper.removeAttribute("whitePoint");
    require(output::PaperRestorationOptions(oldPaper).whitePoint == 255,
            "Old projects gained a white-point adjustment");
    auto changedWhite = p;
    changedWhite.whitePoint = 224;
    require(!(changedWhite == p), "Cache equality ignores white point");
    auto unknown = p.toXml(doc);
    unknown.setAttribute("version", 999);
    require(!output::PaperRestorationOptions(unknown).enabled, "Unknown schema enabled restoration");
    output::ColorParams colors;
    colors.setColorMode(output::PAPER_GRAYSCALE);
    original.setNormalizeIllumination(true);
    colors.setColorCommonOptions(original);
    auto legacy = colors.toXml(doc, "color-params");
    legacy.setAttribute("colorMode", "colorOrGray");
    legacy.removeAttribute("modeVersion");
    require(output::ColorParams(legacy).colorMode() == output::PAPER_GRAYSCALE, "Legacy conversion not migrated");
    colors.setColorMode(output::COLOR_GRAYSCALE);
    require(output::ColorParams(colors.toXml(doc, "color-params")).colorMode() == output::COLOR_GRAYSCALE,
            "Explicit Color re-enabled inactive restoration");
    require(output::RenderParams(colors, output::SplittingOptions()).normalizeIllumination(),
            "Color lost its original normalization");
    colors.setColorMode(output::PAPER_GRAYSCALE);
    require(!output::RenderParams(colors, output::SplittingOptions()).normalizeIllumination(), "Double normalization");
    QImage image(240, 320, QImage::Format_RGB32);
    image.fill(QColor(210, 195, 170));
    image.setDotsPerMeterX(11811);
    image.setDotsPerMeterY(11811);
    {
      QPainter painter(&image);
      painter.setPen(QPen(Qt::black, 3));
      for (int y = 40; y < 285; y += 20)
        painter.drawLine(30, y, 210, y);
    }
    // Content rectangles may be deliberately reduced alignment anchors. They
    // must never become an implicit erase mask, including isolated page numbers.
    QImage alignmentFixture(400, 600, QImage::Format_RGB32);
    alignmentFixture.fill(QColor(210, 185, 155));
    alignmentFixture.setDotsPerMeterX(11811);
    alignmentFixture.setDotsPerMeterY(11811);
    {
      QPainter p(&alignmentFixture);
      p.setPen(QPen(Qt::black, 3));
      for (int y = 60; y < 520; y += 18)
        p.drawLine(45, y, 355, y);
      p.drawRect(195, 550, 8, 10);
      p.drawRect(207, 550, 8, 10);
    }
    const QRectF anchor(130, 65, 220, 440);
    auto noEdgeAnchor = generate(alignmentFixture, true, output::PAPER_GRAYSCALE, false, 0, 255, anchor, 0);
    auto clearAnchor = generate(alignmentFixture, true, output::PAPER_GRAYSCALE, false, 0, 255, anchor, 2);
    require(clearAnchor.copy(40, 55, 80, 470) == noEdgeAnchor.copy(40, 55, 80, 470),
            "Cleanup erased printing outside reduced alignment box");
    require(clearAnchor.copy(190, 545, 35, 25) == noEdgeAnchor.copy(190, 545, 35, 25),
            "Cleanup erased page number outside alignment box");
    auto off = generate(image, false), on = generate(image, true), offAgain = generate(image, false);
    require(off == offAgain, "Disabled output changed after enabled run");
    require(on.size() == off.size() && on != off, "Restoration missing or geometry changed");
    require(on.format() == QImage::Format_Indexed8 && on.allGray(), "Output is not grayscale8");
    auto whitened = generate(image, true, output::PAPER_GRAYSCALE, false, 0, 225);
    for (int y = 0; y < on.height(); ++y)
      for (int x = 0; x < on.width(); ++x)
        require(whitened.pixelIndex(x, y) == white225[on.pixelIndex(x, y)],
                "White point not applied in output generator");
    auto darker = generate(image, true, output::PAPER_GRAYSCALE, false, 1);
    auto lighter = generate(image, true, output::PAPER_GRAYSCALE, false, -1);
    for (int y = 0; y < on.height(); ++y)
      for (int x = 0; x < on.width(); ++x) {
        require(darker.pixelIndex(x, y) == dark[on.pixelIndex(x, y)], "Output darkening differs from Levels");
        require(lighter.pixelIndex(x, y) == light[on.pixelIndex(x, y)], "Output lightening differs from Levels");
      }
    {
      // Explicit pre-tone capture, not inversion of an already clipped export.
      QTemporaryDir directory;
      QImage background(80, 90, QImage::Format_RGB32);
      background.fill(QColor(207, 175, 135));
      const auto bgPath = directory.filePath("paper.png");
      require(background.save(bgPath), "Cannot save tone background");
      for (int dpi : {300, 600})
        for (bool withBackground : {false, true})
          for (bool invert : {false, true})
            for (bool offcutFlag : {false, true}) {
              auto state = std::make_shared<output::Settings>();
              PageId id(ImageId("tone-capture.tif"));
              output::Params config;
              config.setOutputDpi(Dpi(dpi, dpi));
              config.setBlackOnWhite(!invert);
              auto colors = config.colorParams();
              colors.setColorMode(output::PAPER_GRAYSCALE);
              auto common = colors.colorCommonOptions();
              common.setFillMargins(false);
              common.setFillOffcut(true);
              common.setFillOffcutFromPaper(offcutFlag);
              auto paper = common.paperRestoration();
              paper.enabled = true;
              paper.tone = 1;
              paper.whitePoint = 225;
              common.setPaperRestoration(paper);
              auto tex = common.paperTexture();
              tex.enabled = withBackground;
              tex.first = bgPath;
              tex.opacity = 89;
              common.setPaperTexture(tex);
              colors.setColorCommonOptions(common);
              config.setColorParams(colors);
              state->setParams(id, config);
              state->setBlackOnWhite(id, !invert);
              auto processing = state->getOutputProcessingParams(id);
              processing.setBlackOnWhiteSetManually(true);
              state->setOutputProcessingParams(id, processing);
              ZoneSet fills;
              PropertySet property;
              property.locateOrCreate<output::FillColorProperty>()->setColor(Qt::white);
              fills.add(Zone(SerializableSpline(QPolygonF(QRectF(25.3, 230.7, 30.5, 45.2))), property));
              FilterData data(image);
              auto xform = data.xform();
              xform.postScaleToDpi(config.outputDpi());
              output::OutputGenerator generator(xform, xform.transform().map(QPolygonF(QRectF(image.rect()))));
              ZoneSet pictures;
              dewarping::DistortionModel model;
              NullTaskStatus status;
              QImage captured;
              auto actual = generator
                                .process(status, data, pictures, fills, model, config.depthPerception(), nullptr,
                                         nullptr, nullptr, id, state, nullptr, false, &captured)
                                ->toImage();
              require(!captured.isNull() && output::grayscaleTonePreviewEligible(config, fills),
                      "Eligible tone base not captured");
              QImage unfilledCapture;
              ZoneSet noFills;
              generator.process(status, data, pictures, noFills, model, config.depthPerception(), nullptr, nullptr,
                                nullptr, id, state, nullptr, false, &unfilledCapture);
              require(unfilledCapture == captured,
                      "Fill zones affected pre-tone capture; neutral cache cannot omit them");
              auto composed = output::composeGrayscaleTone(captured, 1, 225, invert, fills, xform.transform(),
                                                           withBackground ? background : QImage(), 89, status);
              if (actual != composed)
                std::cerr << "tone case dpi=" << dpi << " background=" << withBackground << " invert=" << invert
                          << " offcut=" << offcutFlag << " formats=" << actual.format() << "," << composed.format()
                          << "\n";
              require(actual == composed,
                      "Tone recompose differs from full pipeline (background/inversion/offcut flag/DPI)");
              auto neutralConfig = config;
              auto nc = neutralConfig.colorParams();
              auto ncommon = nc.colorCommonOptions();
              auto np = ncommon.paperRestoration();
              np.tone = -2;
              np.whitePoint = 255;
              ncommon.setPaperRestoration(np);
              nc.setColorCommonOptions(ncommon);
              neutralConfig.setColorParams(nc);
              state->setParams(id, neutralConfig);
              actual = generator
                           .process(status, data, pictures, fills, model, config.depthPerception(), nullptr, nullptr,
                                    nullptr, id, state)
                           ->toImage();
              composed = output::composeGrayscaleTone(captured, -2, 255, invert, fills, xform.transform(),
                                                      withBackground ? background : QImage(), 89, status);
              require(actual == composed, "Retained neutral base failed reverse tone adjustment");
              require(output::sameGrayscaleToneContext(config, neutralConfig), "Only-tone context differs");
              auto warped = config;
              warped.setDewarpingOptions(output::DewarpingOptions(output::MANUAL, false));
              require(!output::grayscaleTonePreviewEligible(warped, fills), "Dewarp reuse eligibility widened");
              auto split = config;
              auto splitting = split.splittingOptions();
              splitting.setSplitOutput(true);
              split.setSplittingOptions(splitting);
              require(!output::grayscaleTonePreviewEligible(split, fills), "Split output entered tone fast path");
              auto textureProps = property;
              textureProps.locateOrCreate<output::FillColorProperty>()->setTextureSource(
                  QPolygonF(QRectF(1, 1, 30, 30)));
              ZoneSet textures;
              textures.add(Zone(SerializableSpline(QPolygonF(QRectF(50, 50, 20, 20))), textureProps));
              require(!output::grayscaleTonePreviewEligible(config, textures), "Texture zone entered tone fast path");
              // Immutable asynchronous delivery: newer requests win, preview equals export.
              if (dpi == 300 && withBackground && !invert && !offcutFlag) {
                output::GrayscaleTonePreview preview(captured, fills, xform.transform(), background, 89, false,
                                                     nullptr);
                QImage delivered;
                int count = 0, deliveredTone = 0;
                QObject::connect(&preview, &output::GrayscaleTonePreview::ready,
                                 [&](const QImage& full, const QImage&, const QImage&, int tone, int) {
                                   delivered = full;
                                   deliveredTone = tone;
                                   ++count;
                                 });
                preview.request(1, 255);
                preview.request(-1, 255);
                preview.request(2, 225);
                QElapsedTimer timer;
                timer.start();
                while (delivered.isNull() && timer.elapsed() < 5000) {
                  app.processEvents();
                  QThread::msleep(1);
                }
                require(count == 1 && deliveredTone == 2, "Superseded tone preview delivered");
                require(delivered
                            == output::composeGrayscaleTone(captured, 2, 225, false, fills, xform.transform(),
                                                            background, 89, status),
                        "Asynchronous tone pixels differ");
              }
            }
      cache.setAttribute("grayscaleToneRevision", 2);
      output::OutputImageParams toneRevision(cache);
      require(!newCache.matches(toneRevision), "Tone revision does not invalidate old output");
      require(toneRevision.matches(output::OutputImageParams(toneRevision.toXml(cacheDoc, "output-image"))),
              "Tone revision not serialized");
    }
    require(generate(image, true, output::COLOR_GRAYSCALE) == generate(image, false, output::COLOR_GRAYSCALE),
            "Color incorrectly runs saved restoration settings");
    auto settings = std::make_shared<output::Settings>();
    PageId uiPage(ImageId(QStringLiteral("ui-page.tif")));
    settings->setColorParams(uiPage, colors);
    output::OptionsWidget widget(settings, PageSelectionAccessor(nullptr));
    widget.preUpdateUI(uiPage);
    auto* enable = widget.findChild<QCheckBox*>("paperRestorationCB");
    auto* margin = widget.findChild<QComboBox*>("paperMarginCombo");
    auto* tolerance = widget.findChild<QDoubleSpinBox*>("paperToleranceSpin");
    require(enable && margin && tolerance, "Restoration controls missing");
    enable->click();  // Saved colors enabled above, first click turns it off.
    require(!settings->getParams(uiPage).colorParams().colorCommonOptions().paperRestoration().enabled,
            "UI did not disable");
    enable->click();
    margin->setCurrentIndex(2);
    tolerance->setValue(24);
    auto* tone = widget.findChild<QSpinBox*>("grayscaleTone");
    require(tone, "Tone control missing");
    widget.adjustGrayscaleTone(1);
    require(tone->value() == 3, "Darker increment failed");
    widget.adjustGrayscaleTone(-1);
    require(tone->value() == 2, "Lighter decrement failed");
    auto* whitePoint = widget.findChild<QSpinBox*>("grayscaleWhitePoint");
    require(whitePoint, "White point control missing");
    whitePoint->setValue(225);
    auto uiSaved = settings->getParams(uiPage).colorParams().colorCommonOptions().paperRestoration();
    require(uiSaved.whitePoint == 225, "White point not saved by sidebar");
    require(uiSaved.enabled && uiSaved.margins == 2 && uiSaved.tolerance == 24, "UI did not persist controls");
    auto* group = widget.findChild<CollapsibleGroupBox*>("paperRestorationGroup");
    require(group != nullptr, "Conversion section is not collapsible");
    widget.resize(340, 1200);
    widget.show();
    app.processEvents();
    group->setCollapsed(true);
    require(group->isCollapsed() && !enable->isVisibleTo(group), "Section did not close");
    group->setCollapsed(false);
    require(!group->isCollapsed() && enable->isVisibleTo(group), "Section did not reopen");
    require(settings->getParams(uiPage).colorParams().colorCommonOptions().paperRestoration() == uiSaved,
            "Collapsing changed page settings");
    const QString snapshot = qEnvironmentVariable("RESTORATION_UI_SNAPSHOT");
    if (!snapshot.isEmpty()) {
      widget.resize(440, 1700);
      widget.show();
      app.processEvents();
      widget.grab().save(snapshot);
    }
    const QString sectionSnapshot = qEnvironmentVariable("RESTORATION_SECTION_SNAPSHOT");
    if (!sectionSnapshot.isEmpty()) {
      widget.resize(340, 1200);
      widget.show();
      group->setCollapsed(false);
      app.processEvents();
      group->grab().save(sectionSnapshot);
    }
    auto bwOff = generate(image, false, output::BLACK_AND_WHITE), bwOn = generate(image, true, output::BLACK_AND_WHITE);
    require(bwOff == bwOn, "Restoration changed unsupported binary mode");
    auto dewarped = generate(image, true, output::PAPER_GRAYSCALE, true);
    require(dewarped.size() == on.size() && dewarped.format() == QImage::Format_Indexed8 && dewarped.allGray(),
            "Dewarped restoration failed");
    QTemporaryDir temp;
    require(temp.isValid(), "Cannot create test directory");
    const QString path = temp.filePath("restored.tif");
    require(TiffWriter::writeImage(path, on), "STA TIFF writer failed");
    TIFF* tif = openTiffFileForReading(path);
    require(tif != nullptr, "Cannot reopen TIFF");
    uint16_t bits = 0, samples = 0, photo = 0;
    TIFFGetFieldDefaulted(tif, TIFFTAG_BITSPERSAMPLE, &bits);
    TIFFGetFieldDefaulted(tif, TIFFTAG_SAMPLESPERPIXEL, &samples);
    TIFFGetFieldDefaulted(tif, TIFFTAG_PHOTOMETRIC, &photo);
    TIFFClose(tif);
    require(bits == 8 && samples == 1 && photo == PHOTOMETRIC_MINISBLACK, "STA TIFF encoding incorrect");
    if (argc == 3) {
      QFile source(QString::fromLocal8Bit(argv[1]));
      require(source.open(QIODevice::ReadOnly), "Cannot read fixture");
      auto fixture = TiffReader::readImage(source);
      require(!fixture.isNull(), "Fixture TIFF read failed");
      int white = qEnvironmentVariableIntValue("STA_TEST_WHITE_POINT");
      auto restored = generate(fixture, true, output::PAPER_GRAYSCALE, false, 0, white ? white : 255);
      require(TiffWriter::writeImage(QString::fromLocal8Bit(argv[2]), restored), "Fixture output failed");
    }
    std::cout << "Settings, old projects, cache comparison, output generation, disabled/binary paths and STA TIFF "
                 "encoding passed\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
