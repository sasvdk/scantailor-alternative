// SPDX-License-Identifier: GPL-3.0-or-later

// What ProjectReader leaves out of a project file is counted, and a project opened with records left out
// is protected from being overwritten by accident. The project files here are frozen XML texts, not
// written by the current ProjectWriter, so a change of the writer cannot hide a change of the reader.

#include <AbstractRelinker.h>
#include <ComicBook.h>
#include <PartialProjectGuard.h>
#include <ProjectReader.h>
#include <RelinkablePath.h>
#include <SkippedRecords.h>

#include <QDir>
#include <QDomDocument>
#include <QTemporaryDir>
#include <boost/test/unit_test.hpp>

namespace Tests {
namespace {

QDomDocument documentOf(const QString& xml) {
  QDomDocument doc;
  BOOST_REQUIRE_MESSAGE(doc.setContent(xml), "the fixture is not XML");
  return doc;
}

// A complete project of one scan, as STA 1.0.99 and later write it.
const char* const kCompleteProject = R"(<?xml version="1.0"?>
<project version="4" staRevision="3" staVersion="1.0.100" outputDirectory="/p/out" layoutDirection="LTR">
 <directories>
  <directory id="1" path="/p/scans"/>
 </directories>
 <files>
  <file id="2" dirId="1" name="a.tif"/>
  <file id="3" dirId="1" name="b.tif"/>
 </files>
 <images>
  <image id="4" subPages="1" fileId="2" fileImage="0"><size width="100" height="200"/><dpi horizontal="300" vertical="300"/></image>
  <image id="5" subPages="1" fileId="3" fileImage="0"><size width="100" height="200"/><dpi horizontal="300" vertical="300"/></image>
 </images>
 <pages>
  <page id="6" imageId="4" subPage="single" selected="selected"/>
  <page id="7" imageId="5" subPage="single"/>
 </pages>
 <file-name-disambiguation/>
 <filters/>
</project>)";

// The same project as an old build saved it: no revision, no creation time, no disambiguation record, no
// filters section, and images without their size and resolution. All of these are optional.
const char* const kOlderProject = R"(<?xml version="1.0"?>
<project version="4" outputDirectory="/p/out">
 <directories><directory id="1" path="/p/scans"/></directories>
 <files><file id="2" dirId="1" name="a.tif"/></files>
 <images><image id="4" subPages="1" fileId="2" fileImage="0"/></images>
 <pages><page id="6" imageId="4" subPage="single"/></pages>
</project>)";

// One file in a directory that is not listed, an image of that file, a page of that image, and a page of an
// image that does not exist: four records that point nowhere.
const char* const kDamagedProject = R"(<?xml version="1.0"?>
<project version="4" staRevision="3" outputDirectory="/p/out">
 <directories><directory id="1" path="/p/scans"/></directories>
 <files>
  <file id="2" dirId="1" name="a.tif"/>
  <file id="3" dirId="99" name="lost.tif"/>
 </files>
 <images>
  <image id="4" subPages="1" fileId="2" fileImage="0"/>
  <image id="5" subPages="1" fileId="3" fileImage="0"/>
 </images>
 <pages>
  <page id="6" imageId="4" subPage="single"/>
  <page id="7" imageId="5" subPage="single"/>
  <page id="8" imageId="9999" subPage="single"/>
 </pages>
</project>)";

class MovingRelinker : public AbstractRelinker {
 public:
  MovingRelinker(const QString& from, const QString& to) : m_from(from), m_to(to) {}

  QString substitutionPathFor(const RelinkablePath& path) const override {
    const QString& normalized = path.normalizedPath();
    if (normalized == m_from) {
      return m_to;
    }
    if (normalized.startsWith(m_from + QLatin1Char('/'))) {
      return m_to + normalized.mid(m_from.size());
    }
    return normalized;
  }

 private:
  QString m_from;
  QString m_to;
};

}  // namespace

BOOST_AUTO_TEST_SUITE(ProjectLoadReportTestSuite)

BOOST_AUTO_TEST_CASE(a_complete_project_skips_nothing) {
  const ProjectReader reader(documentOf(kCompleteProject));
  BOOST_REQUIRE(reader.success());
  BOOST_CHECK_EQUAL(reader.skippedRecords().total(), 0);
  BOOST_CHECK(!reader.skippedRecords().any());
  BOOST_CHECK(reader.skippedRecords().logText().isEmpty());
}

BOOST_AUTO_TEST_CASE(an_older_project_without_its_optional_elements_skips_nothing) {
  const ProjectReader reader(documentOf(kOlderProject));
  BOOST_REQUIRE(reader.success());
  BOOST_CHECK_EQUAL(reader.skippedRecords().total(), 0);
}

BOOST_AUTO_TEST_CASE(records_that_point_nowhere_are_counted_by_kind_and_the_rest_still_opens) {
  const ProjectReader reader(documentOf(kDamagedProject));
  BOOST_REQUIRE(reader.success());
  const SkippedRecords& skipped = reader.skippedRecords();
  BOOST_CHECK_EQUAL(skipped.count(SkippedRecords::Directory), 0);
  BOOST_CHECK_EQUAL(skipped.count(SkippedRecords::File), 1);
  BOOST_CHECK_EQUAL(skipped.count(SkippedRecords::Image), 1);
  BOOST_CHECK_EQUAL(skipped.count(SkippedRecords::Page), 2);
  BOOST_CHECK_EQUAL(skipped.total(), 4);
  BOOST_CHECK_EQUAL(skipped.logText().toStdString(), "1 file record, 1 image record, 2 page records");
}

BOOST_AUTO_TEST_CASE(a_directory_without_a_path_is_counted) {
  QString xml = QString::fromLatin1(kOlderProject);
  xml.replace(QStringLiteral("<directories><directory id=\"1\" path=\"/p/scans\"/></directories>"),
              QStringLiteral("<directories><directory id=\"1\" path=\"/p/scans\"/><directory id=\"7\" path=\"\"/>"
                             "<directory id=\"x\" path=\"/p/x\"/></directories>"));
  const ProjectReader reader(documentOf(xml));
  BOOST_REQUIRE(reader.success());
  BOOST_CHECK_EQUAL(reader.skippedRecords().count(SkippedRecords::Directory), 2);
  BOOST_CHECK_EQUAL(reader.skippedRecords().total(), 2);
}

BOOST_AUTO_TEST_CASE(a_project_without_its_pages_section_is_counted_but_still_opens) {
  QString xml = QString::fromLatin1(kOlderProject);
  xml.replace(QStringLiteral("<pages><page id=\"6\" imageId=\"4\" subPage=\"single\"/></pages>"), QString());
  const ProjectReader reader(documentOf(xml));
  BOOST_REQUIRE(reader.success());
  BOOST_CHECK_EQUAL(reader.skippedRecords().count(SkippedRecords::MissingSection), 1);
}

BOOST_AUTO_TEST_CASE(a_guard_protects_only_the_file_that_was_opened_partly) {
  PartialProjectGuard guard;
  BOOST_CHECK(!guard.active());
  BOOST_CHECK(!guard.blocksAutosave("/p/book.ScanTailor"));

  guard.protect("/p/book.ScanTailor", 4);
  BOOST_CHECK(guard.active());
  BOOST_CHECK_EQUAL(guard.skippedRecords(), 4);
  BOOST_CHECK(guard.blocksAutosave("/p/book.ScanTailor"));
  BOOST_CHECK(guard.needsOverwriteConfirmation("/p/book.ScanTailor"));
  BOOST_CHECK(guard.needsOverwriteConfirmation("/p/sub/../book.ScanTailor"));
  // Save As to another path needs no question.
  BOOST_CHECK(!guard.needsOverwriteConfirmation("/p/book copy.ScanTailor"));
  BOOST_CHECK(!guard.blocksAutosave("/p/book copy.ScanTailor"));
  BOOST_CHECK(!guard.needsOverwriteConfirmation(QString()));
#ifdef Q_OS_WIN
  BOOST_CHECK(guard.needsOverwriteConfirmation("/P/BOOK.scantailor"));
#endif
}

BOOST_AUTO_TEST_CASE(confirming_the_overwrite_lifts_the_guard) {
  PartialProjectGuard guard;
  guard.protect("/p/book.ScanTailor", 2);
  guard.release();
  BOOST_CHECK(!guard.active());
  BOOST_CHECK(!guard.blocksAutosave("/p/book.ScanTailor"));
  BOOST_CHECK(!guard.needsOverwriteConfirmation("/p/book.ScanTailor"));
}

BOOST_AUTO_TEST_CASE(a_project_with_nothing_skipped_is_not_guarded) {
  PartialProjectGuard guard;
  guard.protect("/p/book.ScanTailor", 3);
  guard.protect("/p/other.ScanTailor", 0);  // The next project that is opened.
  BOOST_CHECK(!guard.active());
  BOOST_CHECK(!guard.needsOverwriteConfirmation("/p/book.ScanTailor"));
  guard.protect(QString(), 5);  // A project without a file has nothing to overwrite.
  BOOST_CHECK(!guard.active());
}

BOOST_AUTO_TEST_CASE(comic_paths_follow_a_relinking) {
  comic::Settings settings;
  settings.covers[comic::FC] = "/old/covers/front.jpg";
  settings.covers[comic::BC] = "/elsewhere/back.jpg";
  settings.folder = "/old/comics";
  comic::relinkPaths(settings, MovingRelinker("/old", "/new"));

  BOOST_CHECK_EQUAL(settings.covers[comic::FC].toStdString(), "/new/covers/front.jpg");
  BOOST_CHECK_EQUAL(settings.covers[comic::BC].toStdString(), "/elsewhere/back.jpg");
  BOOST_CHECK(settings.covers[comic::IFC].isEmpty());  // An empty slot stays empty.
  BOOST_CHECK_EQUAL(settings.folder.toStdString(), "/new/comics");
}

BOOST_AUTO_TEST_CASE(a_path_the_relinker_does_not_move_keeps_its_spelling) {
  comic::Settings settings;
  settings.covers[comic::FC] = "C:\\scans\\front.jpg";
  const comic::Settings before = settings;
  comic::relinkPaths(settings, MovingRelinker("/old", "/new"));
  BOOST_CHECK(settings == before);
}

BOOST_AUTO_TEST_SUITE_END()

}  // namespace Tests
