// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_FILECHOOSERICONS_H_
#define SCANTAILOR_APP_FILECHOOSERICONS_H_

#include <QAbstractFileIconProvider>
#include <QIcon>

class QFileDialog;

namespace file_chooser {
// File and folder icons for STA's own (non-native) file choosers that never ask Windows.
// Windows file icons come from Explorer add-ons, which load into STA. One of them (SageThumbs)
// deadlocks while it loads: it waits for STA's main thread, which waits for the icon, and the
// chooser froze for good. These icons are STA's own, made once on the GUI thread, because Qt
// also asks for icons from its file-gathering thread.
class PlainIconProvider : public QAbstractFileIconProvider {
 public:
  PlainIconProvider();

  QIcon icon(IconType type) const override;

  QIcon icon(const QFileInfo& info) const override;

 private:
  QIcon m_file;
  QIcon m_folder;
};

// The one provider all of STA's own file choosers use. It lives as long as the program.
// The first call must come from the GUI thread.
PlainIconProvider* plainIcons();

// Makes \p dialog STA's own chooser with plain icons. Call it before the dialog is shown.
void usePlainIcons(QFileDialog& dialog);
}  // namespace file_chooser

#endif  // SCANTAILOR_APP_FILECHOOSERICONS_H_
