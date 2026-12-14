// SPDX-License-Identifier: GPL-3.0-or-later
#include "FileChooserIcons.h"

#include <core/IconProvider.h>

#include <QFileDialog>
#include <QFileInfo>

namespace file_chooser {
PlainIconProvider::PlainIconProvider()
    : m_file(IconProvider::getInstance().getIcon("file")), m_folder(IconProvider::getInstance().getIcon("folder")) {}

QIcon PlainIconProvider::icon(const IconType type) const {
  return type == File ? m_file : m_folder;
}

QIcon PlainIconProvider::icon(const QFileInfo& info) const {
  // Drives and folders both get the folder icon.
  return info.isDir() || info.isRoot() ? m_folder : m_file;
}

PlainIconProvider* plainIcons() {
  static PlainIconProvider provider;
  return &provider;
}

void usePlainIcons(QFileDialog& dialog) {
  dialog.setOption(QFileDialog::DontUseNativeDialog);
  dialog.setIconProvider(plainIcons());
}
}  // namespace file_chooser
