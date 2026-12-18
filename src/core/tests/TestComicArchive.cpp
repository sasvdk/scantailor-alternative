// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

// Writes comic archives of two tiny generated pages and reads them back with a small reader
// kept in this file. The archives hold stored (uncompressed) files, so the readers stay short.

#include <ComicArchive.h>

#include <QBuffer>
#include <QByteArray>
#include <QColor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <boost/test/unit_test.hpp>
#include <vector>

namespace Tests {
namespace {

struct ArchiveEntry {
  QString name;
  QByteArray data;
  quint32 crc = 0;
};

quint32 read16(const QByteArray& bytes, int at) {
  return quint8(bytes[at]) | (quint32(quint8(bytes[at + 1])) << 8);
}

quint32 read32(const QByteArray& bytes, int at) {
  return read16(bytes, at) | (read16(bytes, at + 2) << 16);
}

QByteArray pngOf(const QColor& color) {
  QImage image(4, 3, QImage::Format_RGB32);
  image.fill(color);
  QByteArray bytes;
  QBuffer buffer(&bytes);
  buffer.open(QIODevice::WriteOnly);
  image.save(&buffer, "PNG");
  return bytes;
}

QByteArray readAll(const QString& path) {
  QFile file(path);
  BOOST_REQUIRE(file.open(QIODevice::ReadOnly));
  return file.readAll();
}

// Reads a ZIP through its central directory, as any unzip tool does.
std::vector<ArchiveEntry> readStoredZip(const QByteArray& zip) {
  std::vector<ArchiveEntry> entries;
  const int endAt = int(zip.size()) - 22;  // The writer adds no archive comment.
  BOOST_REQUIRE_GE(endAt, 0);
  BOOST_REQUIRE_EQUAL(read32(zip, endAt), 0x06054b50u);
  const int count = int(read16(zip, endAt + 10));
  int at = int(read32(zip, endAt + 16));
  for (int index = 0; index < count; ++index) {
    BOOST_REQUIRE_EQUAL(read32(zip, at), 0x02014b50u);
    ArchiveEntry entry;
    BOOST_CHECK_EQUAL(read16(zip, at + 10), 0u);  // Method: stored.
    entry.crc = read32(zip, at + 16);
    const int size = int(read32(zip, at + 24));
    const int nameLength = int(read16(zip, at + 28));
    const int extraLength = int(read16(zip, at + 30));
    const int commentLength = int(read16(zip, at + 32));
    const int localAt = int(read32(zip, at + 42));
    entry.name = QString::fromUtf8(zip.mid(at + 46, nameLength));
    BOOST_REQUIRE_EQUAL(read32(zip, localAt), 0x04034b50u);
    const int dataAt = localAt + 30 + int(read16(zip, localAt + 26)) + int(read16(zip, localAt + 28));
    entry.data = zip.mid(dataAt, size);
    entries.push_back(entry);
    at += 46 + nameLength + extraLength + commentLength;
  }
  return entries;
}

// Reads the file blocks of a RAR 4 archive that stores every file.
std::vector<ArchiveEntry> readStoredRar4(const QByteArray& rar) {
  std::vector<ArchiveEntry> entries;
  BOOST_REQUIRE(rar.startsWith(QByteArray("Rar!\x1a\x07\x00", 7)));
  int at = 7;
  while (at + 7 <= rar.size()) {
    const int type = quint8(rar[at + 2]);
    const int flags = int(read16(rar, at + 3));
    const int headerSize = int(read16(rar, at + 5));
    if (type == 0x7b) {
      break;  // End of archive.
    }
    int blockSize = headerSize;
    if (type == 0x74) {
      const int packedSize = int(read32(rar, at + 7));
      const int nameLength = int(read16(rar, at + 26));
      ArchiveEntry entry;
      entry.crc = read32(rar, at + 16);
      entry.name = QString::fromLatin1(rar.mid(at + 32, nameLength));
      entry.data = rar.mid(at + headerSize, packedSize);
      BOOST_CHECK_EQUAL(int(quint8(rar[at + 25])), 0x30);  // Method: store.
      entries.push_back(entry);
      blockSize += packedSize;
    } else if (flags & 0x8000) {
      blockSize += int(read32(rar, at + 7));
    }
    at += blockSize;
  }
  return entries;
}

void writeTwoPages(ComicArchiveWriter::Format format,
                   const QString& path,
                   const QByteArray& firstPage,
                   const QByteArray& secondPage) {
  ComicArchiveWriter writer(format, path);
  QString error;
  BOOST_REQUIRE_MESSAGE(writer.open(&error), error.toStdString());
  const QDateTime when(QDate(2024, 5, 6), QTime(7, 8, 10), Qt::UTC);
  BOOST_REQUIRE_MESSAGE(writer.addData("001.png", firstPage, when, &error), error.toStdString());
  BOOST_REQUIRE_MESSAGE(writer.addData("002.png", secondPage, when, &error), error.toStdString());
  BOOST_REQUIRE_MESSAGE(writer.finish(&error), error.toStdString());
}

void checkTwoPages(const std::vector<ArchiveEntry>& entries, const QByteArray& first, const QByteArray& second) {
  BOOST_REQUIRE_EQUAL(entries.size(), size_t(2));
  BOOST_CHECK_EQUAL(entries[0].name.toStdString(), "001.png");
  BOOST_CHECK_EQUAL(entries[1].name.toStdString(), "002.png");
  BOOST_CHECK(entries[0].data == first);
  BOOST_CHECK(entries[1].data == second);
  BOOST_CHECK_EQUAL(entries[0].crc, comic_archive::crc32Of(first));
  BOOST_CHECK_EQUAL(entries[1].crc, comic_archive::crc32Of(second));
}

}  // namespace

BOOST_AUTO_TEST_SUITE(ComicArchiveTestSuite)

BOOST_AUTO_TEST_CASE(crc32_matches_the_standard_check_value) {
  BOOST_CHECK_EQUAL(comic_archive::crc32Of(QByteArray("123456789")), 0xCBF43926u);
  BOOST_CHECK_EQUAL(comic_archive::crc32Of(QByteArray()), 0u);
}

BOOST_AUTO_TEST_CASE(cbz_holds_the_pages_in_order_with_their_bytes) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QString path = dir.path() + "/book.cbz";
  const QByteArray first = pngOf(Qt::red);
  const QByteArray second = pngOf(Qt::blue);
  writeTwoPages(ComicArchiveWriter::ZIP, path, first, second);

  checkTwoPages(readStoredZip(readAll(path)), first, second);
}

// Old Info-ZIP unzip (6.0 on Ubuntu 22.04) ignores the UTF-8 flag of entries made on MS-DOS and reads their names
// in a DOS code page, so the entries name a Unix host, with the permissions of an ordinary file.
BOOST_AUTO_TEST_CASE(cbz_names_are_utf8_from_a_unix_host) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QString path = dir.path() + "/book.cbz";
  // The literal is split so that the "c" after the last byte is not read as part of the escape.
  const QString name = QString::fromUtf8(
      "trs \xE2\x80\x93 130 r\xC3\xBC"
      "ck.jpg");
  ComicArchiveWriter writer(ComicArchiveWriter::ZIP, path);
  QString error;
  BOOST_REQUIRE_MESSAGE(writer.open(&error), error.toStdString());
  const QDateTime when(QDate(2024, 5, 6), QTime(7, 8, 10), Qt::UTC);
  BOOST_REQUIRE_MESSAGE(writer.addData(name, QByteArray("x"), when, &error), error.toStdString());
  BOOST_REQUIRE_MESSAGE(writer.finish(&error), error.toStdString());

  const QByteArray zip = readAll(path);
  const int directoryAt = int(read32(zip, int(zip.size()) - 22 + 16));
  BOOST_REQUIRE_EQUAL(read32(zip, directoryAt), 0x02014b50u);
  BOOST_CHECK_EQUAL(read16(zip, directoryAt + 4), 0x0314u);            // Made by: Unix (3), version 2.0.
  BOOST_CHECK_EQUAL(read16(zip, directoryAt + 8) & 0x0800u, 0x0800u);  // Name in UTF-8.
  BOOST_CHECK_EQUAL(read32(zip, directoryAt + 38) >> 16, 0100644u);    // Regular file, rw-r--r--.
  BOOST_CHECK_EQUAL(read16(zip, 6) & 0x0800u, 0x0800u);                // The local header says UTF-8 too.
  const std::vector<ArchiveEntry> entries = readStoredZip(zip);
  BOOST_REQUIRE_EQUAL(entries.size(), size_t(1));
  BOOST_CHECK(entries[0].name == name);
}

BOOST_AUTO_TEST_CASE(cbr_holds_the_pages_in_order_with_their_bytes) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QString path = dir.path() + "/book.cbr";
  const QByteArray first = pngOf(Qt::red);
  const QByteArray second = pngOf(Qt::blue);
  writeTwoPages(ComicArchiveWriter::RAR4, path, first, second);

  checkTwoPages(readStoredRar4(readAll(path)), first, second);
}

BOOST_AUTO_TEST_CASE(finish_leaves_only_the_final_file) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QString path = dir.path() + "/book.cbz";
  writeTwoPages(ComicArchiveWriter::ZIP, path, pngOf(Qt::red), pngOf(Qt::blue));

  BOOST_CHECK(QFile::exists(path));
  BOOST_CHECK_EQUAL(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).size(), 1);
}

BOOST_AUTO_TEST_CASE(abort_removes_the_partial_file_and_never_makes_the_target) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QString path = dir.path() + "/book.cbz";
  ComicArchiveWriter writer(ComicArchiveWriter::ZIP, path);
  QString error;
  BOOST_REQUIRE(writer.open(&error));
  BOOST_REQUIRE(writer.addData("001.png", pngOf(Qt::red), QDateTime::currentDateTime(), &error));
  BOOST_CHECK(!QFile::exists(path));
  // At most the temporary file: on Linux QSaveFile writes an unnamed file (O_TMPFILE) that has no name until commit.
  BOOST_CHECK_LE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).size(), 1);
  writer.abort();

  BOOST_CHECK(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).isEmpty());
  BOOST_CHECK(!QFile::exists(path));
}

BOOST_AUTO_TEST_CASE(adding_before_open_reports_an_error) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  ComicArchiveWriter writer(ComicArchiveWriter::ZIP, dir.path() + "/book.cbz");
  QString error;
  BOOST_CHECK(!writer.addData("001.png", QByteArray("x"), QDateTime::currentDateTime(), &error));
  BOOST_CHECK(!error.isEmpty());
}

BOOST_AUTO_TEST_CASE(a_target_folder_that_does_not_exist_reports_an_error) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  ComicArchiveWriter writer(ComicArchiveWriter::ZIP, dir.path() + "/missing/book.cbz");
  QString error;
  BOOST_CHECK(!writer.open(&error));
  BOOST_CHECK(!error.isEmpty());
}

BOOST_AUTO_TEST_SUITE_END()

}  // namespace Tests
