// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

// Size limits against damaged or hostile files: the PDF page raster and the TIFF buffer size.

#include <PdfImport.h>
#include <TiffReader.h>

#include <QBuffer>
#include <QByteArray>
#include <QImage>
#include <QSizeF>
#include <boost/test/unit_test.hpp>
#include <cmath>
#include <limits>

namespace Tests {
namespace {

void appendLittleEndian(QByteArray& bytes, quint32 value, int width) {
  for (int index = 0; index < width; ++index) {
    bytes.append(char((value >> (8 * index)) & 0xff));
  }
}

void appendEntry(QByteArray& ifd, quint16 tag, quint16 type, quint32 value) {
  appendLittleEndian(ifd, tag, 2);
  appendLittleEndian(ifd, type, 2);
  appendLittleEndian(ifd, 1, 4);
  appendLittleEndian(ifd, value, type == 3 ? 2 : 4);
  if (type == 3) {
    appendLittleEndian(ifd, 0, 2);
  }
}

// A one-page 8-bit gray TIFF header that claims a size and carries no pixel data.
QByteArray emptyTiffClaiming(quint32 width, quint32 height) {
  const quint16 short16 = 3;
  const quint16 long32 = 4;
  QByteArray tiff("II");
  appendLittleEndian(tiff, 42, 2);
  appendLittleEndian(tiff, 8, 4);
  const quint16 entryCount = 9;
  appendLittleEndian(tiff, entryCount, 2);
  appendEntry(tiff, 256, long32, width);
  appendEntry(tiff, 257, long32, height);
  appendEntry(tiff, 258, short16, 8);
  appendEntry(tiff, 259, short16, 1);  // No compression.
  appendEntry(tiff, 262, short16, 1);  // Black is zero.
  appendEntry(tiff, 273, long32, 200);
  appendEntry(tiff, 277, short16, 1);
  appendEntry(tiff, 278, long32, height);
  appendEntry(tiff, 279, long32, 100);
  appendLittleEndian(tiff, 0, 4);  // No next page.
  return tiff;
}

}  // namespace

BOOST_AUTO_TEST_SUITE(PdfTiffLimitsTestSuite)

BOOST_AUTO_TEST_CASE(pdf_raster_size_of_an_a4_page_at_300_dpi) {
  const QSize size = pdf_import::rasterSize(QSizeF(595.28, 841.89), 300);
  BOOST_CHECK_EQUAL(size.width(), 2480);
  BOOST_CHECK_EQUAL(size.height(), 3508);
}

BOOST_AUTO_TEST_CASE(pdf_raster_size_allows_large_real_scans) {
  // An A0 sheet (2384 x 3370 pt) at 600 DPI is 19,867 x 28,083 pixels, about 558 MP.
  const QSize size = pdf_import::rasterSize(QSizeF(2384, 3370), 600);
  BOOST_CHECK(!size.isEmpty());
}

BOOST_AUTO_TEST_CASE(pdf_raster_size_refuses_a_huge_media_box) {
  BOOST_CHECK(pdf_import::rasterSize(QSizeF(14400, 14400), 300).isEmpty());
  BOOST_CHECK(pdf_import::rasterSize(QSizeF(1e12, 1e12), 300).isEmpty());
}

BOOST_AUTO_TEST_CASE(pdf_raster_size_refuses_a_side_over_the_limit) {
  // At 72 DPI one point is one pixel.
  BOOST_CHECK(!pdf_import::rasterSize(QSizeF(pdf_import::kMaxPageSidePx, 100), 72).isEmpty());
  BOOST_CHECK(pdf_import::rasterSize(QSizeF(pdf_import::kMaxPageSidePx + 2, 100), 72).isEmpty());
}

BOOST_AUTO_TEST_CASE(pdf_raster_size_refuses_too_many_pixels_with_both_sides_in_range) {
  BOOST_CHECK(!pdf_import::rasterSize(QSizeF(24000, 24000), 72).isEmpty());  // 576 MP
  BOOST_CHECK(pdf_import::rasterSize(QSizeF(25000, 25000), 72).isEmpty());   // 625 MP
}

BOOST_AUTO_TEST_CASE(pdf_raster_size_refuses_values_that_are_not_sizes) {
  BOOST_CHECK(pdf_import::rasterSize(QSizeF(595, 842), 0).isEmpty());
  BOOST_CHECK(pdf_import::rasterSize(QSizeF(595, 842), -300).isEmpty());
  BOOST_CHECK(pdf_import::rasterSize(QSizeF(-595, 842), 300).isEmpty());
  BOOST_CHECK(pdf_import::rasterSize(QSizeF(std::nan(""), 842), 300).isEmpty());
  BOOST_CHECK(pdf_import::rasterSize(QSizeF(std::numeric_limits<double>::infinity(), 842), 300).isEmpty());
}

BOOST_AUTO_TEST_CASE(pdf_raster_size_of_a_degenerate_page_is_one_pixel) {
  const QSize size = pdf_import::rasterSize(QSizeF(0, 0), 300);
  BOOST_CHECK_EQUAL(size.width(), 1);
  BOOST_CHECK_EQUAL(size.height(), 1);
}

BOOST_AUTO_TEST_CASE(tiff_bytes_of_ordinary_images) {
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(100, 50, 1, 1), 13 * 50);  // 100 bits = 13 bytes a row
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(2480, 3508, 3, 8), qint64(2480) * 3 * 3508);
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(10, 10, 1, 32), 400);
}

BOOST_AUTO_TEST_CASE(tiff_bytes_refuse_what_is_not_positive) {
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(0, 10, 1, 8), -1);
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(10, 0, 1, 8), -1);
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(-5, 10, 1, 8), -1);
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(10, 10, 0, 8), -1);
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(10, 10, 1, 0), -1);
}

BOOST_AUTO_TEST_CASE(tiff_bytes_refuse_sizes_that_overflow_32_bit_math) {
  // 65536 x 65536 gray: 4 GiB, and width * height alone wraps a 32-bit int to zero.
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(65536, 65536, 1, 8), -1);
  // 46340 squared is the last square that fits in INT_MAX bytes; at 32 bits a pixel it does not.
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(46340, 46340, 1, 8), qint64(46340) * 46340);
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(46341, 46341, 1, 8), -1);
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(46340, 46340, 1, 32), -1);
}

BOOST_AUTO_TEST_CASE(tiff_bytes_refuse_sizes_that_would_overflow_64_bit_math) {
  const qint64 huge = 0x7fffffffLL;
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(huge, huge, 64, 64), -1);
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(huge + 1, 1, 1, 8), -1);
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(1, huge + 1, 1, 8), -1);
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(1, 1, 65535, 65535), -1);
}

BOOST_AUTO_TEST_CASE(tiff_bytes_accept_the_largest_buffer_and_refuse_one_more_row) {
  // One row of 1 byte per pixel, as many rows as fit.
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(1, TiffReader::kMaxImageBytes, 1, 8), TiffReader::kMaxImageBytes);
  BOOST_CHECK_EQUAL(TiffReader::checkedImageBytes(2, TiffReader::kMaxImageBytes / 2 + 1, 1, 8), -1);
}

BOOST_AUTO_TEST_CASE(tiff_reader_returns_a_null_image_for_a_header_claiming_gigabytes) {
  QByteArray tiff = emptyTiffClaiming(70000, 70000);
  QBuffer device(&tiff);
  BOOST_REQUIRE(device.open(QIODevice::ReadOnly));
  QImage image;
  BOOST_CHECK_NO_THROW(image = TiffReader::readImage(device));
  BOOST_CHECK(image.isNull());
}

BOOST_AUTO_TEST_SUITE_END()

}  // namespace Tests
