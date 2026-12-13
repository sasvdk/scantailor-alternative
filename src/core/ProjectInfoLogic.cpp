// SPDX-License-Identifier: GPL-3.0-or-later
#include "ProjectInfoLogic.h"

#include <QFileInfo>
#include <QLocale>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <map>

ProjectInfoLogic::OutputCounts ProjectInfoLogic::outputCounts(const int pages,
                                                              const int current,
                                                              const int failedPages) {
  OutputCounts counts;
  counts.pages = std::max(0, pages);
  counts.known = current >= 0;
  if (!counts.known) {
    counts.failed = std::clamp(failedPages, 0, counts.pages);
    return counts;
  }
  counts.current = std::min(current, counts.pages);
  const int notCurrent = counts.pages - counts.current;
  counts.failed = std::clamp(failedPages, 0, notCurrent);
  counts.stale = notCurrent - counts.failed;
  return counts;
}

std::vector<ProjectInfoLogic::TextPart> ProjectInfoLogic::statusParts(const OutputCounts& counts,
                                                                      const bool hasProjectFile,
                                                                      const bool unsaved) {
  std::vector<TextPart> parts;
  if (unsaved && hasProjectFile) {
    parts.push_back({tr("Unsaved changes"), Severity::Warning});
  }
  if (counts.failed > 0) {
    parts.push_back({tr("%n page(s) failed", nullptr, counts.failed), Severity::Error});
  }
  if (counts.stale > 0) {
    parts.push_back({tr("%n not up to date", nullptr, counts.stale), Severity::Warning});
  }
  if (!parts.empty()) {
    return parts;
  }
  parts.push_back(
      {counts.known ? tr("All %n page(s) up to date", nullptr, counts.pages) : tr("%n page(s)", nullptr, counts.pages),
       Severity::Normal});
  if (!hasProjectFile) {
    parts.push_back({tr("not saved yet"), Severity::Normal});
  }
  return parts;
}

std::vector<ProjectInfoLogic::TextPart> ProjectInfoLogic::outputRowParts(const OutputCounts& counts,
                                                                         const int exported) {
  std::vector<TextPart> parts;
  const int done = counts.known ? counts.current : exported;
  parts.push_back({QStringLiteral("%1 / %2").arg(done).arg(counts.pages), Severity::Normal});
  if (counts.stale > 0) {
    parts.push_back({tr("%n not up to date", nullptr, counts.stale), Severity::Warning});
  }
  if (counts.failed > 0) {
    parts.push_back({tr("%n failed", nullptr, counts.failed), Severity::Error});
  }
  return parts;
}

ProjectInfoLogic::BarWidths ProjectInfoLogic::barWidths(const int total,
                                                        const int current,
                                                        const int stale,
                                                        const int failed,
                                                        const int width) {
  if (total <= 0 || width <= 0) {
    return BarWidths();
  }
  const int currentPages = std::clamp(current, 0, total);
  const int stalePages = std::clamp(stale, 0, total - currentPages);
  const int failedPages = std::clamp(failed, 0, total - currentPages - stalePages);
  auto scaled
      = [&](const int pages) { return pages <= 0 ? 0 : std::max(1, int(std::lround(double(pages) * width / total))); };
  BarWidths widths{scaled(currentPages), scaled(stalePages), scaled(failedPages)};
  const bool everyPageInAPart = currentPages + stalePages + failedPages == total;
  const int limit = everyPageInAPart ? width : width - 1;
  auto widest = [&widths]() -> int& {
    int* largest = &widths.current;
    if (widths.stale > *largest)
      largest = &widths.stale;
    if (widths.failed > *largest)
      largest = &widths.failed;
    return *largest;
  };
  // Rounding can overshoot, or leave a gap at the end of a bar that is meant to be full.
  while (widths.current + widths.stale + widths.failed > limit && widest() > 1) {
    --widest();
  }
  if (everyPageInAPart && widths.current + widths.stale + widths.failed < width) {
    widest() += width - (widths.current + widths.stale + widths.failed);
  }
  return widths;
}

std::vector<ProjectInfoLogic::ProblemRow> ProjectInfoLogic::groupProblems(const std::vector<PageProblem>& problems) {
  std::vector<ProblemRow> rows;
  if (problems.size() <= size_t(kGroupAbove)) {
    for (const PageProblem& problem : problems) {
      rows.push_back({problem.failure.reason, false, {problem}});
    }
    return rows;
  }
  std::map<PageFailureReason, ProblemRow> byReason;
  for (const PageProblem& problem : problems) {
    ProblemRow& row = byReason[problem.failure.reason];
    row.reason = problem.failure.reason;
    row.grouped = true;
    row.pages.push_back(problem);
  }
  for (auto& entry : byReason) {
    rows.push_back(std::move(entry.second));
  }
  return rows;
}

ProjectInfoLogic::Fix ProjectInfoLogic::fixFor(const PageFailure& failure) {
  switch (failure.reason) {
    case PageFailureReason::ScanMissing:
      return Fix::Relink;
    case PageFailureReason::PaperBackgroundMissing:
      // A file that is named but not there has most likely moved, and the Relink window can find it. No file named,
      // or one that is there but unreadable, needs another background.
      return !failure.detail.isEmpty() && !QFileInfo::exists(failure.detail) ? Fix::Relink : Fix::ChooseBackground;
    case PageFailureReason::TextureFill:
      return Fix::OpenFillZones;
    case PageFailureReason::WriteFailed:
      return Fix::OpenFolder;
    case PageFailureReason::Unexpected:
    case PageFailureReason::None:
      break;
  }
  return Fix::None;
}

bool ProjectInfoLogic::warningOffersRelink(const QStringList& missingScans, const QStringList& backgroundsToShow) {
  return !missingScans.isEmpty() || !backgroundsToShow.isEmpty();
}

bool ProjectInfoLogic::opensFillZones(const PageFailureReason reason) {
  return reason == PageFailureReason::TextureFill;
}

QString ProjectInfoLogic::reasonText(const PageFailureReason reason) {
  switch (reason) {
    case PageFailureReason::ScanMissing:
      return tr("The scan is missing or cannot be read");
    case PageFailureReason::PaperBackgroundMissing:
      return tr("The paper background image is missing");
    case PageFailureReason::TextureFill:
      return tr("A texture fill failed");
    case PageFailureReason::WriteFailed:
      return tr("The output could not be written");
    case PageFailureReason::Unexpected:
      return tr("Processing stopped because of an error");
    case PageFailureReason::None:
      break;
  }
  return QString();
}

QString ProjectInfoLogic::pageName(const PageId& page) {
  QString name = QFileInfo(page.imageId().filePath()).fileName();
  if (page.imageId().isMultiPageFile()) {
    name += QStringLiteral(" [%1]").arg(page.imageId().page());
  }
  switch (page.subPage()) {
    case PageId::LEFT_PAGE:
      name += tr(" (L)");
      break;
    case PageId::RIGHT_PAGE:
      name += tr(" (R)");
      break;
    case PageId::SINGLE_PAGE:
      break;
  }
  return name;
}

QString ProjectInfoLogic::detailLine(const QString& stageName, const QString& detail) {
  return detail.isEmpty() ? stageName : stageName + QStringLiteral(" · ") + detail;
}

QString ProjectInfoLogic::asFieldStart(const QString& text) {
  if (text.isEmpty()) {
    return text;
  }
  // QLocale-aware upper case of the first character only; the rest of the text keeps its case.
  return QLocale().toUpper(text.left(1)) + text.mid(1);
}

QString ProjectInfoLogic::shortDetail(const QString& detail) {
  const QString name = QFileInfo(detail).fileName();
  return name.isEmpty() ? detail : name;
}

QStringList ProjectInfoLogic::backgroundsNotListed(const QStringList& missingNames,
                                                   const std::vector<PageProblem>& problems) {
  QStringList listed;
  for (const PageProblem& problem : problems) {
    if (problem.failure.reason == PageFailureReason::PaperBackgroundMissing) {
      listed << QFileInfo(problem.failure.detail).fileName();
    }
  }
  QStringList rest;
  for (const QString& name : missingNames) {
    if (!listed.contains(name, Qt::CaseInsensitive)) {
      rest << name;
    }
  }
  return rest;
}

QString ProjectInfoLogic::groupPagesText(const ProblemRow& row, const NameDecorator& decorate) {
  QStringList names;
  const int shown = std::min<int>(kGroupNamesShown, int(row.pages.size()));
  for (int index = 0; index < shown; ++index) {
    const PageProblem& problem = row.pages[size_t(index)];
    const QString name = pageName(problem.page);
    names << (decorate ? decorate(problem, name) : name);
  }
  QString list = names.join(QStringLiteral(", "));
  if (int(row.pages.size()) > shown) {
    list += QStringLiteral(", …");
  }
  return tr("%n page(s): %1", nullptr, int(row.pages.size())).arg(list);
}

QString ProjectInfoLogic::keptFilesText(const int count) {
  return tr("%n file(s) in the output folder were kept because STA did not write them.", nullptr, count);
}
