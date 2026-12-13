// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

// The path logic behind "Fix project": path normalization, listing the paths a project uses, and
// applying a substitution to pages, file name labels and the output folder. The relinking dialog
// itself (RelinkingModel, in the app library) is a widget model and is not covered here; these
// tests use a plain prefix-replacing AbstractRelinker in its place.

#include <AbstractRelinker.h>
#include <FileNameDisambiguator.h>
#include <ImageInfo.h>
#include <OutputFileNameGenerator.h>
#include <PageSequence.h>
#include <ProjectPages.h>
#include <RelinkablePath.h>
#include <VirtualFunction.h>

#include <QString>
#include <QStringList>
#include <boost/test/unit_test.hpp>
#include <memory>
#include <vector>

namespace Tests {
namespace {

// Moves everything under one folder to another, the way a user relinks a moved scan folder.
class PrefixRelinker : public AbstractRelinker {
 public:
  PrefixRelinker(const QString& fromPrefix, const QString& toPrefix) : m_from(fromPrefix), m_to(toPrefix) {}

  QString substitutionPathFor(const RelinkablePath& origPath) const override {
    const QString& path = origPath.normalizedPath();
    if (path == m_from) {
      return m_to;
    }
    if (path.startsWith(m_from + QLatin1Char('/'))) {
      return m_to + path.mid(m_from.size());
    }
    return path;
  }

 private:
  QString m_from;
  QString m_to;
};

std::shared_ptr<ProjectPages> makePages(const QStringList& paths) {
  std::vector<ImageInfo> images;
  for (const QString& path : paths) {
    images.emplace_back(ImageId(path), ImageMetadata(QSize(100, 100), Dpi(300, 300)), 1, false, false);
  }
  return std::make_shared<ProjectPages>(images, Qt::LeftToRight);
}

QStringList listedPaths(const ProjectPages& pages) {
  QStringList paths;
  auto collect = [&paths](const RelinkablePath& path) { paths << path.normalizedPath(); };
  const ProxyFunction<decltype(collect), void, const RelinkablePath&> sink(collect);
  pages.listRelinkablePaths(sink);
  return paths;
}

}  // namespace

BOOST_AUTO_TEST_SUITE(RelinkingTestSuite)

BOOST_AUTO_TEST_CASE(normalize_unifies_slashes_and_removes_redundant_parts) {
  BOOST_CHECK_EQUAL(RelinkablePath::normalize("/a/b/c").toStdString(), "/a/b/c");
  BOOST_CHECK_EQUAL(RelinkablePath::normalize("/a//b/./c/").toStdString(), "/a/b/c");
  BOOST_CHECK_EQUAL(RelinkablePath::normalize("/a/b/../c").toStdString(), "/a/c");
  BOOST_CHECK_EQUAL(RelinkablePath::normalize("a\\b\\c").toStdString(), "a/b/c");
}

BOOST_AUTO_TEST_CASE(normalize_fails_on_a_parent_step_with_nothing_above) {
  BOOST_CHECK(RelinkablePath::normalize("../a").isEmpty());
  BOOST_CHECK(RelinkablePath::normalize("/..").isEmpty());
  BOOST_CHECK(RelinkablePath::normalize("/a/../..").isEmpty());
}

BOOST_AUTO_TEST_CASE(relinkable_path_keeps_its_type_and_normalizes_on_construction) {
  const RelinkablePath file("/a//b/./c.tif", RelinkablePath::File);
  BOOST_CHECK_EQUAL(file.normalizedPath().toStdString(), "/a/b/c.tif");
  BOOST_CHECK(file.type() == RelinkablePath::File);
  BOOST_CHECK(RelinkablePath("/a/b/", RelinkablePath::Dir).type() == RelinkablePath::Dir);
}

BOOST_AUTO_TEST_CASE(a_project_lists_the_path_of_every_image) {
  const auto pages = makePages({"/scans/one/a.tif", "/scans/two/b.tif"});
  const QStringList paths = listedPaths(*pages);
  BOOST_CHECK_EQUAL(paths.size(), 2);
  BOOST_CHECK(paths.contains("/scans/one/a.tif"));
  BOOST_CHECK(paths.contains("/scans/two/b.tif"));
}

BOOST_AUTO_TEST_CASE(relinking_moves_only_the_images_under_the_old_folder) {
  const auto pages = makePages({"/scans/one/a.tif", "/scans/one/b.tif", "/scans/two/c.tif"});
  pages->performRelinking(PrefixRelinker("/scans/one", "/moved/new"));

  const QStringList paths = listedPaths(*pages);
  BOOST_CHECK(paths.contains("/moved/new/a.tif"));
  BOOST_CHECK(paths.contains("/moved/new/b.tif"));
  BOOST_CHECK(paths.contains("/scans/two/c.tif"));
  BOOST_CHECK(!paths.contains("/scans/one/a.tif"));
}

BOOST_AUTO_TEST_CASE(relinking_keeps_the_page_order) {
  const auto pages = makePages({"/scans/one/a.tif", "/scans/one/b.tif", "/scans/one/c.tif"});
  pages->performRelinking(PrefixRelinker("/scans/one", "/elsewhere"));

  const PageSequence sequence = pages->toPageSequence(PAGE_VIEW);
  BOOST_REQUIRE_EQUAL(sequence.numPages(), size_t(3));
  BOOST_CHECK_EQUAL(sequence.pageAt(size_t(0)).id().imageId().filePath().toStdString(), "/elsewhere/a.tif");
  BOOST_CHECK_EQUAL(sequence.pageAt(size_t(1)).id().imageId().filePath().toStdString(), "/elsewhere/b.tif");
  BOOST_CHECK_EQUAL(sequence.pageAt(size_t(2)).id().imageId().filePath().toStdString(), "/elsewhere/c.tif");
}

BOOST_AUTO_TEST_CASE(relinking_a_path_that_does_not_match_changes_nothing) {
  const auto pages = makePages({"/scans/one/a.tif"});
  pages->performRelinking(PrefixRelinker("/other", "/moved"));
  BOOST_CHECK_EQUAL(listedPaths(*pages).value(0).toStdString(), "/scans/one/a.tif");
}

BOOST_AUTO_TEST_CASE(file_name_labels_follow_their_files_to_the_new_folder) {
  auto disambiguator = std::make_shared<FileNameDisambiguator>();
  disambiguator->registerFile("/scans/one/page.tif");
  const int labelOfSecond = disambiguator->registerFile("/scans/two/page.tif");
  BOOST_REQUIRE_NE(labelOfSecond, 0);

  disambiguator->performRelinking(PrefixRelinker("/scans/two", "/moved"));

  BOOST_CHECK_EQUAL(disambiguator->getLabel("/moved/page.tif"), labelOfSecond);
  BOOST_CHECK_EQUAL(disambiguator->getLabel("/scans/one/page.tif"), 0);
}

BOOST_AUTO_TEST_CASE(the_output_folder_is_relinked_with_the_project) {
  OutputFileNameGenerator names(std::make_shared<FileNameDisambiguator>(), "/scans/out", Qt::LeftToRight);
  names.performRelinking(PrefixRelinker("/scans", "/moved"));
  BOOST_CHECK_EQUAL(names.outDir().toStdString(), "/moved/out");
}

BOOST_AUTO_TEST_SUITE_END()

}  // namespace Tests
