// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_PROJECTINFOLOGIC_H_
#define SCANTAILOR_CORE_PROJECTINFOLOGIC_H_

#include <QCoreApplication>
#include <QString>
#include <QStringList>
#include <functional>
#include <vector>

#include "PageFailure.h"
#include "PageId.h"
#include "PageProblems.h"

// The decisions and texts of the Project info window that need no widget: what the status line says, how the
// failed pages are grouped, what each reason means and how wide the parts of a progress bar are.
class ProjectInfoLogic {
  Q_DECLARE_TR_FUNCTIONS(ProjectInfoLogic)
 public:
  enum class Severity { Normal, Warning, Error };

  struct TextPart {
    QString text;
    Severity severity = Severity::Normal;
  };

  // How many pages are up to date, not up to date and failed. A failed page is counted as failed only: its output
  // is not up to date either, but saying so twice would not add up.
  struct OutputCounts {
    int pages = 0;
    int current = 0;
    int stale = 0;
    int failed = 0;
    bool known = false;  // false: the output check could not run, only the pages with a file are known
  };

  // current < 0: not known. failedPages: pages with a recorded failure.
  static OutputCounts outputCounts(int pages, int current, int failedPages);

  // The line under the title: only what needs attention, or that nothing does.
  static std::vector<TextPart> statusParts(const OutputCounts& counts, bool hasProjectFile, bool unsaved);

  // The count beside the Output progress bar: "112 / 112", or "106 / 112 · 3 not up to date · 3 failed".
  // \p exported is shown when the up-to-date test did not run.
  static std::vector<TextPart> outputRowParts(const OutputCounts& counts, int exported);

  // Pixel widths of the parts of a bar \p width pixels wide. A part with pages is at least one pixel wide, and the
  // parts fill the bar only when every page is in one of them.
  struct BarWidths {
    int current = 0;
    int stale = 0;
    int failed = 0;
  };
  static BarWidths barWidths(int total, int current, int stale, int failed, int width);

  // Above this many failed pages the list shows one row per reason.
  static constexpr int kGroupAbove = 10;
  // Page names shown in a group row.
  static constexpr int kGroupNamesShown = 3;

  struct ProblemRow {
    PageFailureReason reason = PageFailureReason::None;
    bool grouped = false;
    std::vector<PageProblem> pages;  // one page, or the pages of the group in project order
  };
  static std::vector<ProblemRow> groupProblems(const std::vector<PageProblem>& problems);

  enum class Fix { None, Relink, ChooseBackground, OpenFillZones, OpenFolder };
  // The first thing to try for a failure. A paper background that is named but missing on disk is relinked; one
  // that is not set, or is there but cannot be read, is chosen again.
  static Fix fixFor(const PageFailure& failure);
  // True when the Project Info warning about missing backgrounds or scans can offer Relink…
  static bool warningOffersRelink(const QStringList& missingScans, const QStringList& backgroundsToShow);

  // In plain words, for the list and for Copy all.
  static QString reasonText(PageFailureReason reason);
  // The file name, with (L) or (R) for a page of a split scan.
  static QString pageName(const PageId& page);
  // The gray second line: the stage, then the detail when there is one.
  static QString detailLine(const QString& stageName, const QString& detail);
  // A text that starts a field on its own ("today 17:56" as the Last saved value) begins with a capital letter;
  // in the middle of a sentence it keeps the translation's case. Languages without case are left as they are.
  static QString asFieldStart(const QString& text);
  // The detail as the window shows it: a file path becomes its file name (the full path goes in the tooltip).
  static QString shortDetail(const QString& detail);
  // The missing background files that no failed page names already, so the window does not say it twice.
  static QStringList backgroundsNotListed(const QStringList& missingNames, const std::vector<PageProblem>& problems);
  // "3 pages: a.tif, b.tif, c.tif, ..." for a group row. \p decorate turns a page name into what is shown for it
  // (the window makes it a link); the default shows the plain name.
  using NameDecorator = std::function<QString(const PageProblem& problem, const QString& name)>;
  static QString groupPagesText(const ProblemRow& row, const NameDecorator& decorate = NameDecorator());
  static QString keptFilesText(int count);

  // The stage a failure is opened at: Fill Zones failures in the Fill Zones tab of Output.
  static bool opensFillZones(PageFailureReason reason);
};

#endif
