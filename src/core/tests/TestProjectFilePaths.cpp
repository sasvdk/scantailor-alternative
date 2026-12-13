// SPDX-License-Identifier: GPL-3.0-or-later

// The files the Relink window lists besides scans and the output folder: paper backgrounds, comic covers and the
// comic folder. Each path once, nothing for values that are not set.

#include <ComicBook.h>
#include <ImageId.h>
#include <PageId.h>
#include <ProjectFilePaths.h>
#include <filters/output/ColorParams.h>
#include <filters/output/PaperTextureOptions.h>
#include <filters/output/Settings.h>

#include <QString>
#include <QStringList>
#include <boost/test/unit_test.hpp>
#include <vector>

namespace Tests {
namespace {

PageId pageNamed(const char* file) {
  return PageId(ImageId(QString::fromLatin1(file)));
}

// A page whose Color to grayscale settings name these backgrounds, the way an older project stores them.
void setPageBackgrounds(output::Settings& settings, const char* file, const QString& first, const QString& second) {
  output::ColorParams color;
  auto common = color.colorCommonOptions();
  output::PaperTextureOptions texture;
  texture.first = first;
  texture.second = second;
  common.setPaperTexture(texture);
  color.setColorCommonOptions(common);
  settings.setColorParams(pageNamed(file), color);
}

QStringList listed(const output::Settings& settings, const comic::Settings& comicSettings) {
  QStringList paths;
  for (const RelinkablePath& path : otherRelinkablePaths(settings, comicSettings)) {
    paths << path.normalizedPath() + (path.type() == RelinkablePath::Dir ? "/" : "");
  }
  return paths;
}

}  // namespace

BOOST_AUTO_TEST_SUITE(ProjectFilePathsTestSuite)

BOOST_AUTO_TEST_CASE(a_project_without_backgrounds_or_covers_lists_nothing) {
  output::Settings settings;
  BOOST_CHECK(otherRelinkablePaths(settings, comic::Settings()).empty());
}

BOOST_AUTO_TEST_CASE(project_backgrounds_are_listed_and_empty_ones_skipped) {
  output::Settings settings;
  output::PaperTextureOptions backgrounds;
  backgrounds.first = "C:/paper/cream.psd";
  settings.setProjectBackgrounds(backgrounds);
  BOOST_CHECK(listed(settings, comic::Settings()) == QStringList{"C:/paper/cream.psd"});
  BOOST_CHECK(settings.backgroundFiles() == QStringList{"C:/paper/cream.psd"});
}

BOOST_AUTO_TEST_CASE(per_page_backgrounds_are_listed_once_however_many_pages_use_them) {
  output::Settings settings;
  setPageBackgrounds(settings, "a.tif", "C:/paper/odd.psd", "C:/paper/even.psd");
  setPageBackgrounds(settings, "b.tif", "C:/paper/odd.psd", "C:/paper/even.psd");
  setPageBackgrounds(settings, "c.tif", "C:/paper/odd.psd", QString());
  BOOST_CHECK(settings.backgroundFiles() == (QStringList{"C:/paper/even.psd", "C:/paper/odd.psd"}));
}

BOOST_AUTO_TEST_CASE(once_the_project_has_backgrounds_they_replace_the_per_page_paths) {
  output::Settings settings;
  setPageBackgrounds(settings, "a.tif", "C:/old/paper.psd", QString());
  output::PaperTextureOptions backgrounds;
  backgrounds.first = "C:/new/paper.psd";
  settings.setProjectBackgrounds(backgrounds);
  BOOST_CHECK(settings.backgroundFiles() == QStringList{"C:/new/paper.psd"});
}

BOOST_AUTO_TEST_CASE(covers_and_the_comic_folder_are_listed_without_the_empty_slots) {
  output::Settings settings;
  comic::Settings comicSettings;
  comicSettings.covers[comic::FC] = "C:/covers/front.jpg";
  comicSettings.covers[comic::BC] = "C:/covers/back.jpg";
  comicSettings.folder = "C:/comics";
  BOOST_CHECK(listed(settings, comicSettings)
              == (QStringList{"C:/covers/front.jpg", "C:/covers/back.jpg", "C:/comics/"}));
}

BOOST_AUTO_TEST_CASE(a_file_used_twice_is_one_entry_even_when_spelled_differently) {
  output::Settings settings;
  output::PaperTextureOptions backgrounds;
  backgrounds.first = "C:/paper/cream.psd";
  settings.setProjectBackgrounds(backgrounds);
  comic::Settings comicSettings;
  comicSettings.covers[comic::FC] = "C:\\paper\\cream.psd";
  comicSettings.covers[comic::IFC] = "C:/paper/cream.psd";
  BOOST_CHECK(listed(settings, comicSettings) == QStringList{"C:/paper/cream.psd"});
}

BOOST_AUTO_TEST_SUITE_END()

}  // namespace Tests
