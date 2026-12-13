// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_CORE_PDFIMPORT_H_
#define SCANTAILOR_CORE_PDFIMPORT_H_

#include <QImage>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <functional>

// Turns the pages of a PDF into TIFF files that a normal project is then made from.
// The PDF itself is only read. Pages are drawn with Qt PDF (PDFium); a page that holds one
// full-page scan is drawn at the scan's own resolution, which gives back its pixels.
namespace pdf_import {

struct Info {
  int pageCount = 0;
  QSizeF firstPageSizePt;  // in points (1/72 inch)
  // Resolution of the largest picture inside, against the first page's size. 0 when the PDF
  // has no pictures (for example a PDF made from text).
  double nativeDpi = 0;
  int suggestedDpi = 300;  // nativeDpi snapped to a usual value, or 300
  QString error;           // empty when the PDF can be read
};

Info inspect(const QString& pdfPath);

// The picture resolution found in the raw PDF bytes (image dictionaries are never compressed,
// so /Width and /Height can be read directly), or 0.
double nativeDpiFromBytes(const QByteArray& pdf, const QSizeF& pageSizePt);

// Snaps a resolution within 3% of a usual scan resolution to it; others are rounded.
int snapDpi(double dpi);

// Largest page raster STA draws. A broken or hostile PDF can declare a media box of any size;
// without a limit one page would ask for gigabytes. A0 at 600 DPI is 19,866 x 28,087 pixels
// (558 MP) and an A3 page at 1200 DPI is 280 MP, so real scans fit; 600 MP is the most one
// page may take. Past it, the size is a damaged or hostile file rather than a scan.
constexpr int kMaxPageSidePx = 30000;
constexpr qint64 kMaxPagePixels = 600LL * 1000 * 1000;

// The page's size in pixels at dpi, or an empty size when it is not a usable size: a size or
// resolution that is not positive and finite, or a raster beyond the two limits above.
QSize rasterSize(const QSizeF& pageSizePt, int dpi);

enum class ColorMode { Automatic, Color, Grayscale };

struct Options {
  int dpi = 300;
  ColorMode color = ColorMode::Automatic;
  QString outDir;
  QString prefix = QStringLiteral("page-");
  // Draw pictures without smoothing. Right when dpi is the scans' own resolution.
  bool exactPixels = false;
};

// page-001.tif … (at least three digits, more when the PDF has more pages).
QStringList fileNames(int pageCount, const QString& prefix);

// The page as an image at dpi, on white. Automatic colour gives a 1-bit image for pure black
// and white, 8-bit grey for neutral pages and RGB otherwise.
QImage renderPage(const QString& pdfPath, int page, const Options& options, QString* error = nullptr);

struct Result {
  QStringList files;
  QString error;  // empty on success
  bool canceled = false;
};

// Writes every page to options.outDir. Refuses to overwrite: when any target file exists,
// nothing is written. progress(done, total) returning false cancels; the files written so
// far are then removed again.
Result extract(const QString& pdfPath, const Options& options, const std::function<bool(int, int)>& progress = nullptr);

}  // namespace pdf_import

#endif  // SCANTAILOR_CORE_PDFIMPORT_H_
