// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_CORE_PROJECTREADER_H_
#define SCANTAILOR_CORE_PROJECTREADER_H_

#include <QDomDocument>
#include <QDateTime>
#include "ComicBook.h"
#include <QString>
#include <Qt>
#include <memory>
#include <unordered_map>
#include <vector>

#include "ImageId.h"
#include "ImageInfo.h"
#include "ImageMetadata.h"
#include "PageId.h"
#include "SelectedPage.h"
#include "SkippedRecords.h"

class QDomElement;
class ProjectPages;
class FileNameDisambiguator;
class AbstractFilter;

class ProjectReader {
 public:
  using FilterPtr = std::shared_ptr<AbstractFilter>;

  explicit ProjectReader(const QDomDocument& doc, const QString& projectFilePath = QString());

  ~ProjectReader();

  void readFilterSettings(const std::vector<FilterPtr>& filters) const;

  // The file has at least one image and the sections that describe them. Records left out on the way are
  // counted in skippedRecords(): the project opens, but saving it would drop them.
  bool success() const { return (m_pages != nullptr); }

  const SkippedRecords& skippedRecords() const { return m_skipped; }

  const QString& outputDirectory() const { return m_outDir; }

  const QString& getVersion() const { return m_version; }

  /**
   * \brief Whether a file with this "version" attribute can be read.
   *
   * The one rule for project files and Default Params profiles: version 3 (ScanTailor
   * Advanced 1.0.x and 1.1.x) up to PROJECT_VERSION. Files are always written as PROJECT_VERSION.
   */
  static bool isVersionReadable(const QString& version);

  // STA_PROJECT_REVISION of the build that saved the file; 0 for files without one.
  int staRevision() const { return m_staRevision; }

  // VERSION of the STA build that saved the file; empty for files without one.
  const QString& savedByVersion() const { return m_savedByVersion; }

  // The file comes from a newer STA build whose additions this build would drop on saving.
  bool savedByNewerBuild() const;

  // When the project was begun, if the project file records it (STA 1.0.36 and later).
  const QDateTime& created() const { return m_created; }

  // Covers and settings of Tools > Create comic book file (defaults when the file has none).
  const comic::Settings& comicBook() const { return m_comicBook; }

  const std::shared_ptr<ProjectPages>& pages() const { return m_pages; }

  const SelectedPage& selectedPage() const { return m_selectedPage; }

  const std::shared_ptr<FileNameDisambiguator>& namingDisambiguator() const { return m_disambiguator; }

  ImageId imageId(int numericId) const;

  PageId pageId(int numericId) const;

 private:
  struct FileRecord {
    QString filePath;
    bool compatMultiPage;  // Backwards compatibility.

    FileRecord() : compatMultiPage(false) {}

    FileRecord(const QString& filePath, bool compatMultiPage) : filePath(filePath), compatMultiPage(compatMultiPage) {}
  };

  using DirMap = std::unordered_map<int, QString>;
  using FileMap = std::unordered_map<int, FileRecord>;
  using ImageMap = std::unordered_map<int, ImageInfo>;
  using PageMap = std::unordered_map<int, PageId>;

  void processDirectories(const QDomElement& dirsEl);

  void processFiles(const QDomElement& filesEl);

  void processImages(const QDomElement& imagesEl, Qt::LayoutDirection layoutDirection);

  ImageMetadata processImageMetadata(const QDomElement& imageEl);

  void processPages(const QDomElement& pagesEl);

  // Each returns false for a record that is damaged or points to one that is missing; the caller counts it.
  bool readDirectory(const QDomElement& el);
  bool readFile(const QDomElement& el);
  bool readImage(const QDomElement& el, std::vector<ImageInfo>& images);
  bool readPage(const QDomElement& el);

  QString getDirPath(int id) const;

  FileRecord getFileRecord(int id) const;

  QString expandFilePath(const QString& pathShorthand) const;

  ImageInfo getImageInfo(int id) const;

  QString resolvePath(const QString& path) const;

  QDomDocument m_doc;
  SkippedRecords m_skipped;
  QString m_projectDirPath;
  QString m_outDir;
  QString m_version;
  int m_staRevision = 0;
  QString m_savedByVersion;
  QDateTime m_created;
  comic::Settings m_comicBook;
  DirMap m_dirMap;
  FileMap m_fileMap;
  ImageMap m_imageMap;
  PageMap m_pageMap;
  SelectedPage m_selectedPage;
  std::shared_ptr<ProjectPages> m_pages;
  std::shared_ptr<FileNameDisambiguator> m_disambiguator;
};


#endif  // ifndef SCANTAILOR_CORE_PROJECTREADER_H_
