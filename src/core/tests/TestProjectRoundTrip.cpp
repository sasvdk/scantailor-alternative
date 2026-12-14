// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

// The project file is written by ProjectWriter and read back by ProjectReader without a window.
// What this leaves out: the real filters (their option widgets need a QApplication), so a small
// stand-in stage with the real deskew::Settings and deskew::Params carries the stage settings.

#include <AbstractFilter.h>
#include <AbstractRelinker.h>
#include <FileNameDisambiguator.h>
#include <ImageId.h>
#include <ImageInfo.h>
#include <OutputFileNameGenerator.h>
#include <PageId.h>
#include <PageInfo.h>
#include <PageSequence.h>
#include <ProjectPages.h>
#include <ProjectReader.h>
#include <ProjectWriter.h>
#include <SelectedPage.h>
#include <filters/deskew/Params.h>
#include <filters/deskew/Settings.h>
#include <version.h>

#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QTemporaryDir>
#include <boost/test/unit_test.hpp>
#include <memory>
#include <vector>

namespace Tests {
namespace {

// Writes and reads the deskew settings the way deskew::Filter does, minus the widgets.
class StubDeskewStage : public AbstractFilter {
 public:
  QString getName() const override { return QStringLiteral("stub deskew"); }

  PageView getView() const override { return PAGE_VIEW; }

  void performRelinking(const AbstractRelinker&) override {}

  void preUpdateUI(FilterUiInterface*, const PageInfo&) override {}

  void loadDefaultSettings(const PageInfo&) override {}

  QDomElement saveSettings(const ProjectWriter& writer, QDomDocument& doc) const override {
    QDomElement stageEl(doc.createElement("deskew"));
    stageEl.setAttribute("algoContentBased", settings.algoContentBased() ? "1" : "0");
    writer.enumPages([&](const PageId& pageId, int numericId) {
      const std::unique_ptr<deskew::Params> params = settings.getPageParams(pageId);
      if (!params) {
        return;
      }
      QDomElement pageEl(doc.createElement("page"));
      pageEl.setAttribute("id", numericId);
      pageEl.appendChild(params->toXml(doc, "params"));
      stageEl.appendChild(pageEl);
    });
    return stageEl;
  }

  void loadSettings(const ProjectReader& reader, const QDomElement& filtersEl) override {
    settings.clear();
    const QDomElement stageEl = filtersEl.namedItem("deskew").toElement();
    settings.setAlgoContentBased(stageEl.attribute("algoContentBased", "1") != "0");
    for (QDomElement pageEl = stageEl.firstChildElement("page"); !pageEl.isNull();
         pageEl = pageEl.nextSiblingElement("page")) {
      const PageId pageId = reader.pageId(pageEl.attribute("id").toInt());
      if (pageId.isNull()) {
        continue;
      }
      settings.setPageParams(pageId, deskew::Params(pageEl.namedItem("params").toElement()));
    }
  }

  deskew::Settings settings;
};

struct ProjectFixture {
  QTemporaryDir dir;
  QString projectPath;
  QString outDir;
  std::vector<ImageInfo> images;
  std::shared_ptr<ProjectPages> pages;
  std::shared_ptr<FileNameDisambiguator> disambiguator = std::make_shared<FileNameDisambiguator>();

  ProjectFixture() {
    BOOST_REQUIRE(dir.isValid());
    const QString root = dir.path();
    projectPath = root + "/project.ScanTailor";
    outDir = root + "/out";
    const ImageMetadata metadata(QSize(1200, 1800), Dpi(300, 300));
    // One plain page, one spread that is split in two, one spread whose left half is removed.
    images.emplace_back(ImageId(root + "/scans/a/page.tif"), metadata, 1, false, false);
    images.emplace_back(ImageId(root + "/scans/b/page.tif"), metadata, 2, false, false);
    images.emplace_back(ImageId(root + "/scans/b/other.tif"), metadata, 1, true, false);
    pages = std::make_shared<ProjectPages>(images, Qt::RightToLeft);
    // Two files named page.tif in different folders get labels so output names stay apart.
    for (const ImageInfo& image : images) {
      disambiguator->registerFile(image.id().filePath());
    }
  }

  PageSequence sequence() const { return pages->toPageSequence(PAGE_VIEW); }

  bool save(const std::vector<std::shared_ptr<AbstractFilter>>& stages, const PageId& selected) const {
    const OutputFileNameGenerator names(disambiguator, outDir, Qt::RightToLeft);
    const ProjectWriter writer(pages, SelectedPage(selected, PAGE_VIEW), names);
    return writer.write(projectPath, stages);
  }

  bool load(QDomDocument& doc) const {
    QFile file(projectPath);
    return file.open(QIODevice::ReadOnly) && doc.setContent(&file);
  }
};

QString cleaned(const QString& path) {
  return QDir::cleanPath(path);
}

}  // namespace

BOOST_AUTO_TEST_SUITE(ProjectRoundTripTestSuite)

BOOST_AUTO_TEST_CASE(pages_stage_settings_and_revision_survive_a_round_trip) {
  ProjectFixture fixture;
  const PageSequence original = fixture.sequence();
  BOOST_REQUIRE_GT(original.numPages(), size_t(3));

  auto stage = std::make_shared<StubDeskewStage>();
  const PageId secondPage = original.pageAt(size_t(1)).id();
  stage->settings.setAlgoContentBased(false);
  stage->settings.setPageParams(secondPage, deskew::Params(1.25, deskew::Dependencies(), MODE_MANUAL));
  const std::vector<std::shared_ptr<AbstractFilter>> stages{stage};

  BOOST_REQUIRE(fixture.save(stages, secondPage));
  QDomDocument doc;
  BOOST_REQUIRE(fixture.load(doc));
  const ProjectReader reader(doc, fixture.projectPath);
  BOOST_REQUIRE(reader.success());

  // Pages: same order, same ids, same metadata and sub-page layout.
  const PageSequence restored = reader.pages()->toPageSequence(PAGE_VIEW);
  BOOST_REQUIRE_EQUAL(restored.numPages(), original.numPages());
  for (size_t index = 0; index < original.numPages(); ++index) {
    const PageInfo& before = original.pageAt(index);
    const PageInfo& after = restored.pageAt(index);
    BOOST_CHECK_EQUAL(cleaned(after.id().imageId().filePath()).toStdString(),
                      cleaned(before.id().imageId().filePath()).toStdString());
    BOOST_CHECK(after.id().subPage() == before.id().subPage());
    BOOST_CHECK(after.metadata() == before.metadata());
    BOOST_CHECK_EQUAL(after.imageSubPages(), before.imageSubPages());
    BOOST_CHECK_EQUAL(after.leftHalfRemoved(), before.leftHalfRemoved());
    BOOST_CHECK_EQUAL(after.rightHalfRemoved(), before.rightHalfRemoved());
  }

  // Project-level state.
  BOOST_CHECK(reader.pages()->layoutDirection() == Qt::RightToLeft);
  BOOST_CHECK_EQUAL(cleaned(reader.outputDirectory()).toStdString(), cleaned(fixture.outDir).toStdString());
  BOOST_CHECK(reader.selectedPage().get(PAGE_VIEW) == restored.pageAt(size_t(1)).id());
  BOOST_CHECK_EQUAL(reader.staRevision(), STA_PROJECT_REVISION);
  BOOST_CHECK_EQUAL(reader.savedByVersion().toStdString(), std::string(VERSION));
  BOOST_CHECK(!reader.savedByNewerBuild());

  // File name labels (two files called page.tif) keep their values.
  for (const ImageInfo& image : fixture.images) {
    const QString& path = image.id().filePath();
    BOOST_CHECK_EQUAL(reader.namingDisambiguator()->getLabel(path), fixture.disambiguator->getLabel(path));
  }

  // Stage settings: a stage loads the same values back, and only for the page that had them.
  auto loaded = std::make_shared<StubDeskewStage>();
  const std::vector<std::shared_ptr<AbstractFilter>> loadedStages{loaded};
  reader.readFilterSettings(loadedStages);
  BOOST_CHECK(!loaded->settings.algoContentBased());
  const std::unique_ptr<deskew::Params> params = loaded->settings.getPageParams(restored.pageAt(size_t(1)).id());
  BOOST_REQUIRE(params);
  BOOST_CHECK_CLOSE(params->deskewAngle(), 1.25, 1e-6);
  BOOST_CHECK(params->mode() == MODE_MANUAL);
  BOOST_CHECK(!loaded->settings.getPageParams(restored.pageAt(size_t(0)).id()));
}

BOOST_AUTO_TEST_CASE(a_file_from_a_newer_build_is_recognized) {
  ProjectFixture fixture;
  BOOST_REQUIRE(fixture.save({}, fixture.sequence().pageAt(size_t(0)).id()));
  QDomDocument doc;
  BOOST_REQUIRE(fixture.load(doc));
  doc.documentElement().setAttribute("staRevision", STA_PROJECT_REVISION + 1);

  const ProjectReader reader(doc, fixture.projectPath);
  BOOST_REQUIRE(reader.success());
  BOOST_CHECK(reader.savedByNewerBuild());
}

BOOST_AUTO_TEST_CASE(a_file_without_revision_attributes_counts_as_revision_zero) {
  ProjectFixture fixture;
  BOOST_REQUIRE(fixture.save({}, fixture.sequence().pageAt(size_t(0)).id()));
  QDomDocument doc;
  BOOST_REQUIRE(fixture.load(doc));
  doc.documentElement().removeAttribute("staRevision");
  doc.documentElement().removeAttribute("staVersion");

  const ProjectReader reader(doc, fixture.projectPath);
  BOOST_REQUIRE(reader.success());
  BOOST_CHECK_EQUAL(reader.staRevision(), 0);
  BOOST_CHECK(reader.savedByVersion().isEmpty());
  BOOST_CHECK(!reader.savedByNewerBuild());
}

BOOST_AUTO_TEST_CASE(a_project_with_another_format_version_is_refused) {
  ProjectFixture fixture;
  BOOST_REQUIRE(fixture.save({}, fixture.sequence().pageAt(size_t(0)).id()));
  QDomDocument doc;
  BOOST_REQUIRE(fixture.load(doc));
  doc.documentElement().setAttribute("version", PROJECT_VERSION + 1);

  const ProjectReader reader(doc, fixture.projectPath);
  BOOST_CHECK(!reader.success());
}

BOOST_AUTO_TEST_CASE(format_versions_3_and_4_are_readable) {
  BOOST_CHECK_EQUAL(PROJECT_VERSION, 4);
  BOOST_CHECK(ProjectReader::isVersionReadable("4"));
  // ScanTailor Advanced 1.0.x and 1.1.x.
  BOOST_CHECK(ProjectReader::isVersionReadable("3"));
  BOOST_CHECK(!ProjectReader::isVersionReadable("2"));
  BOOST_CHECK(!ProjectReader::isVersionReadable("5"));
  BOOST_CHECK(!ProjectReader::isVersionReadable("0"));
  BOOST_CHECK(!ProjectReader::isVersionReadable("-3"));
  BOOST_CHECK(!ProjectReader::isVersionReadable(QString()));
  BOOST_CHECK(!ProjectReader::isVersionReadable(""));
  BOOST_CHECK(!ProjectReader::isVersionReadable("abc"));
  BOOST_CHECK(!ProjectReader::isVersionReadable("3.5"));
  BOOST_CHECK(!ProjectReader::isVersionReadable("4x"));
}

BOOST_AUTO_TEST_CASE(a_version_3_project_opens) {
  ProjectFixture fixture;
  BOOST_REQUIRE(fixture.save({}, fixture.sequence().pageAt(size_t(0)).id()));
  QDomDocument doc;
  BOOST_REQUIRE(fixture.load(doc));
  // As ScanTailor Advanced 1.1.x wrote it: version 3, nothing of STA's own.
  doc.documentElement().setAttribute("version", 3);
  doc.documentElement().removeAttribute("staRevision");
  doc.documentElement().removeAttribute("staVersion");

  const ProjectReader reader(doc, fixture.projectPath);
  BOOST_REQUIRE(reader.success());
  BOOST_CHECK_EQUAL(reader.getVersion().toStdString(), "3");
  BOOST_CHECK_EQUAL(reader.pages()->numImages(), int(fixture.images.size()));
  BOOST_CHECK(!reader.savedByNewerBuild());
  BOOST_CHECK(!reader.skippedRecords().any());
}

BOOST_AUTO_TEST_CASE(a_minimal_version_3_project_opens) {
  QDomDocument doc;
  BOOST_REQUIRE(doc.setContent(
      QString("<project layoutDirection=\"LTR\" outputDirectory=\"/out\" version=\"3\">"
              "<directories><directory id=\"1\" path=\"/in\"/></directories>"
              "<files><file id=\"2\" dirId=\"1\" name=\"a.tif\"/></files>"
              "<images><image id=\"3\" fileId=\"2\" fileImage=\"0\" subPages=\"1\">"
              "<size width=\"100\" height=\"200\"/><dpi horizontal=\"300\" vertical=\"300\"/></image></images>"
              "<pages><page id=\"4\" imageId=\"3\" subPage=\"single\" selected=\"selected\"/></pages>"
              "<file-name-disambiguation/><filters/></project>")));

  const ProjectReader reader(doc);
  BOOST_REQUIRE(reader.success());
  BOOST_CHECK(reader.outputDirectory() == QString("/out"));
  BOOST_CHECK_EQUAL(reader.pages()->numImages(), 1);
}

BOOST_AUTO_TEST_CASE(a_version_2_project_is_refused) {
  ProjectFixture fixture;
  BOOST_REQUIRE(fixture.save({}, fixture.sequence().pageAt(size_t(0)).id()));
  QDomDocument doc;
  BOOST_REQUIRE(fixture.load(doc));
  doc.documentElement().setAttribute("version", 2);

  const ProjectReader reader(doc, fixture.projectPath);
  BOOST_CHECK(!reader.success());
}

BOOST_AUTO_TEST_CASE(writing_replaces_the_file_as_a_whole) {
  ProjectFixture fixture;
  const PageId first = fixture.sequence().pageAt(size_t(0)).id();
  BOOST_REQUIRE(fixture.save({}, first));
  BOOST_REQUIRE(fixture.save({}, first));
  // writeFileAtomically works through a temporary file; none may be left next to the project.
  const QStringList files = QDir(fixture.dir.path()).entryList(QDir::Files);
  BOOST_CHECK_EQUAL(files.size(), 1);
}

BOOST_AUTO_TEST_SUITE_END()

}  // namespace Tests
