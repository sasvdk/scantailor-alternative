// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_PARTIALPROJECTPROMPT_H_
#define SCANTAILOR_APP_PARTIALPROJECTPROMPT_H_

#include <QCoreApplication>

class QWidget;

// The question before a project that was opened with records left out is saved over its own file.
class PartialProjectPrompt {
  Q_DECLARE_TR_FUNCTIONS(PartialProjectPrompt)

 public:
  enum class Choice { Overwrite, SaveAs, Cancel };

  static Choice ask(QWidget* parent, int skippedRecords);

  PartialProjectPrompt() = delete;
};

#endif  // SCANTAILOR_APP_PARTIALPROJECTPROMPT_H_
