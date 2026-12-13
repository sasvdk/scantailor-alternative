#include <future>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QCryptographicHash>
#include "FillColorProperty.h"
#include "PsdReader.h"
#include "ImageMetadataLoader.h"
#include "ProjectWriter.h"
#include "ProjectReader.h"
#include "ProjectPages.h"
#include "ImageInfo.h"
#include <QBuffer>
#include <QColorSpace>
#include "Dpm.h"
#include "SerializableSpline.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include <tiffio.h>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QToolButton>
#include <iostream>
#include <stdexcept>
#include "ApplyColorsDialog.h"
#include "Filter.h"
#include "FilterData.h"
#include "ImageLoader.h"
#include "NullTaskStatus.h"
#include "OptionsWidget.h"
#include "OutputImageParams.h"
#include "PageSelectionProvider.h"
#include "PageSequence.h"
#include "PaperTextureWidget.h"
#include "Settings.h"
#include "TiffFileOpen.h"
#include "TiffWriter.h"
#include "filters/output/render/OutputGenerator.h"
#include "filters/output/restoration/PaperTexture.h"
using namespace output;
static void require(bool b, const char* why) {
  if (!b)
    throw std::runtime_error(why);
}
static QImage referenceBlend(const QImage& page, const QImage& background, int opacity) {
  auto bg = background.scaled(page.size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)
                .convertToFormat(QImage::Format_RGB32);
  auto ink = page.convertToFormat(QImage::Format_RGB32);
  QImage result(page.size(), QImage::Format_RGB32);
  int ox = (bg.width() - page.width()) / 2, oy = (bg.height() - page.height()) / 2, a = std::clamp(opacity, 0, 100);
  for (int y = 0; y < page.height(); ++y)
    for (int x = 0; x < page.width(); ++x) {
      auto p = ink.pixel(x, y), b = bg.pixel(x + ox, y + oy);
      auto top = qRed(p) + qGreen(p) + qBlue(p) < qRed(b) + qGreen(b) + qBlue(b) ? p : b;
      result.setPixel(
          x, y,
          qRgb((a * qRed(top) + (100 - a) * qRed(b) + 50) / 100, (a * qGreen(top) + (100 - a) * qGreen(b) + 50) / 100,
               (a * qBlue(top) + (100 - a) * qBlue(b) + 50) / 100));
    }
  result.setDotsPerMeterX(page.dotsPerMeterX());
  result.setDotsPerMeterY(page.dotsPerMeterY());
  return result;
}
static QImage generate(const QImage& input,
                       const std::shared_ptr<Settings>& settings,
                       const PageId& page,
                       bool dewarp = false,
                       bool blank = false,
                       const ZoneSet& repairZones = ZoneSet()) {
  FilterData data(input);
  ZoneSet pictures;
  ZoneSet fills = repairZones;
  dewarping::DistortionModel distortion;
  NullTaskStatus status;
  if (dewarp) {
    distortion.setTopCurve(dewarping::Curve(std::vector<QPointF>{{0, 0}, {double(input.width()), 0}}));
    distortion.setBottomCurve(dewarping::Curve(
        std::vector<QPointF>{{0, double(input.height())}, {double(input.width()), double(input.height())}}));
    settings->setDewarpingOptions(page, DewarpingOptions(MANUAL, false));
  }
  auto xform = data.xform();
  xform.postScaleToDpi(settings->getParams(page).outputDpi());
  OutputGenerator generator(xform, blank ? QPolygonF() : QPolygonF(QRectF(input.rect())));
  return generator
      .process(status, data, pictures, fills, distortion, DepthPerception(), nullptr, nullptr, nullptr, page, settings)
      ->toImage();
}
class TestSelection : public PageSelectionProvider {
 public:
  PageSequence pages;
  PageSequence allPages() const override { return pages; }
  std::set<PageId> selectedPages() const override { return pages.selectAll(); }
  std::vector<PageRange> selectedRanges() const override { return {}; }
};
static void psdFixture(const QString& path, bool rle) {
  QFile f(path);
  require(f.open(QIODevice::WriteOnly), "write PSD");
  QDataStream s(&f);
  s.setByteOrder(QDataStream::BigEndian);
  f.write("8BPS", 4);
  s << quint16(1);
  f.write(QByteArray(6, 0));
  s << quint16(3) << quint32(2) << quint32(3) << quint16(8) << quint16(3);
  s << quint32(0) << quint32(0) << quint32(0) << quint16(rle ? 1 : 0);
  if (rle)
    for (int i = 0; i < 6; ++i)
      s << quint16(2);
  for (int c = 0; c < 3; ++c)
    for (int y = 0; y < 2; ++y) {
      if (rle) {
        f.putChar(char(-2));
        f.putChar(char(200 + c * 10));
      } else
        f.write(QByteArray(3, char(200 + c * 10)));
    }
}
static QByteArray sourcePsd(const QImage& image, bool rle, bool gray, bool resolution = true, int channels = 3) {
  QByteArray bytes;
  QBuffer file(&bytes);
  require(file.open(QIODevice::WriteOnly), "PSD fixture buffer");
  QDataStream stream(&file);
  stream.setByteOrder(QDataStream::BigEndian);
  file.write("8BPS", 4);
  stream << quint16(1);
  file.write(QByteArray(6, 0));
  if (gray)
    channels = 1;
  stream << quint16(channels) << quint32(image.height()) << quint32(image.width()) << quint16(8)
         << quint16(gray ? 1 : 3);
  stream << quint32(0);
  QByteArray resources;
  QBuffer resourceBuffer(&resources);
  resourceBuffer.open(QIODevice::WriteOnly);
  QDataStream resource(&resourceBuffer);
  resource.setByteOrder(QDataStream::BigEndian);
  resourceBuffer.write("8BIM", 4);
  resource << quint16(1039) << quint8(3);
  resourceBuffer.write("ICC", 3);
  resource << quint32(3);
  resourceBuffer.write("raw", 3);
  resourceBuffer.putChar(0);  // Deliberately ignored colour profile.
  if (resolution) {
    resourceBuffer.write("8BIM", 4);
    resource << quint16(1005) << quint8(0) << quint8(0) << quint32(16) << quint32(300 * 65536) << quint16(2)
             << quint16(2) << quint32(600 * 65536) << quint16(1) << quint16(2);
  }
  stream << quint32(resources.size());
  file.write(resources);
  stream << quint32(6);
  file.write("layers", 6);  // Layer payload is skipped.
  stream << quint16(rle ? 1 : 0);
  if (rle)
    for (int c = 0; c < channels; ++c)
      for (int y = 0; y < image.height(); ++y)
        stream << quint16(image.width() + 1);
  for (int c = 0; c < channels; ++c)
    for (int y = 0; y < image.height(); ++y) {
      if (rle)
        file.putChar(char(image.width() - 1));
      for (int x = 0; x < image.width(); ++x) {
        auto pixel = image.pixel(x, y);
        const int value = gray     ? qGray(pixel)
                          : c == 0 ? qRed(pixel)
                          : c == 1 ? qGreen(pixel)
                          : c == 2 ? qBlue(pixel)
                                   : 0;
        file.putChar(char(value));
      }
    }
  return bytes;
}
static void checkPsdSources(const QTemporaryDir& tmp) {
  QImage image(64, 96, QImage::Format_RGB32);
  for (int y = 0; y < image.height(); ++y)
    for (int x = 0; x < image.width(); ++x)
      image.setPixel(x, y, qRgb((3 * x + 7 * y) % 256, (5 * x + 11 * y) % 256, (17 * x + 19 * y) % 256));
  auto write = [](const QString& path, const QByteArray& bytes) {
    QFile file(path);
    require(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), "Cannot save PSD fixture");
  };
  for (bool rle : {false, true})
    for (bool gray : {false, true}) {
      const auto bytes = sourcePsd(image, rle, gray);
      const auto path = tmp.filePath(QString("source-%1-%2.PSD").arg(rle).arg(gray));
      write(path, bytes);
      std::vector<ImageMetadata> metadata;
      require(ImageMetadataLoader::load(path, [&](const ImageMetadata& info) { metadata.push_back(info); })
                      == ImageMetadataLoader::LOADED
                  && metadata.size() == 1,
              "Source PSD not recognized by project metadata import");
      require(metadata[0].size() == image.size() && metadata[0].dpi() == Dpi(300, 600),
              "PSD dimensions or fixed-point DPI incorrect");
      QBuffer buffer;
      buffer.setData(bytes);
      buffer.open(QIODevice::ReadOnly);
      PsdReader::readMetadata(buffer);
      require(buffer.pos() < 200, "PSD metadata import decoded pixel data");
      auto decoded = ImageLoader::load(path);
      require(decoded.size() == image.size() && Dpi(Dpm(decoded)) == Dpi(300, 600),
              "PSD pixel loader lost dimensions or DPI");
      for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
          const auto pixel = image.pixelColor(x, y);
          require(decoded.pixelColor(x, y)
                      == (gray ? QColor(qGray(pixel.rgb()), qGray(pixel.rgb()), qGray(pixel.rgb())) : pixel),
                  "Source PSD raw/RLE planes differ from reference");
        }
      require(!decoded.hasAlphaChannel() && !decoded.colorSpace().isValid(),
              "Basic PSD source unexpectedly interprets transparency/profile");
      require(loadPaperTexture(path) == decoded, "Source and background PSD readers differ");
      require(ImageLoader::load(path, 1).isNull(), "PSD exposed layer/channel as another page");
      const auto tif = tmp.filePath("psd-reference.tif");
      require(TiffWriter::writeImage(tif, decoded), "PSD reference TIFF write failed");
      ImageLoader::invalidate(tif);
      auto reference = ImageLoader::load(tif);
      auto settings = std::make_shared<Settings>();
      PageId page{ImageId(path)};
      Params params;
      params.setOutputDpi(Dpi(300, 300));
      params.setBlackOnWhite(true);
      auto color = params.colorParams();
      color.setColorMode(COLOR_GRAYSCALE);
      auto common = color.colorCommonOptions();
      common.setNormalizeIllumination(false);
      common.setFillOffcut(false);
      common.setFillMargins(false);
      color.setColorCommonOptions(common);
      params.setColorParams(color);
      settings->setParams(page, params);
      require(generate(decoded, settings, page) == generate(reference, settings, page),
              "PSD processing differs from equivalent TIFF");
    }
  auto noResolution = sourcePsd(image, false, false, false);
  QBuffer buffer;
  buffer.setData(noResolution);
  buffer.open(QIODevice::ReadOnly);
  require(PsdReader::readMetadata(buffer).dpi().isNull(), "PSD without DPI invented a resolution");
  auto alpha = sourcePsd(image, true, false, true, 4);
  QBuffer alphaBuffer(&alpha);
  alphaBuffer.open(QIODevice::ReadOnly);
  auto opaque = PsdReader::readImage(alphaBuffer);
  require(!opaque.hasAlphaChannel() && opaque.pixelColor(23, 45) == image.pixelColor(23, 45),
          "Basic PSD source did not ignore extra alpha channel");
  const auto valid = sourcePsd(image, true, false);
  std::vector<QByteArray> invalid;
  auto changed = valid;
  changed[5] = 2;
  invalid.push_back(changed);  // PSB is outside basic PSD support.
  changed = valid;
  changed[23] = 16;
  invalid.push_back(changed);
  changed = valid;
  changed[25] = 4;
  invalid.push_back(changed);
  changed = valid;
  changed[18] = char(127);
  invalid.push_back(changed);
  invalid.push_back(valid.left(15));
  invalid.push_back(valid.left(valid.size() - 3));
  for (auto bytes : invalid) {
    QBuffer broken(&bytes);
    broken.open(QIODevice::ReadOnly);
    bool rejected = false;
    try {
      PsdReader::readImage(broken);
    } catch (const std::runtime_error&) {
      rejected = true;
    }
    require(rejected, "Damaged or unsupported source PSD accepted");
    broken.seek(0);
    require(ImageLoader::load(broken, 0).isNull(), "Malformed PSD escaped the normal image-loader failure path");
  }
  changed = valid;
  QBuffer location(&changed);
  location.open(QIODevice::ReadOnly);
  PsdReader::readMetadata(location);
  changed[int(location.pos()) - 1] = 2;
  QBuffer unsupported(&changed);
  unsupported.open(QIODevice::ReadOnly);
  bool rejected = false;
  try {
    PsdReader::readMetadata(unsupported);
  } catch (const std::runtime_error&) {
    rejected = true;
  }
  require(rejected, "ZIP PSD silently accepted by raw/RLE reader");
  // Mixed source formats survive ordinary project save/reopen together.
  const auto jpg = tmp.filePath("source.jpg");
  require(image.save(jpg), "JPEG fixture save failed");
  std::vector<ImageInfo> sources;
  for (const auto& path : {tmp.filePath("source-0-0.PSD"), tmp.filePath("psd-reference.tif"), jpg}) {
    ImageMetadata metadata;
    require(ImageMetadataLoader::load(path, [&](const ImageMetadata& value) { metadata = value; })
                == ImageMetadataLoader::LOADED,
            "Mixed-format source metadata failed");
    sources.emplace_back(ImageId(path), metadata, 1, false, false);
  }
  auto pages = std::make_shared<ProjectPages>(sources, Qt::LeftToRight);
  OutputFileNameGenerator names(std::make_shared<FileNameDisambiguator>(), tmp.path(), Qt::LeftToRight);
  ProjectWriter writer(pages, SelectedPage(), names);
  const auto project = tmp.filePath("mixed-psd.ScanTailor");
  require(writer.write(project, {}), "Mixed PSD project save failed");
  QFile file(project);
  require(file.open(QIODevice::ReadOnly), "Cannot reopen PSD project");
  QDomDocument document;
  require(bool(document.setContent(&file)), "PSD project XML invalid");
  ProjectReader reader(document, project);
  require(reader.success() && reader.pages()->numImages() == 3, "PSD project did not retain mixed source files");
  for (const auto& page : reader.pages()->toPageSequence(PAGE_VIEW))
    require(!ImageLoader::load(page.imageId()).isNull(), "Reopened mixed project cannot load source image");
  for (const auto& path : qEnvironmentVariable("STA_PSD_IMPORT_REAL").split('|', Qt::SkipEmptyParts)) {
    ImageMetadata metadata;
    require(ImageMetadataLoader::load(path, [&](const ImageMetadata& value) { metadata = value; })
                == ImageMetadataLoader::LOADED,
            "Real PSD project metadata import failed");
    auto decoded = ImageLoader::load(path);
    require(decoded.size() == metadata.size() && !decoded.hasAlphaChannel() && decoded == loadPaperTexture(path),
            "Real PSD source/background composite differs");
    std::cout << "Real PSD source: " << metadata.size().width() << "x" << metadata.size().height() << " DPI "
              << metadata.dpi().horizontal() << "x" << metadata.dpi().vertical() << " passed\n";
  }
  std::cout << "PSD source metadata/DPI, RGB/grayscale raw/RLE pixels, skipped resources/layers/alpha, TIFF-equivalent "
               "output and unsupported/damaged rejection passed\n";
}
int main(int argc, char** argv) {
  QApplication app(argc, argv);
  int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
  if (font >= 0)
    app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(), 9));
  try {
    if (!qEnvironmentVariable("STA_BACKGROUND_BENCHMARK").isEmpty()) {
      QImage paper(1800, 2500, QImage::Format_RGB32);
      for (int y = 0; y < paper.height(); ++y)
        for (int x = 0; x < paper.width(); ++x)
          paper.setPixel(x, y,
                         qRgb(220 + (x * 17 + y * 13) % 25, 200 + (x * 7 + y * 11) % 25, 170 + (x * 3 + y * 5) % 25));
      QImage scan(2400, 3400, QImage::Format_Grayscale8);
      scan.fill(255);
      for (int y = 80; y < 3300; y += 32)
        for (int x = 100; x < 2300; ++x)
          scan.scanLine(y)[x] = uchar(x % 210);
      QJsonObject report;
      for (auto format : {QImage::Format_Grayscale8, QImage::Format_RGB32}) {
        auto page = scan.convertToFormat(format);
        QElapsedTimer timer;
        timer.start();
        auto first = blendPaperTexture(page, paper, 89);
        const QString label = format == QImage::Format_Grayscale8 ? "gray" : "rgb";
        report[label + "_cold_ms"] = timer.nsecsElapsed() / 1e6;
        std::vector<double> times;
        for (int i = 0; i < 7; ++i) {
          timer.restart();
          auto result = blendPaperTexture(page, paper, 89);
          times.push_back(timer.nsecsElapsed() / 1e6);
          require(result == first, "Repeated blending changed pixels");
        }
        std::sort(times.begin(), times.end());
        report[label + "_warm_median_ms"] = times[3];
        report[label + "_sha256"] = QString::fromLatin1(
            QCryptographicHash::hash(
                QByteArray::fromRawData(reinterpret_cast<const char*>(first.constBits()), int(first.sizeInBytes())),
                QCryptographicHash::Sha256)
                .toHex());
      }
      report["width"] = 2400;
      report["height"] = 3400;
      report["scope"]
          = "Native background blend only; same-size pages with a reused background; excludes restoration, TIFF I/O, "
            "and full navigation.";
      QFile file(qEnvironmentVariable("STA_BACKGROUND_BENCHMARK"));
      require(file.open(QIODevice::WriteOnly), "Benchmark output failed");
      file.write(QJsonDocument(report).toJson());
      std::cout << QJsonDocument(report).toJson().constData();
      return 0;
    }
    QTemporaryDir tmp;
    require(tmp.isValid(), "temp");
    checkPsdSources(tmp);
    QCoreApplication::setOrganizationName("STA-Test");
    QCoreApplication::setApplicationName("paper-texture-checks");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, tmp.path());
    for (bool rle : {false, true}) {
      QString file = tmp.filePath(rle ? "rle.psd" : "raw.psd");
      psdFixture(file, rle);
      auto img = loadPaperTexture(file);
      require(img.size() == QSize(3, 2) && img.pixelColor(2, 1) == QColor(200, 210, 220), "PSD planes / RLE incorrect");
    }
    QFile bad(tmp.filePath("bad.psd"));
    bad.open(QIODevice::WriteOnly);
    bad.write("8BPS");
    bad.close();
    bool rejected = false;
    try {
      loadPaperTexture(bad.fileName());
    } catch (const std::runtime_error&) {
      rejected = true;
    }
    require(rejected, "Damaged PSD accepted");
    QImage pattern(31, 47, QImage::Format_RGB32), donor(19, 13, QImage::Format_RGB32);
    for (int y = 0; y < pattern.height(); ++y)
      for (int x = 0; x < pattern.width(); ++x)
        pattern.setPixel(x, y, qRgb((x * 37 + y * 17) % 256, (x * 11 + y * 7) % 256, (x * 3 + y * 23) % 256));
    for (int y = 0; y < donor.height(); ++y)
      for (int x = 0; x < donor.width(); ++x)
        donor.setPixel(x, y, qRgb((x * 13 + y * 3) % 256, (x * 5 + y * 41) % 256, (x * 17 + y * 7) % 256));
    for (auto format : {QImage::Format_RGB32, QImage::Format_Grayscale8, QImage::Format_Indexed8}) {
      auto input = pattern.convertToFormat(format);
      input.setDotsPerMeterX(23622);
      input.setDotsPerMeterY(11811);
      for (int opacity : {0, 1, 50, 89, 100}) {
        require(blendPaperTexture(input, donor, opacity) == referenceBlend(input, donor, opacity),
                "Optimized blend changed pixels or DPI");
        auto changed = donor;
        changed.setPixel(3, 4, qRgb(255, 0, 0));
        require(blendPaperTexture(input, changed, opacity) == referenceBlend(input, changed, opacity),
                "Changed background reused stale resize");
      }
    }
    std::vector<std::future<QImage>> concurrent;
    for (int i = 0; i < 8; ++i)
      concurrent.push_back(std::async(std::launch::async, [pattern, donor, i] {
        return blendPaperTexture(pattern.scaled(50 + i, 70 + i), donor, 89);
      }));
    for (int i = 0; i < 8; ++i)
      require(concurrent[i].get() == referenceBlend(pattern.scaled(50 + i, 70 + i), donor, 89),
              "Concurrent resize cache changed output");
    QImage bg(17, 11, QImage::Format_RGB32);
    bg.fill(QColor(230, 210, 180));
    QImage page(80, 120, QImage::Format_Grayscale8);
    page.fill(255);
    page.setDotsPerMeterX(11811);
    page.setDotsPerMeterY(11811);
    page.scanLine(60)[40] = 0;
    auto out = blendPaperTexture(page, bg, 89);
    require(out.pixelColor(0, 0) == QColor(230, 210, 180) && out.pixelColor(79, 119) == QColor(230, 210, 180),
            "Background does not cover corners");
    require(out.pixelColor(40, 60) == QColor(25, 23, 20), "89 percent blend incorrect");
    for (auto size : {QSize(43, 19), QSize(11, 77), QSize(200, 300)}) {
      QImage white(size, QImage::Format_Grayscale8);
      white.fill(255);
      auto full = blendPaperTexture(white, bg, 89);
      require(full.size() == size && full.pixelColor(size.width() - 1, size.height() - 1) == QColor(230, 210, 180),
              "Cover scaling failed");
    }
    QString odd = tmp.filePath("odd.png"), even = tmp.filePath("even.png");
    require(bg.save(odd), "save odd");
    bg.fill(QColor(210, 230, 190));
    require(bg.save(even), "save even");
    auto settings = std::make_shared<Settings>();
    PageId a(ImageId("a.tif")), b(ImageId("b.tif")), c(ImageId("c.tif"));
    PageSequence pages;
    for (auto id : {a, b, c})
      pages.append(PageInfo(id, ImageMetadata(), 1, false, false));
    settings->setProjectPages(pages);
    Params p;
    p.setBlackOnWhite(true);
    p.setOutputDpi(Dpi(300, 300));
    ColorParams color;
    color.setColorMode(PAPER_GRAYSCALE);
    auto common = color.colorCommonOptions();
    common.setFillMargins(false);
    common.setFillOffcut(false);
    PaperRestorationOptions restore;
    restore.enabled = true;
    common.setPaperRestoration(restore);
    PaperTextureOptions t;
    t.enabled = true;
    t.twoBackgrounds = true;
    t.first = odd;
    t.second = even;
    common.setPaperTexture(t);
    color.setColorCommonOptions(common);
    p.setColorParams(color);
    for (auto id : {a, b, c})
      settings->setParams(id, p);
    require(settings->texturePath(a) == odd && settings->texturePath(b) == even && settings->texturePath(c) == odd,
            "Project parity wrong");
    QDomDocument doc;
    require(ColorCommonOptions(common.toXml(doc, "common")) == common, "Texture XML round trip failed");
    auto xml = common.toXml(doc, "common");
    xml.removeChild(xml.namedItem("paper-texture"));
    require(!ColorCommonOptions(xml).paperTexture().enabled, "Old project texture enabled");
    auto first = generate(page, settings, a);
    auto second = generate(page, settings, b);
    PropertySet repairProperties;
    repairProperties.locateOrCreate<FillColorProperty>()->setColor(Qt::white);
    ZoneSet repairs;
    repairs.add(Zone(SerializableSpline(QPolygonF(QRectF(30, 30, 90, 100))), repairProperties));
    for (bool warped : {false, true}) {
      auto repaired = generate(page, settings, a, warped, false, repairs);
      require(repaired.pixelColor(60, 60) == QColor(230, 210, 180),
              "White repair covers background instead of removing debris first");
    }
    settings->setDewarpingOptions(a, DewarpingOptions());

    require(first.format() == QImage::Format_RGB32 && first.pixelColor(0, 0) != second.pixelColor(0, 0),
            "Generator ignores background parity");
    for (int dpi : {150, 600}) {
      settings->setDpi(b, Dpi(dpi, dpi));
      auto scaled = generate(page, settings, b);
      require(std::abs(scaled.width() - page.width() * dpi / 300) <= 1
                  && std::abs(scaled.height() - page.height() * dpi / 300) <= 1,
              "Output DPI geometry incorrect");
      require(scaled.pixelColor(0, 0) == QColor(210, 230, 190)
                  && scaled.pixelColor(scaled.width() - 1, scaled.height() - 1) == QColor(210, 230, 190),
              "DPI left uncovered background");
    }
    settings->setDpi(b, Dpi(300, 300));
    auto dewarped = generate(page, settings, a, true);
    require(dewarped.format() == QImage::Format_RGB32 && dewarped.size() == first.size(), "Dewarped texture failed");
    require(generate(page, settings, b, false, true).format() == QImage::Format_RGB32, "Blank page texture failed");
    t.skip = true;
    common.setPaperTexture(t);
    color.setColorCommonOptions(common);
    settings->setColorParams(a, color);
    auto skipped = generate(page, settings, a);
    require(skipped.allGray() && skipped.depth() == 8 && settings->texturePath(a).isEmpty(),
            "Excluded page lost grayscale conversion");
    PageSequence reordered;
    for (auto id : {b, a, c})
      reordered.append(PageInfo(id, ImageMetadata(), 1, false, false));
    settings->setProjectPages(reordered);
    require(settings->texturePath(b) == odd, "Parity not refreshed after reorder");
    auto snapshot = [&] {
      return OutputImageParams(page.size(), page.rect(), ImageTransformation(QRectF(page.rect()), Dpi(300, 300)),
                               Dpi(300, 300), color, SplittingOptions(), DewarpingOptions(),
                               dewarping::DistortionModel(), DepthPerception(), 0, PictureShapeOptions(),
                               OutputProcessingParams(), true);
    };
    auto stored = snapshot(), fresh = snapshot();
    stored.setTextureSignature(paperTextureSignature(odd));
    fresh.setTextureSignature(paperTextureSignature(even));
    require(!stored.matches(fresh), "Cache ignores selected background");
    auto storedXml = stored.toXml(doc, "image");
    require(stored.matches(OutputImageParams(storedXml)), "Cache stamp XML lost");
    QString sig = paperTextureSignature(odd);
    QFile append(odd);
    append.open(QIODevice::Append);
    append.write("x");
    append.close();
    require(sig != paperTextureSignature(odd), "Source change not detected");
    {
      Settings migration;
      Params firstPage, secondPage;
      auto firstColor = firstPage.colorParams();
      auto fc = firstColor.colorCommonOptions();
      PaperTextureOptions firstSet;
      firstSet.first = odd;
      firstSet.second = even;
      firstSet.twoBackgrounds = true;
      firstSet.enabled = true;
      firstSet.skip = true;
      firstSet.opacity = 64;
      fc.setPaperTexture(firstSet);
      firstColor.setColorCommonOptions(fc);
      firstPage.setColorParams(firstColor);
      auto secondColor = firstColor;
      auto sc = fc;
      auto other = firstSet;
      other.first = even;
      other.skip = false;
      other.opacity = 92;
      sc.setPaperTexture(other);
      secondColor.setColorCommonOptions(sc);
      secondPage.setColorParams(secondColor);
      migration.setParams(b, secondPage);
      migration.setParams(a, firstPage);
      migration.migrateProjectBackgrounds(pages);
      require(migration.projectBackgrounds().first == odd, "Migration chose insertion order instead of project order");
      auto migrated = migration.getParams(a).colorParams().colorCommonOptions().paperTexture();
      require(!migrated.enabled && !migrated.skip && migrated.opacity == 64,
              "Migration lost old exclusion or page opacity");
      require(migration.getParams(b).colorParams().colorCommonOptions().paperTexture().first == odd
                  && migration.getParams(c).colorParams().colorCommonOptions().paperTexture().second == even,
              "Shared background missing on other or uninitialized pages");
      auto xml = migration.projectBackgrounds().toXml(doc);
      Settings reopened;
      reopened.setProjectBackgrounds(PaperTextureOptions(xml));
      reopened.setParams(c, Params());
      require(reopened.getParams(c).colorParams().colorCommonOptions().paperTexture().first == odd,
              "Disabled-page save/reload lost project background");
      migration.clear();
      require(migration.projectBackgrounds().first.isEmpty(), "Backgrounds leaked into next project");
    }
    {  // Exercise the actual filter XML boundary, including migration and all pages disabled.
      std::vector<ImageInfo> images;
      for (auto name : {"saved-a.tif", "saved-b.tif", "saved-c.tif"})
        images.emplace_back(ImageId(tmp.filePath(name)), ImageMetadata(QSize(100, 150), Dpi(300, 300)), 1, false,
                            false);
      auto project = std::make_shared<ProjectPages>(images, Qt::LeftToRight);
      auto sequence = project->toPageSequence(PAGE_VIEW);
      OutputFileNameGenerator names(std::make_shared<FileNameDisambiguator>(), tmp.path(), Qt::LeftToRight);
      ProjectWriter writer(project, SelectedPage(), names);
      const auto path = tmp.filePath("background-project.ScanTailor");
      require(writer.write(path, {}), "Write project fixture");
      QFile file(path);
      require(file.open(QIODevice::ReadOnly), "Read project fixture");
      QDomDocument fixture;
      require(bool(fixture.setContent(&file)), "Parse project fixture");
      file.close();
      ProjectReader reader(fixture, path);
      require(reader.success(), "Project fixture reader failed");
      auto filters = fixture.createElement("filters");
      auto output = fixture.createElement("output");
      filters.appendChild(output);
      writer.enumPages([&](const PageId&, int id) {
        auto el = fixture.createElement("page");
        el.setAttribute("id", id);
        el.appendChild(p.toXml(fixture, "params"));
        output.appendChild(el);
      });
      auto provider = std::make_shared<TestSelection>();
      provider->pages = sequence;
      Filter original{PageSelectionAccessor(provider)};
      original.loadSettings(reader, filters);
      auto* options = original.optionsWidget();
      auto* background = options->findChild<PaperTextureWidget*>();
      writer.enumPages([&](const PageId& id, int) {
        options->preUpdateUI(id);
        require(background->options().first == odd, "Legacy project migration lost background");
        auto disabled = background->options();
        disabled.enabled = false;
        background->setOptions(disabled);
        background->changed();
      });
      QDomDocument saved;
      auto savedFilters = saved.createElement("filters");
      auto savedOutput = original.saveSettings(writer, saved);
      savedFilters.appendChild(savedOutput);
      require(savedOutput.firstChildElement("project-backgrounds").attribute("first") == odd,
              "Project-level background not serialized");
      // Dedicated project record must override stale per-page copies, even on disabled pages.
      auto changed = PaperTextureOptions(savedOutput.firstChildElement("project-backgrounds"));
      changed.first = even;
      auto projectEl = changed.toXml(saved);
      projectEl.setTagName("project-backgrounds");
      savedOutput.replaceChild(projectEl, savedOutput.firstChildElement("project-backgrounds"));
      Filter reopened{PageSelectionAccessor(provider)};
      reopened.loadSettings(reader, savedFilters);
      writer.enumPages([&](const PageId& id, int) {
        reopened.optionsWidget()->preUpdateUI(id);
        auto* background = reopened.optionsWidget()->findChild<PaperTextureWidget*>();
        require(!background->options().enabled && background->options().first == even,
                "Reload did not preserve shared images with all pages disabled");
      });
    }
    PaperTextureWidget widget(nullptr, false);
    t.skip = false;
    widget.setOptions(t);
    require(widget.options() == t, "UI texture roundtrip");
    require(!widget.findChild<QCheckBox*>("paperTextureSkip"), "Redundant Skip checkbox remains");
    auto selection = std::make_shared<TestSelection>();
    selection->pages = pages;
    OptionsWidget panel(settings, PageSelectionAccessor(selection));
    panel.preUpdateUI(a);
    auto* editor = panel.findChild<PaperTextureWidget*>();
    require(editor != nullptr, "Output texture editor absent");
    auto desired = editor->options();
    desired.enabled = true;
    desired.skip = false;
    desired.first = even;
    editor->setOptions(desired);
    editor->changed();
    require(settings->getParams(c).colorParams().colorCommonOptions().paperTexture().first == even,
            "Project background did not update before Apply");
    // A disabled page sees the shared images, but enabling it does not require an Apply operation.
    auto inactive = settings->getParams(c).colorParams();
    auto inactiveCommon = inactive.colorCommonOptions();
    auto inactiveTexture = inactiveCommon.paperTexture();
    inactiveTexture.enabled = false;
    inactiveTexture.opacity = 55;
    inactiveCommon.setPaperTexture(inactiveTexture);
    inactive.setColorCommonOptions(inactiveCommon);
    settings->setColorParams(c, inactive);
    panel.preUpdateUI(c);
    require(editor->options().first == even && !editor->options().enabled, "Disabled page lost shared background");
    require(!editor->findChild<QComboBox*>("paperTextureMode")->isEnabled(),
            "Disabled page background controls enabled");
    editor->findChild<QCheckBox*>("paperTextureEnabled")->click();
    desired = editor->options();
    desired.first = odd;
    desired.second = even;
    desired.opacity = 72;
    editor->setOptions(desired);
    editor->changed();
    require(settings->getParams(a).colorParams().colorCommonOptions().paperTexture().first == odd,
            "Editing enabled page failed to update project background");
    require(settings->getParams(a).colorParams().colorCommonOptions().paperTexture().opacity != 72,
            "Project edit changed other page opacity");
    editor->applyRequested();
    auto* apply = panel.findChild<ApplyColorsDialog*>();
    require(apply, "Background apply dialog absent");
    apply->accepted(std::set<PageId>{a, b});
    delete apply;
    require(settings->getParams(b).colorParams().colorCommonOptions().paperTexture().enabled
                && !settings->getParams(b).colorParams().colorCommonOptions().paperTexture().skip
                && settings->getParams(b).colorParams().colorCommonOptions().paperTexture().opacity == 72,
            "Background Apply failed to copy page settings");
    panel.preUpdateUI(a);
    auto target = settings->getParams(b).colorParams();
    auto targetCommon = target.colorCommonOptions();
    PaperRestorationOptions different;
    different.enabled = false;
    different.tolerance = 5;
    targetCommon.setPaperRestoration(different);
    target.setColorMode(BLACK_AND_WHITE);
    target.setColorCommonOptions(targetCommon);
    settings->setColorParams(b, target);
    auto before = settings->getParams(b).colorParams().colorCommonOptions().paperTexture();
    auto* applyConversion = panel.findChild<QPushButton*>("applyPaperConversionButton");
    require(applyConversion != nullptr, "Dedicated conversion Apply button absent");
    applyConversion->click();
    apply = panel.findChild<ApplyColorsDialog*>();
    require(apply != nullptr, "Conversion Apply dialog absent");
    apply->accepted(std::set<PageId>{b, c});
    delete apply;
    require(settings->getParams(b).colorParams().colorMode() == BLACK_AND_WHITE,
            "Conversion Apply changed destination mode");
    require(settings->getParams(b).colorParams().colorCommonOptions().paperTexture() == before,
            "Conversion Apply changed background/exclusion");
    require(settings->getParams(b).colorParams().colorCommonOptions().paperRestoration()
                == settings->getParams(a).colorParams().colorCommonOptions().paperRestoration(),
            "Conversion Apply did not copy conversion");
    panel.resize(340, 1700);
    panel.show();
    app.processEvents();
    editor->setCollapsed(false);
    auto* cleanup = panel.findChild<QWidget*>("paperRestorationGroup");
    require(editor->parentWidget()->parentWidget() == cleanup->parentWidget()->parentWidget(),
            "Background still nested inside cleanup");
    auto* convert = panel.findChild<QCheckBox*>("paperRestorationCB");
    convert->click();
    require(!editor->findChild<QCheckBox*>("paperTextureEnabled")->isEnabled(),
            "Background enabled without conversion");
    require(settings->texturePath(a).isEmpty(), "Inactive conversion still selects background");
    convert->click();
    require(editor->findChild<QCheckBox*>("paperTextureEnabled")->isEnabled(), "Background not re-enabled");
    auto* filling = panel.findChild<CollapsibleGroupBox*>("fillingOptions");
    filling->setCollapsed(true);
    panel.hide();
    panel.show();
    app.processEvents();
    auto* fillToggle = filling->parentWidget()->findChild<QToolButton*>("collapseButton");
    require(fillToggle && fillToggle->isVisibleTo(&panel), "Filling toggle missing");
    fillToggle->click();
    require(!filling->isCollapsed(), "Filling cannot reopen");
    auto saved = editor->options();
    auto* enabled = editor->findChild<QCheckBox*>("paperTextureEnabled");
    editor->setCollapsed(true);
    require(!enabled->isVisibleTo(editor), "Texture section did not collapse");
    editor->setCollapsed(false);
    require(enabled->isVisibleTo(editor) && editor->options() == saved, "Texture expansion lost options");
    auto* modes = panel.findChild<QComboBox*>("colorModeSelector");
    require(modes && modes->count() == 4, "Separate output mode missing");
    require(modes->itemText(modes->findData(COLOR_GRAYSCALE)) == "Color", "Original mode not renamed");
    auto* operations = panel.findChild<QWidget*>("colorOperationsOptions");
    require(operations->parentWidget()->isHidden(), "Grayscale exposes Color operations");
    for (ColorMode other : {BLACK_AND_WHITE, COLOR_GRAYSCALE, MIXED}) {
      editor->setCollapsed(true);
      modes->setCurrentIndex(modes->findData(other));
      app.processEvents();
      require(editor->isVisibleTo(&panel) == false, "Original Color/BW/Mixed expose restoration section");
      modes->setCurrentIndex(modes->findData(PAPER_GRAYSCALE));
      app.processEvents();
      auto* toggle = editor->parentWidget()->findChild<QToolButton*>("collapseButton");
      require(toggle && toggle->isVisibleTo(&panel) && toggle->isEnabled(),
              "Background expansion toggle lost on mode switch");
      toggle->click();
      app.processEvents();
      require(!editor->isCollapsed() && enabled->isVisibleTo(&panel), "Background cannot expand after mode switch");
      require(editor->options() == saved, "Mode switch changed background configuration");
    }
    modes->setCurrentIndex(modes->findData(COLOR_GRAYSCALE));
    app.processEvents();
    require(!operations->parentWidget()->isHidden(), "Color lost original Color operations");
    modes->setCurrentIndex(modes->findData(PAPER_GRAYSCALE));
    app.processEvents();
    if (!qEnvironmentVariable("STA_MODES_SNAPSHOT").isEmpty())
      panel.grab().save(qEnvironmentVariable("STA_MODES_SNAPSHOT"));
    if (!qEnvironmentVariable("STA_TEXTURE_UI").isEmpty()) {
      panel.resize(340, 1700);
      panel.show();
      app.processEvents();
      auto* group = panel.findChild<QWidget*>("paperRestorationGroup");
      group->grab().save(qEnvironmentVariable("STA_TEXTURE_UI"));
    }
    QString tif = tmp.filePath("textured.tif");
    require(TiffWriter::writeImage(tif, first), "TIFF write");
    TIFF* f = openTiffFileForReading(tif);
    require(f != nullptr, "TIFF reopen");
    uint16_t bits, samples, photo;
    TIFFGetFieldDefaulted(f, TIFFTAG_BITSPERSAMPLE, &bits);
    TIFFGetFieldDefaulted(f, TIFFTAG_SAMPLESPERPIXEL, &samples);
    TIFFGetFieldDefaulted(f, TIFFTAG_PHOTOMETRIC, &photo);
    TIFFClose(f);
    require(bits == 8 && samples == 3 && photo == PHOTOMETRIC_RGB, "Textured TIFF is not 24-bit RGB");
    if (argc == 5 || argc == 6) {
      auto input = ImageLoader::load(QString::fromLocal8Bit(argv[1]));
      auto texture = loadPaperTexture(QString::fromLocal8Bit(argv[2]));
      require(!input.isNull(), "Reference read failed");
      QImage result;
      if (argc == 6) {
        t.enabled = true;
        t.skip = false;
        t.twoBackgrounds = false;
        t.first = QString::fromLocal8Bit(argv[2]);
        common.setPaperTexture(t);
        color.setColorCommonOptions(common);
        settings->setColorParams(a, color);
        settings->setProjectBackgrounds(t);
        settings->setDewarpingOptions(a, DewarpingOptions());
        result = generate(input, settings, a);
      } else
        result = blendPaperTexture(input, texture, 89);
      require(TiffWriter::writeImage(QString::fromLocal8Bit(argv[3]), result), "Reference result write");
      require(texture.scaled(600, 800, Qt::KeepAspectRatio).save(QString::fromLocal8Bit(argv[4])), "Preview write");
    }
    std::cout << "PSD raw/RLE, damaged files, blend, cover scaling, parity/reorder, XML, exclusions, actual generator, "
                 "blank/dewarped pages and RGB24 TIFF passed\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
