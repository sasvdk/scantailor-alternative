// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

// Files the user keeps (comic archives, kept JPEGs, copied covers) must survive a failed write:
// the previous file stays as it was, and no temporary file stays behind.

#include <ComicArchive.h>
#include <JpegWriter.h>
#include <Utils.h>

#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>
#include <atomic>
#include <boost/test/unit_test.hpp>
#include <thread>
#include <vector>

#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#endif

namespace Tests {
namespace {

void writeBytes(const QString& path, const QByteArray& bytes) {
  QFile file(path);
  BOOST_REQUIRE(file.open(QIODevice::WriteOnly));
  BOOST_REQUIRE_EQUAL(file.write(bytes), bytes.size());
}

QByteArray readBytes(const QString& path) {
  QFile file(path);
  BOOST_REQUIRE(file.open(QIODevice::ReadOnly));
  return file.readAll();
}

QStringList namesIn(const QString& folder) {
  return QDir(folder).entryList(QDir::Files | QDir::Hidden, QDir::Name);
}

#ifdef Q_OS_WIN
// Holds a file open the way an image viewer or a virus scanner may: reading and writing stay
// possible for others, but the file cannot be replaced or deleted.
class ReplaceBlocker {
 public:
  explicit ReplaceBlocker(const QString& path)
      : m_handle(CreateFileW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(path).utf16()),
                             GENERIC_READ,
                             FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr,
                             OPEN_EXISTING,
                             FILE_ATTRIBUTE_NORMAL,
                             nullptr)) {
    BOOST_REQUIRE(m_handle != INVALID_HANDLE_VALUE);
  }
  ~ReplaceBlocker() { CloseHandle(m_handle); }

 private:
  HANDLE m_handle;
};
#endif

void writeOnePage(ComicArchiveWriter& writer, QString* error) {
  BOOST_REQUIRE_MESSAGE(writer.open(error), error->toStdString());
  BOOST_REQUIRE_MESSAGE(writer.addData("001.png", QByteArray("page"), QDateTime::currentDateTime(), error),
                        error->toStdString());
}

QImage smallImage() {
  QImage image(8, 8, QImage::Format_RGB32);
  image.fill(Qt::red);
  return image;
}

}  // namespace

BOOST_AUTO_TEST_SUITE(SafeFileWritesTestSuite)

BOOST_AUTO_TEST_CASE(archive_finish_replaces_the_old_archive_and_leaves_no_temporary_file) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QString path = dir.path() + "/book.cbz";
  writeBytes(path, "old archive");
  ComicArchiveWriter writer(ComicArchiveWriter::ZIP, path);
  QString error;
  writeOnePage(writer, &error);
  BOOST_CHECK_EQUAL(readBytes(path).toStdString(), "old archive");  // Still whole while writing.
  BOOST_REQUIRE_MESSAGE(writer.finish(&error), error.toStdString());

  BOOST_CHECK(readBytes(path) != QByteArray("old archive"));
  BOOST_CHECK_EQUAL(namesIn(dir.path()).size(), 1);
}

BOOST_AUTO_TEST_CASE(archive_abort_keeps_the_old_archive) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QString path = dir.path() + "/book.cbz";
  writeBytes(path, "old archive");
  ComicArchiveWriter writer(ComicArchiveWriter::ZIP, path);
  QString error;
  writeOnePage(writer, &error);
  writer.abort();

  BOOST_CHECK_EQUAL(readBytes(path).toStdString(), "old archive");
  BOOST_CHECK_EQUAL(namesIn(dir.path()).size(), 1);
}

BOOST_AUTO_TEST_CASE(archive_never_touches_a_file_that_happens_to_be_named_like_the_old_part_file) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QString path = dir.path() + "/book.cbz";
  writeBytes(path + ".part", "someone else's file");
  QString error;
  {
    ComicArchiveWriter writer(ComicArchiveWriter::ZIP, path);
    writeOnePage(writer, &error);
    BOOST_REQUIRE_MESSAGE(writer.finish(&error), error.toStdString());
  }
  BOOST_CHECK_EQUAL(readBytes(path + ".part").toStdString(), "someone else's file");
  {
    ComicArchiveWriter writer(ComicArchiveWriter::ZIP, path);
    writeOnePage(writer, &error);
    writer.abort();
  }
  BOOST_CHECK_EQUAL(readBytes(path + ".part").toStdString(), "someone else's file");
}

#ifdef Q_OS_WIN
BOOST_AUTO_TEST_CASE(archive_finish_that_cannot_replace_reports_it_and_keeps_the_old_archive) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QString path = dir.path() + "/book.cbz";
  writeBytes(path, "old archive");
  QString error;
  {
    ReplaceBlocker blocker(path);
    ComicArchiveWriter writer(ComicArchiveWriter::ZIP, path);
    writeOnePage(writer, &error);
    BOOST_CHECK(!writer.finish(&error));
    BOOST_CHECK(!error.isEmpty());
  }
  BOOST_CHECK_EQUAL(readBytes(path).toStdString(), "old archive");
  BOOST_CHECK_EQUAL(namesIn(dir.path()).size(), 1);
}
#endif

BOOST_AUTO_TEST_CASE(jpeg_that_cannot_be_encoded_leaves_the_old_file_as_it_was) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QString path = dir.path() + "/page.jpg";
  writeBytes(path, "old jpeg");
  // libjpeg refuses images wider than 65500 pixels, after the file used to be truncated.
  QImage tooWide(70000, 1, QImage::Format_RGB32);
  tooWide.fill(Qt::blue);
  QString error;
  BOOST_CHECK(!writeJpegFile(tooWide, path, JpegOptions(), &error));
  BOOST_CHECK(!error.isEmpty());

  BOOST_CHECK_EQUAL(readBytes(path).toStdString(), "old jpeg");
  BOOST_CHECK_EQUAL(namesIn(dir.path()).size(), 1);
}

BOOST_AUTO_TEST_CASE(jpeg_replaces_the_old_file_with_a_readable_image) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QString path = dir.path() + "/page.jpg";
  writeBytes(path, "old jpeg");
  QString error;
  BOOST_REQUIRE_MESSAGE(writeJpegFile(smallImage(), path, JpegOptions(), &error), error.toStdString());

  const QImage back(path);
  BOOST_CHECK_EQUAL(back.width(), 8);
  BOOST_CHECK_EQUAL(back.height(), 8);
  BOOST_CHECK_EQUAL(namesIn(dir.path()).size(), 1);
}

BOOST_AUTO_TEST_CASE(jpeg_into_a_missing_folder_reports_an_error) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  QString error;
  BOOST_CHECK(!writeJpegFile(smallImage(), dir.path() + "/missing/page.jpg", JpegOptions(), &error));
  BOOST_CHECK(!error.isEmpty());
}

BOOST_AUTO_TEST_CASE(a_writer_that_fails_after_writing_leaves_the_old_file_and_no_temporary_file) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QString path = dir.path() + "/kept.dat";
  writeBytes(path, "old data");

  const bool ok = core::Utils::writeFileAtomically(path, [](QIODevice& device) {
    device.write("half of the new data");
    return false;
  });
  BOOST_CHECK(!ok);
  BOOST_CHECK_EQUAL(readBytes(path).toStdString(), "old data");
  BOOST_CHECK_EQUAL(namesIn(dir.path()).size(), 1);
}

BOOST_AUTO_TEST_CASE(copy_with_an_unreadable_source_keeps_the_old_target) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QString target = dir.path() + "/cover.jpg";
  writeBytes(target, "old cover");

  BOOST_CHECK(!core::Utils::copyFileAtomically(dir.path() + "/no-such-cover.jpg", target));
  BOOST_CHECK_EQUAL(readBytes(target).toStdString(), "old cover");
  BOOST_CHECK_EQUAL(namesIn(dir.path()).size(), 1);
}

BOOST_AUTO_TEST_CASE(copy_replaces_the_old_target_with_the_whole_source) {
  QTemporaryDir dir;
  BOOST_REQUIRE(dir.isValid());
  const QString source = dir.path() + "/source.jpg";
  const QString target = dir.path() + "/cover.jpg";
  QByteArray big(3 * 1024 * 1024 + 17, 'x');  // More than one copy chunk.
  big[100] = 'y';
  writeBytes(source, big);
  writeBytes(target, "old cover");

  BOOST_REQUIRE(core::Utils::copyFileAtomically(source, target));
  BOOST_CHECK(readBytes(target) == big);
  BOOST_CHECK_EQUAL(namesIn(dir.path()).size(), 2);
}

// Batch workers create the same cache folder at the same moment; every one of them must be told it exists.
// QDir::mkpath() alone reported false to most of 16 threads that raced like this.
BOOST_AUTO_TEST_CASE(threads_creating_the_same_folder_at_once_all_succeed) {
  QTemporaryDir temp;
  BOOST_REQUIRE(temp.isValid());
  const int threadCount = 16;
  int failures = 0;
  for (int round = 0; round < 50; ++round) {
    const QString folder = temp.path() + QStringLiteral("/r%1/cache/speckles").arg(round);
    std::atomic<int> waiting{threadCount};
    std::vector<char> created(threadCount, 0);
    std::vector<std::thread> threads;
    for (int index = 0; index < threadCount; ++index) {
      threads.emplace_back([&, index] {
        --waiting;
        while (waiting > 0) {
          std::this_thread::yield();
        }
        created[index] = core::Utils::makePath(folder) ? 1 : 0;
      });
    }
    for (std::thread& thread : threads) {
      thread.join();
    }
    for (const char ok : created) {
      failures += ok ? 0 : 1;
    }
  }
  BOOST_CHECK_EQUAL(failures, 0);
}

BOOST_AUTO_TEST_CASE(make_path_reports_a_file_in_the_way) {
  QTemporaryDir temp;
  BOOST_REQUIRE(temp.isValid());
  const QString blocker = temp.path() + QStringLiteral("/cache");
  writeBytes(blocker, "not a folder");
  BOOST_CHECK(!core::Utils::makePath(blocker));
  BOOST_CHECK(!core::Utils::makePath(blocker + QStringLiteral("/speckles")));
  BOOST_CHECK(core::Utils::makePath(temp.path() + QStringLiteral("/a/b")));
}

// Relinking a moved project creates its missing output folder, but only inside a folder that exists.
BOOST_AUTO_TEST_CASE(relinking_creates_a_missing_output_folder_only_where_its_parent_exists) {
  QTemporaryDir temp;
  BOOST_REQUIRE(temp.isValid());
  const QString out = temp.path() + QStringLiteral("/out");
  BOOST_CHECK(core::Utils::canCreateOutputDir(out));
  BOOST_CHECK(core::Utils::maybeCreateOutputDir(out));
  BOOST_CHECK(QFileInfo(out).isDir());
  BOOST_CHECK(!core::Utils::canCreateOutputDir(out));
  BOOST_CHECK(core::Utils::maybeCreateOutputDir(out));

  const QString stray = temp.path() + QStringLiteral("/gone/out");
  BOOST_CHECK(!core::Utils::canCreateOutputDir(stray));
  BOOST_CHECK(!core::Utils::maybeCreateOutputDir(stray));
  BOOST_CHECK(!QFileInfo::exists(temp.path() + QStringLiteral("/gone")));
  BOOST_CHECK(!core::Utils::canCreateOutputDir(QString()));
}

BOOST_AUTO_TEST_SUITE_END()

}  // namespace Tests
