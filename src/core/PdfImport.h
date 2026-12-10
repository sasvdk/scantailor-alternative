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
Result extract(const QString& pdfPath, const Options& options,
               const std::function<bool(int, int)>& progress = nullptr);

}  // namespace pdf_import

#endif  // SCANTAILOR_CORE_PDFIMPORT_H_
