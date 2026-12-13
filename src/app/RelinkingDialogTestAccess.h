// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_RELINKINGDIALOGTESTACCESS_H_
#define SCANTAILOR_APP_RELINKINGDIALOGTESTACCESS_H_

// Included only by check programs. The one definition of RelinkingDialog::TestAccess.
// The list view and the summary label have object names: use scenario::child<QListView>(dialog, "listView")
// and scenario::child<QLabel>(dialog, "relinkSummary").

#include "RelinkingDialog.h"

class RelinkingDialog::TestAccess {
 public:
  // Files and folders found missing so far.
  static int missingCount(const RelinkingDialog& dialog) { return dialog.m_model.missingCount(); }

  // What a click on a folder in the path bar does: every entry under \p from goes under \p to, and the change is
  // kept (the dialog keeps it when the selection moves on).
  static void relinkFolder(RelinkingDialog& dialog, const QString& from, const QString& to) {
    dialog.m_model.replacePrefix(from, to, RelinkablePath::Dir);
    dialog.m_model.commitChanges();
  }
};

#endif  // SCANTAILOR_APP_RELINKINGDIALOGTESTACCESS_H_
