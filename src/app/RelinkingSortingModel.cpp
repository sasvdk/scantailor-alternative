// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "RelinkingSortingModel.h"

#include "RelinkingModel.h"

RelinkingSortingModel::RelinkingSortingModel(QObject* parent) : QSortFilterProxyModel(parent) {
  setDynamicSortFilter(true);
  sort(0);
}

bool RelinkingSortingModel::lessThan(const QModelIndex& left, const QModelIndex& right) const {
  const int leftStatus = left.data(RelinkingModel::UncommittedStatusRole).toInt();
  const int rightStatus = right.data(RelinkingModel::UncommittedStatusRole).toInt();
  // Missing items go first, then the ones still being checked; found ones and an output folder that will be
  // created sort together by path.
  const auto rank = [](const int status) {
    return status == RelinkingModel::Missing ? 0 : status == RelinkingModel::StatusUpdatePending ? 1 : 2;
  };
  if (rank(leftStatus) != rank(rightStatus)) {
    return rank(leftStatus) < rank(rightStatus);
  }

  const int leftType = left.data(RelinkingModel::TypeRole).toInt();
  const int rightType = right.data(RelinkingModel::TypeRole).toInt();
  const QString leftPath(left.data(RelinkingModel::UncommittedPathRole).toString());
  const QString rightPath(right.data(RelinkingModel::UncommittedPathRole).toString());

  if (leftType != rightType) {
    // Directories go above their siblings.
    const QString leftDir(leftPath.left(leftPath.lastIndexOf(QChar('/'))));
    const QString rightDir(rightPath.left(rightPath.lastIndexOf(QChar('/'))));
    if (leftDir == rightDir) {
      return leftType == RelinkablePath::Dir;
    }
  }

  // The last resort is lexicographical ordering.
  return leftPath < rightPath;
}  // RelinkingSortingModel::lessThan
