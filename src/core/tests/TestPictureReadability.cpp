// SPDX-License-Identifier: GPL-3.0-or-later

// Damaged comic covers (1.0.120): a JPG or TIFF cut short by a failed copy must be found, while
// the whole files pass.

#include <ImageLoader.h>
#include <JpegWriter.h>
#include <PictureReadability.h>
#include <TiffWriter.h>

#include <QFile>
#include <QImage>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <boost/test/unit_test.hpp>

namespace Tests {
namespace {

QImage noisyPicture() {
  // Noise, so that the compressed data is large and a cut lands inside the picture.
  QImage image(240, 320, QImage::Format_RGB32);
  QRandomGenerator random(1920);
  for (int y = 0; y < image.height(); ++y) {
    auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
    for (int x = 0; x < image.width(); ++x) {
      line[x] = qRgb(int(random.bounded(256)), int(random.bounded(256)), (x + y) & 0xff);
    }
  }
  return image;
}

QByteArray readAll(const QString& path) {
  QFile file(path);
  BOOST_REQUIRE(file.open(QIODevice::ReadOnly));
  return file.readAll();
}

QString writeCopy(const QTemporaryDir& dir, const QString& name, const QByteArray& bytes) {
  const QString path = dir.filePath(name);
  QFile file(path);
  BOOST_REQUIRE(file.open(QIODevice::WriteOnly));
  BOOST_REQUIRE(file.write(bytes) == bytes.size());
  return path;
}

void appendLittleEndian(QByteArray& bytes, quint32 value, int size) {
  for (int i = 0; i < size; ++i) {
    bytes.append(char((value >> (8 * i)) & 0xff));
  }
}

void appendEntry(QByteArray& bytes, quint16 tag, quint16 type, quint32 count, quint32 value) {
  appendLittleEndian(bytes, tag, 2);
  appendLittleEndian(bytes, type, 2);
  appendLittleEndian(bytes, count, 4);
  appendLittleEndian(bytes, value, 4);
}

// An uncompressed RGB TIFF with its directory before the picture data, as some programs write it:
// a cut then leaves the directory whole and only loses picture data.
QByteArray tiffWithDirectoryFirst(int width, int height) {
  const quint16 shortType = 3;
  const quint16 longType = 4;
  const quint32 entries = 9;
  const quint32 bitsAt = 8 + 2 + entries * 12 + 4;
  const quint32 dataAt = bitsAt + 6;
  const quint32 dataSize = quint32(width * height * 3);
  QByteArray bytes("II*\0", 4);
  appendLittleEndian(bytes, 8, 4);
  appendLittleEndian(bytes, entries, 2);
  appendEntry(bytes, 256, shortType, 1, quint32(width));
  appendEntry(bytes, 257, shortType, 1, quint32(height));
  appendEntry(bytes, 258, shortType, 3, bitsAt);
  appendEntry(bytes, 259, shortType, 1, 1);  // no compression
  appendEntry(bytes, 262, shortType, 1, 2);  // RGB
  appendEntry(bytes, 273, longType, 1, dataAt);
  appendEntry(bytes, 277, shortType, 1, 3);
  appendEntry(bytes, 278, shortType, 1, quint32(height));
  appendEntry(bytes, 279, longType, 1, dataSize);
  appendLittleEndian(bytes, 0, 4);  // no next directory
  for (int sample = 0; sample < 3; ++sample) {
    appendLittleEndian(bytes, 8, 2);
  }
  QRandomGenerator random(1931);
  for (quint32 i = 0; i < dataSize; ++i) {
    bytes.append(char(random.bounded(256)));
  }
  return bytes;
}

// The whole file passes; cut at 60 %, or cut and filled up with zeros to the full size, it fails.
void checkDamagedCopies(const QTemporaryDir& dir, const QString& whole, const QString& suffix) {
  BOOST_CHECK(pictureReadable(whole));
  const QByteArray bytes = readAll(whole);
  const QByteArray cut = bytes.left(bytes.size() * 6 / 10);
  BOOST_CHECK(!pictureReadable(writeCopy(dir, "cut." + suffix, cut)));
  const QByteArray padded = cut + QByteArray(bytes.size() - cut.size(), '\0');
  BOOST_CHECK(!pictureReadable(writeCopy(dir, "padded." + suffix, padded)));
  BOOST_CHECK(!pictureReadable(writeCopy(dir, "empty." + suffix, QByteArray())));
}
}  // namespace

BOOST_AUTO_TEST_SUITE(PictureReadabilityTestSuite)

BOOST_AUTO_TEST_CASE(damaged_jpg_is_found) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QString whole = dir.filePath("whole.jpg");
  QString error;
  BOOST_REQUIRE(writeJpegFile(noisyPicture(), whole, JpegOptions(), &error));
  checkDamagedCopies(dir, whole, "jpg");
}

BOOST_AUTO_TEST_CASE(damaged_tiff_is_found) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QString whole = dir.filePath("whole.tif");
  BOOST_REQUIRE(TiffWriter::writeImage(whole, noisyPicture()));
  checkDamagedCopies(dir, whole, "tif");
}

BOOST_AUTO_TEST_CASE(cut_tiff_with_directory_first_is_found) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QByteArray bytes = tiffWithDirectoryFirst(200, 150);
  const QString whole = writeCopy(dir, "whole.tif", bytes);
  BOOST_REQUIRE(!ImageLoader::load(whole).isNull());
  BOOST_CHECK(pictureReadable(whole));
  const QString cut = writeCopy(dir, "cut.tif", bytes.left(bytes.size() * 6 / 10));
  BOOST_CHECK(!pictureReadable(cut));
}

BOOST_AUTO_TEST_CASE(missing_file_is_not_readable) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  BOOST_CHECK(!pictureReadable(dir.filePath("nothing.jpg")));
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace Tests
