// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_CORE_UTILS_H_
#define SCANTAILOR_CORE_UTILS_H_

#include <QObject>
#include <QString>
#include <functional>
#include <map>
#include <unordered_map>

#include "ThumbnailPixmapCache.h"

class QIODevice;

namespace core {
class Utils {
 public:
  template <typename K, typename V, typename Comp, typename Alloc>
  static typename std::map<K, V, Comp, Alloc>::iterator mapSetValue(std::map<K, V, Comp, Alloc>& map,
                                                                    const K& key,
                                                                    const V& val);

  template <typename K, typename V, typename Hash, typename Pred, typename Alloc>
  static typename std::unordered_map<K, V, Hash, Pred, Alloc>::iterator
  mapSetValue(std::unordered_map<K, V, Hash, Pred, Alloc>& map, const K& key, const V& val);

  template <typename T>
  static T castOrFindChild(QObject* object);

  /**
   * \brief If \p outputDir exists, creates a "cache" subdirectory under it.
   *
   * The idea is to prevent creating a bogus directory structure when loading
   * a project created on another machine.
   */
  static void maybeCreateCacheDir(const QString& outputDir);

  /**
   * True when the output folder \p outputDir is missing but the folder it belongs in exists, so relinking
   * can create it. A folder whose parent is missing too is not created: that path is most likely
   * wrong (a project from another PC), and creating it would leave stray folders.
   */
  static bool canCreateOutputDir(const QString& outputDir);

  /** Creates \p outputDir when canCreateOutputDir() says so. True when the folder exists afterwards. */
  static bool maybeCreateOutputDir(const QString& outputDir);

  static QString outputDirToThumbDir(const QString& outputDir);

  static std::shared_ptr<ThumbnailPixmapCache> createThumbnailCache(const QString& outputDir);

  /**
   * Unlike QFile::rename(), this one overwrites existing files.
   */
  static bool overwritingRename(const QString& from, const QString& to);

  /**
   * \brief Writes a file through a temporary file in the same folder that replaces
   *        \p filePath only after \p write succeeded and every byte reached the disk.
   *
   * After any failure, the previous file is left as it was and no temporary file stays
   * behind. \p write may close the device; the commit happens afterwards. When only the
   * final replace fails (on Windows, while another handle has the file open), the whole
   * write is repeated a few times over about 1.5 seconds before giving up.
   */
  static bool writeFileAtomically(const QString& filePath, const std::function<bool(QIODevice&)>& write);

  /**
   * \brief Copies \p sourcePath to \p targetPath through writeFileAtomically(): an existing
   *        target is replaced only by a complete copy, and stays as it was when the copy fails
   *        (for example because the source cannot be read).
   */
  static bool copyFileAtomically(const QString& sourcePath, const QString& targetPath);

  /**
   * \brief Creates \p dirPath and any missing parents; true when the folder exists afterwards.
   *
   * QDir::mkpath() returns false when another thread creates the same folder at the same
   * moment, although the folder is there. Batch workers create the cache folders together.
   * A failure is retried for up to 75 ms before it is reported.
   */
  static bool makePath(const QString& dirPath);

  /**
   * \brief Generate rich text, complete with headers and stuff,
   *        for a clickable link.
   *
   * \param label The text to show as a link.
   * \param target A URL or something else.  If the link will
   *        be used in a QLable, this string will be passed
   *        to QLabel::linkActivated(const QString&).
   * \return The resulting reach text.
   */
  static QString richTextForLink(const QString& label, const QString& target = QString(QChar('#')));

  static QString qssConvertPxToEm(const QString& stylesheet, double base, int precise);

  /**
   * \brief A file or folder size for display: "?" when unknown (negative), "0 KB" when empty,
   *        otherwise KB, MB (no decimal from 100 MB up) or GB.
   */
  static QString formatFileSize(qint64 bytes);

  Utils() = delete;
};


template <typename K, typename V, typename Comp, typename Alloc>
typename std::map<K, V, Comp, Alloc>::iterator Utils::mapSetValue(std::map<K, V, Comp, Alloc>& map,
                                                                  const K& key,
                                                                  const V& val) {
  const auto it(map.lower_bound(key));
  if ((it == map.end()) || map.key_comp()(key, it->first)) {
    return map.insert(it, typename std::map<K, V, Comp, Alloc>::value_type(key, val));
  } else {
    it->second = val;
    return it;
  }
}

template <typename K, typename V, typename Hash, typename Pred, typename Alloc>
typename std::unordered_map<K, V, Hash, Pred, Alloc>::iterator
Utils::mapSetValue(std::unordered_map<K, V, Hash, Pred, Alloc>& map, const K& key, const V& val) {
  const auto it(map.find(key));
  if (it == map.end()) {
    return map.insert(it, typename std::unordered_map<K, V, Hash, Pred, Alloc>::value_type(key, val));
  } else {
    it->second = val;
    return it;
  }
}

template <typename T>
T Utils::castOrFindChild(QObject* object) {
  if (!object) {
    return nullptr;
  }

  if (auto result = dynamic_cast<T>(object)) {
    return result;
  } else {
    for (QObject* child : object->children()) {
      if ((result = castOrFindChild<T>(child))) {
        return result;
      }
    }
  }
  return nullptr;
}
}  // namespace core

#endif  // ifndef SCANTAILOR_CORE_UTILS_H_
