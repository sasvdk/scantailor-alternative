// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "PdfImport.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QRegularExpression>
#include <QtPdf/QPdfDocument>
#include <QtPdf/QPdfDocumentRenderOptions>
#include <algorithm>
#include <cmath>

#include "Grayscale.h"
#include "TiffWriter.h"

namespace pdf_import {
namespace {

QString loadError(QPdfDocument::Error error) {
  switch (error) {
    case QPdfDocument::Error::None:
      return {};
    case QPdfDocument::Error::FileNotFound:
      return QObject::tr("The PDF file was not found.");
    case QPdfDocument::Error::InvalidFileFormat:
      return QObject::tr("This file is not a PDF STA can read.");
    case QPdfDocument::Error::IncorrectPassword:
      return QObject::tr("The PDF is protected with a password.");
    case QPdfDocument::Error::UnsupportedSecurityScheme:
      return QObject::tr("The PDF uses a protection STA can't open.");
    case QPdfDocument::Error::DataNotYetAvailable:
    case QPdfDocument::Error::Unknown:
    default:
      return QObject::tr("The PDF could not be read.");
  }
}

QString pageTooLargeMessage(int page) {
  return QObject::tr("Page %1 is too large to draw at this resolution. Choose a lower resolution.").arg(page + 1);
}

// Pure black and white, neutral grey, or colour.
enum class Kind { Bitonal, Gray, Color };

Kind kindOf(const QImage& rgb) {
  bool bitonal = true;
  for (int y = 0; y < rgb.height(); ++y) {
    const auto* line = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
    for (int x = 0; x < rgb.width(); ++x) {
      const int r = qRed(line[x]), g = qGreen(line[x]), b = qBlue(line[x]);
      if (std::abs(r - g) > 2 || std::abs(g - b) > 2 || std::abs(r - b) > 2) {
        return Kind::Color;
      }
      if (bitonal && g != 0 && g != 255) {
        bitonal = false;
      }
    }
  }
  return bitonal ? Kind::Bitonal : Kind::Gray;
}

// PDFium's unsmoothed drawing at exactly 1:1 repeats one row half-way down the page (and so
// shifts every row below it). Drawn at twice the size, every pixel becomes a clean 2 x 2 block;
// taking the lower right pixel of each block gives the scan's pixels exactly (checked against
// the embedded JPEG and lossless images). Drawing in strips (a clip rectangle) takes another
// path in PDFium that shifts pixels half-way across too, so the page is drawn whole; above
// about 700 MB for the double size (beyond 600 DPI tabloid) it falls back to a plain 1:1 draw.
QImage renderExact(QPdfDocument& doc, int page, const QSize& size) {
  const QSize big(size.width() * 2, size.height() * 2);
  QPdfDocumentRenderOptions options;
  options.setRenderFlags(QPdfDocumentRenderOptions::RenderFlag::ImageAliased);
  if (qint64(big.width()) * big.height() * 4 > 700LL * 1024 * 1024) {
    return doc.render(page, size, options);
  }
  QImage drawn = doc.render(page, big, options);
  if (drawn.isNull()) {
    return {};
  }
  if (drawn.format() != QImage::Format_ARGB32_Premultiplied && drawn.format() != QImage::Format_ARGB32
      && drawn.format() != QImage::Format_RGB32) {
    drawn = drawn.convertToFormat(QImage::Format_ARGB32_Premultiplied);
  }
  QImage out(size, drawn.format());
  for (int y = 0; y < size.height(); ++y) {
    const auto* src = reinterpret_cast<const QRgb*>(drawn.constScanLine(y * 2 + 1));
    auto* dst = reinterpret_cast<QRgb*>(out.scanLine(y));
    for (int x = 0; x < size.width(); ++x) {
      dst[x] = src[x * 2 + 1];
    }
  }
  return out;
}

QImage render(QPdfDocument& doc, int page, const Options& options, QString* error) {
  const QSize size = rasterSize(doc.pagePointSize(page), options.dpi);
  if (size.isEmpty()) {
    if (error) {
      *error = pageTooLargeMessage(page);
    }
    return {};
  }
  const QImage drawn = options.exactPixels ? renderExact(doc, page, size) : doc.render(page, size);
  if (drawn.isNull()) {
    return {};
  }
  // On white: PDF pages are transparent where nothing is drawn.
  QImage page_(size, QImage::Format_RGB32);
  page_.fill(Qt::white);
  {
    QPainter painter(&page_);
    painter.drawImage(0, 0, drawn);
  }
  const int dpm = int(std::lround(options.dpi / 0.0254));
  Kind kind = Kind::Color;
  if (options.color == ColorMode::Grayscale) {
    kind = Kind::Gray;
  } else if (options.color == ColorMode::Automatic) {
    kind = kindOf(page_);
  }
  QImage out;
  if (kind == Kind::Color) {
    out = page_;
  } else {
    out = imageproc::toGrayscale(page_);
    if (kind == Kind::Bitonal) {
      out = out.convertToFormat(QImage::Format_Mono, Qt::ThresholdDither);
    }
  }
  out.setDotsPerMeterX(dpm);
  out.setDotsPerMeterY(dpm);
  return out;
}

}  // namespace

QSize rasterSize(const QSizeF& pageSizePt, int dpi) {
  const double width = pageSizePt.width() * dpi / 72.0;
  const double height = pageSizePt.height() * dpi / 72.0;
  if (dpi <= 0 || !std::isfinite(width) || !std::isfinite(height) || width < 0 || height < 0) {
    return {};
  }
  // Compared as doubles first: converting a huge double to an int is undefined.
  if (width > kMaxPageSidePx || height > kMaxPageSidePx) {
    return {};
  }
  const int widthPx = std::max(1, int(std::lround(width)));
  const int heightPx = std::max(1, int(std::lround(height)));
  if (qint64(widthPx) * heightPx > kMaxPagePixels) {
    return {};
  }
  return QSize(widthPx, heightPx);
}

int snapDpi(double dpi) {
  static const int usual[] = {72, 96, 100, 150, 200, 240, 300, 400, 600, 800, 1200};
  for (int u : usual) {
    if (std::abs(dpi - u) <= u * 0.03) {
      return u;
    }
  }
  return int(std::lround(dpi));
}

double nativeDpiFromBytes(const QByteArray& pdf, const QSizeF& pageSizePt) {
  if (pageSizePt.width() <= 0 || pageSizePt.height() <= 0) {
    return 0;
  }
  const double pageLong = std::max(pageSizePt.width(), pageSizePt.height()) / 72.0;
  const double pageShort = std::min(pageSizePt.width(), pageSizePt.height()) / 72.0;
  static const QRegularExpression imageTag(QStringLiteral("/Subtype\\s*/Image\\b"));
  static const QRegularExpression widthTag(QStringLiteral("/Width\\s+(\\d+)(?!\\s+\\d+\\s+R)"));
  static const QRegularExpression heightTag(QStringLiteral("/Height\\s+(\\d+)(?!\\s+\\d+\\s+R)"));
  // The bytes are searched as they are (the file can be hundreds of MB); only the small
  // dictionary around each "/Image" becomes text.
  double best = 0;
  for (qsizetype at = pdf.indexOf("/Image"); at >= 0; at = pdf.indexOf("/Image", at + 6)) {
    // The image's dictionary: from the object start before the tag to "stream" after it.
    qsizetype from = pdf.lastIndexOf("obj", at);
    if (from < 0 || at - from > 4000) {
      from = std::max<qsizetype>(0, at - 4000);
    }
    qsizetype to = pdf.indexOf("stream", at);
    if (to < 0 || to - at > 4000) {
      to = std::min<qsizetype>(pdf.size(), at + 4000);
    }
    const QString dict = QString::fromLatin1(pdf.constData() + from, to - from);
    if (!imageTag.match(dict).hasMatch()) {
      continue;
    }
    const auto w = widthTag.match(dict);
    const auto h = heightTag.match(dict);
    if (!w.hasMatch() || !h.hasMatch()) {
      continue;
    }
    const double iw = w.captured(1).toDouble(), ih = h.captured(1).toDouble();
    const double dpi = std::min(std::max(iw, ih) / pageLong, std::min(iw, ih) / pageShort);
    if (dpi >= 50 && dpi <= 2400) {
      best = std::max(best, dpi);
    }
  }
  return best;
}

Info inspect(const QString& pdfPath) {
  Info info;
  QPdfDocument doc;
  const QPdfDocument::Error error = doc.load(pdfPath);
  if (error != QPdfDocument::Error::None) {
    info.error = loadError(error);
    return info;
  }
  info.pageCount = doc.pageCount();
  if (info.pageCount <= 0) {
    info.error = QObject::tr("The PDF has no pages.");
    return info;
  }
  info.firstPageSizePt = doc.pagePointSize(0);
  QFile file(pdfPath);
  if (file.open(QIODevice::ReadOnly) && file.size() > 0) {
    // Mapped, not read: a scanned magazine PDF can be several hundred MB.
    if (const uchar* data = file.map(0, file.size())) {
      const QByteArray bytes = QByteArray::fromRawData(reinterpret_cast<const char*>(data), file.size());
      info.nativeDpi = nativeDpiFromBytes(bytes, info.firstPageSizePt);
      file.unmap(const_cast<uchar*>(data));
    }
  }
  if (info.nativeDpi > 0) {
    info.suggestedDpi = snapDpi(info.nativeDpi);
  }
  return info;
}

QStringList fileNames(int pageCount, const QString& prefix) {
  const int digits = std::max(3, int(QString::number(pageCount).size()));
  QStringList names;
  for (int i = 1; i <= pageCount; ++i) {
    names << QStringLiteral("%1%2.tif").arg(prefix).arg(i, digits, 10, QLatin1Char('0'));
  }
  return names;
}

QImage renderPage(const QString& pdfPath, int page, const Options& options, QString* error) {
  QPdfDocument doc;
  const QPdfDocument::Error loadResult = doc.load(pdfPath);
  if (loadResult != QPdfDocument::Error::None) {
    if (error)
      *error = loadError(loadResult);
    return {};
  }
  if (page < 0 || page >= doc.pageCount()) {
    if (error)
      *error = QObject::tr("The PDF has no page %1.").arg(page + 1);
    return {};
  }
  return render(doc, page, options, error);
}

Result extract(const QString& pdfPath, const Options& options, const std::function<bool(int, int)>& progress) {
  Result result;
  QPdfDocument doc;
  const QPdfDocument::Error loadResult = doc.load(pdfPath);
  if (loadResult != QPdfDocument::Error::None) {
    result.error = loadError(loadResult);
    return result;
  }
  const int count = doc.pageCount();
  if (count <= 0) {
    result.error = QObject::tr("The PDF has no pages.");
    return result;
  }
  QDir dir(options.outDir);
  if (options.outDir.isEmpty() || !QDir().mkpath(options.outDir)) {
    result.error = QObject::tr("The folder %1 could not be made.").arg(QDir::toNativeSeparators(options.outDir));
    return result;
  }
  const QStringList names = fileNames(count, options.prefix);
  for (const QString& name : names) {
    if (QFileInfo::exists(dir.filePath(name))) {
      result.error = QObject::tr("%1 already exists in this folder. Choose an empty folder.").arg(name);
      return result;
    }
  }
  auto removeWritten = [&] {
    for (const QString& f : result.files)
      QFile::remove(f);
    result.files.clear();
  };
  for (int i = 0; i < count; ++i) {
    if (progress && !progress(i, count)) {
      removeWritten();
      result.canceled = true;
      return result;
    }
    QString renderError;
    const QImage image = render(doc, i, options, &renderError);
    const QString path = dir.filePath(names[i]);
    if (!renderError.isEmpty()) {
      removeWritten();
      result.error = renderError;
      return result;
    }
    if (image.isNull() || !TiffWriter::writeImage(path, image)) {
      QFile::remove(path);
      removeWritten();
      result.error = QObject::tr("Page %1 could not be written to %2.").arg(i + 1).arg(QDir::toNativeSeparators(path));
      return result;
    }
    result.files << path;
  }
  if (progress)
    progress(count, count);
  return result;
}

}  // namespace pdf_import
