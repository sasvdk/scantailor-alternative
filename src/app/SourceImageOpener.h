// Use of this source code is governed by the GNU GPLv3 license in LICENSE.
#ifndef SCANTAILOR_SOURCE_IMAGE_OPENER_H_
#define SCANTAILOR_SOURCE_IMAGE_OPENER_H_
#include <QStringList>
#include <QUrl>
#include <functional>
#include <set>
#include "PageSequence.h"
namespace source_images {
bool openImage(const QUrl& file,
               const QString& editor,
               const std::function<bool(const QString&, const QStringList&)>& launch = {},
               const std::function<bool(const QUrl&)>& associated = {});
struct Selection {
  QStringList files;
  QStringList missing;
};
Selection collect(const PageSequence& order, const std::set<PageId>& selected);
struct Result {
  bool cancelled = false;
  QStringList failed;
};
Result dispatch(const QStringList& files,
                const std::function<bool(int)>& confirm,
                const std::function<bool(const QUrl&)>& open);
}  // namespace source_images
#endif
