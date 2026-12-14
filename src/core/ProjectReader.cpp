// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "ProjectReader.h"

#include <QDir>
#include <QFileInfo>
#include <algorithm>
#include <boost/bind/bind.hpp>

#include "AbstractFilter.h"
#include "FileNameDisambiguator.h"
#include "ProjectPages.h"
#include "XmlUnmarshaller.h"
#include "version.h"

ProjectReader::ProjectReader(const QDomDocument& doc, const QString& projectFilePath)
    : m_doc(doc), m_disambiguator(std::make_shared<FileNameDisambiguator>()) {
  if (!projectFilePath.isEmpty()) {
    m_projectDirPath = QFileInfo(projectFilePath).absolutePath();
  }

  QDomElement projectEl(m_doc.documentElement());

  m_version = projectEl.attribute("version");
  if (!isVersionReadable(m_version)) {
    return;
  }
  // A file without these attributes was saved before STA 1.0.99 and counts as revision 0.
  m_staRevision = std::max(0, projectEl.attribute("staRevision").toInt());
  m_savedByVersion = projectEl.attribute("staVersion");

  m_outDir = resolvePath(projectEl.attribute("outputDirectory"));
  m_created = QDateTime::fromString(projectEl.attribute("created"), Qt::ISODate);
  m_comicBook = comic::Settings::fromXml(projectEl.namedItem("comic-book").toElement(),
                                         [this](const QString& path) { return resolvePath(path); });

  Qt::LayoutDirection layoutDirection = Qt::LeftToRight;
  if (projectEl.attribute("layoutDirection") == "RTL") {
    layoutDirection = Qt::RightToLeft;
  }

  const QDomElement dirsEl(projectEl.namedItem("directories").toElement());
  if (dirsEl.isNull()) {
    return;
  }
  processDirectories(dirsEl);

  const QDomElement filesEl(projectEl.namedItem("files").toElement());
  if (filesEl.isNull()) {
    return;
  }
  processFiles(filesEl);

  const QDomElement imagesEl(projectEl.namedItem("images").toElement());
  if (imagesEl.isNull()) {
    return;
  }
  processImages(imagesEl, layoutDirection);

  const QDomElement pagesEl(projectEl.namedItem("pages").toElement());
  if (pagesEl.isNull()) {
    // Without it no page setting of the filters can be matched to a page.
    m_skipped.note(SkippedRecords::MissingSection);
    return;
  }
  processPages(pagesEl);
  // Load naming disambiguator.  This needs to be done after processing pages.
  const QDomElement disambigEl(projectEl.namedItem("file-name-disambiguation").toElement());
  m_disambiguator = std::make_shared<FileNameDisambiguator>(
      disambigEl, boost::bind(&ProjectReader::expandFilePath, this, boost::placeholders::_1));
}

ProjectReader::~ProjectReader() = default;

bool ProjectReader::isVersionReadable(const QString& version) {
  // Version 3 files (ScanTailor Advanced 1.0.x and 1.1.x) differ from version 4 only in
  // elements and attributes that have defaults when they are missing.
  const int oldestReadableVersion = 3;
  bool isNumber = false;
  const int value = version.toInt(&isNumber);
  return isNumber && (value >= oldestReadableVersion) && (value <= PROJECT_VERSION);
}

bool ProjectReader::savedByNewerBuild() const {
  return m_staRevision > STA_PROJECT_REVISION;
}

QString ProjectReader::resolvePath(const QString& path) const {
  if (path.isEmpty()) {
    return path;
  }
  if (m_projectDirPath.isEmpty() || QDir::isAbsolutePath(path)) {
    return path;
  }
  return QDir(m_projectDirPath).absoluteFilePath(path);
}

void ProjectReader::readFilterSettings(const std::vector<FilterPtr>& filters) const {
  QDomElement projectEl(m_doc.documentElement());
  QDomElement filtersEl(projectEl.namedItem("filters").toElement());

  auto it(filters.begin());
  const auto end(filters.end());
  for (; it != end; ++it) {
    (*it)->loadSettings(*this, filtersEl);
  }
}

void ProjectReader::processDirectories(const QDomElement& dirsEl) {
  const QString dirTagName("directory");

  QDomNode node(dirsEl.firstChild());
  for (; !node.isNull(); node = node.nextSibling()) {
    if (!node.isElement()) {
      continue;
    }
    if (node.nodeName() != dirTagName) {
      continue;
    }
    if (!readDirectory(node.toElement())) {
      m_skipped.note(SkippedRecords::Directory);
    }
  }
}

bool ProjectReader::readDirectory(const QDomElement& el) {
  bool ok = true;
  const int id = el.attribute("id").toInt(&ok);
  if (!ok) {
    return false;
  }

  QString path(el.attribute("path"));
  if (path.isEmpty()) {
    return false;
  }
  path = resolvePath(path);

  m_dirMap.insert(DirMap::value_type(id, path));
  return true;
}

void ProjectReader::processFiles(const QDomElement& filesEl) {
  const QString fileTagName("file");

  QDomNode node(filesEl.firstChild());
  for (; !node.isNull(); node = node.nextSibling()) {
    if (!node.isElement()) {
      continue;
    }
    if (node.nodeName() != fileTagName) {
      continue;
    }
    if (!readFile(node.toElement())) {
      m_skipped.note(SkippedRecords::File);
    }
  }
}  // ProjectReader::processFiles

bool ProjectReader::readFile(const QDomElement& el) {
  bool ok = true;
  const int id = el.attribute("id").toInt(&ok);
  if (!ok) {
    return false;
  }
  const int dirId = el.attribute("dirId").toInt(&ok);
  if (!ok) {
    return false;
  }

  const QString name(el.attribute("name"));
  if (name.isEmpty()) {
    return false;
  }

  const QString dirPath(getDirPath(dirId));
  if (dirPath.isEmpty()) {
    return false;
  }

  // Backwards compatibility.
  const bool compatMultiPage = (el.attribute("multiPage") == "1");

  const QString filePath(QDir(dirPath).filePath(name));
  const FileRecord rec(filePath, compatMultiPage);
  m_fileMap.insert(FileMap::value_type(id, rec));
  return true;
}

void ProjectReader::processImages(const QDomElement& imagesEl, const Qt::LayoutDirection layoutDirection) {
  const QString imageTagName("image");

  std::vector<ImageInfo> images;

  QDomNode node(imagesEl.firstChild());
  for (; !node.isNull(); node = node.nextSibling()) {
    if (!node.isElement()) {
      continue;
    }
    if (node.nodeName() != imageTagName) {
      continue;
    }
    if (!readImage(node.toElement(), images)) {
      m_skipped.note(SkippedRecords::Image);
    }
  }

  if (!images.empty()) {
    m_pages = std::make_shared<ProjectPages>(images, layoutDirection);
  }
}  // ProjectReader::processImages

bool ProjectReader::readImage(const QDomElement& el, std::vector<ImageInfo>& images) {
  bool ok = true;
  const int id = el.attribute("id").toInt(&ok);
  if (!ok) {
    return false;
  }
  const int subPages = el.attribute("subPages").toInt(&ok);
  if (!ok) {
    return false;
  }
  const int fileId = el.attribute("fileId").toInt(&ok);
  if (!ok) {
    return false;
  }
  const int fileImage = el.attribute("fileImage").toInt(&ok);
  if (!ok) {
    return false;
  }

  const QString removed(el.attribute("removed"));
  const bool leftHalfRemoved = (removed == "L");
  const bool rightHalfRemoved = (removed == "R");

  const FileRecord fileRecord(getFileRecord(fileId));
  if (fileRecord.filePath.isEmpty()) {
    return false;
  }
  const ImageId imageId(fileRecord.filePath, fileImage + int(fileRecord.compatMultiPage));
  const ImageMetadata metadata(processImageMetadata(el));
  const ImageInfo imageInfo(imageId, metadata, subPages, leftHalfRemoved, rightHalfRemoved);

  images.push_back(imageInfo);
  m_imageMap.insert(ImageMap::value_type(id, imageInfo));
  return true;
}

ImageMetadata ProjectReader::processImageMetadata(const QDomElement& imageEl) {
  QSize size;
  Dpi dpi;

  const QDomElement sizeEl(imageEl.namedItem("size").toElement());
  if (!sizeEl.isNull()) {
    size = XmlUnmarshaller::size(sizeEl);
  }
  const QDomElement dpiEl(imageEl.namedItem("dpi").toElement());
  if (!dpiEl.isNull()) {
    dpi = Dpi(dpiEl);
  }
  return ImageMetadata(size, dpi);
}

void ProjectReader::processPages(const QDomElement& pagesEl) {
  const QString pageTagName("page");

  QDomNode node(pagesEl.firstChild());
  for (; !node.isNull(); node = node.nextSibling()) {
    if (!node.isElement()) {
      continue;
    }
    if (node.nodeName() != pageTagName) {
      continue;
    }
    if (!readPage(node.toElement())) {
      m_skipped.note(SkippedRecords::Page);
    }
  }
}  // ProjectReader::processPages

bool ProjectReader::readPage(const QDomElement& el) {
  bool ok = true;

  const int id = el.attribute("id").toInt(&ok);
  if (!ok) {
    return false;
  }

  const int imageId = el.attribute("imageId").toInt(&ok);
  if (!ok) {
    return false;
  }

  const PageId::SubPage subPage = PageId::subPageFromString(el.attribute("subPage"), &ok);
  if (!ok) {
    return false;
  }

  const ImageInfo image(getImageInfo(imageId));
  if (image.id().filePath().isEmpty()) {
    return false;
  }

  const PageId pageId(image.id(), subPage);
  m_pageMap.insert(PageMap::value_type(id, pageId));

  if (el.attribute("selected") == "selected") {
    m_selectedPage.set(pageId, PAGE_VIEW);
  }
  return true;
}

QString ProjectReader::getDirPath(const int id) const {
  const auto it(m_dirMap.find(id));
  if (it != m_dirMap.end()) {
    return it->second;
  }
  return QString();
}

ProjectReader::FileRecord ProjectReader::getFileRecord(int id) const {
  const auto it(m_fileMap.find(id));
  if (it != m_fileMap.end()) {
    return it->second;
  }
  return FileRecord();
}

QString ProjectReader::expandFilePath(const QString& pathShorthand) const {
  bool ok = false;
  const int fileId = pathShorthand.toInt(&ok);
  if (!ok) {
    return QString();
  }
  return getFileRecord(fileId).filePath;
}

ImageInfo ProjectReader::getImageInfo(int id) const {
  auto it(m_imageMap.find(id));
  if (it != m_imageMap.end()) {
    return it->second;
  }
  return ImageInfo();
}

ImageId ProjectReader::imageId(const int numericId) const {
  auto it(m_imageMap.find(numericId));
  if (it != m_imageMap.end()) {
    return it->second.id();
  }
  return ImageId();
}

PageId ProjectReader::pageId(int numericId) const {
  auto it(m_pageMap.find(numericId));
  if (it != m_pageMap.end()) {
    return it->second;
  }
  return PageId();
}
