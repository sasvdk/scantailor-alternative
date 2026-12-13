#include "ProjectInfoDialog.h"

#include "Accent.h"
#include "ColorSchemeManager.h"
#include "ProjectInfoLogic.h"
#include "SegmentBar.h"
#include "ShowInExplorer.h"
#include "Utils.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QStorageInfo>
#include <QThread>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace {
const int kLabelWidth = 130;
const int kOutputStage = 5;  // index of the Output stage

qint64 folderBytes(const QString& path, bool recursive, const QStringList& nameFilters = {}) {
  qint64 total = 0;
  if (path.isEmpty() || !QFileInfo(path).isDir()) {
    return 0;
  }
  QDirIterator it(path, nameFilters, QDir::Files | QDir::NoDotAndDotDot,
                  recursive ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);
  while (it.hasNext()) {
    it.next();
    total += it.fileInfo().size();
  }
  return total;
}

QString describeDay(const QDateTime& when) {
  const QDate today = QDate::currentDate();
  const QString time = QLocale().toString(when.time(), QLocale::ShortFormat);
  if (when.date() == today)
    return ProjectInfoDialog::tr("today %1").arg(time);
  if (when.date() == today.addDays(-1))
    return ProjectInfoDialog::tr("yesterday %1").arg(time);
  return QLocale().toString(when.date(), QLocale::ShortFormat) + QLatin1Char(' ') + time;
}

QString joinCounts(const QMap<QString, int>& counts) {
  // Largest first: "126 Color to grayscale · 2 Color".
  QList<QPair<int, QString>> items;
  for (auto it = counts.cbegin(); it != counts.cend(); ++it)
    items.append({it.value(), it.key()});
  std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  QStringList parts;
  for (const auto& item : items)
    parts << QStringLiteral("%1 %2").arg(item.first).arg(item.second);
  return parts.join(QStringLiteral(" · "));
}

// Small line icons, drawn in the text colour so they follow the colour scheme.
QIcon lineIcon(const QColor& color, bool folder) {
  QPixmap pixmap(QSize(32, 32));
  pixmap.fill(Qt::transparent);
  QPainter p(&pixmap);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(2, 2);
  p.setPen(QPen(color, 1.3));
  p.setBrush(Qt::NoBrush);
  if (folder) {
    QPainterPath path;
    path.moveTo(1.5, 4.5);
    path.lineTo(1.5, 12.5);
    path.lineTo(14.5, 12.5);
    path.lineTo(14.5, 5.5);
    path.lineTo(8, 5.5);
    path.lineTo(6.5, 3.5);
    path.lineTo(1.5, 3.5);
    path.closeSubpath();
    p.drawPath(path);
    p.drawLine(QPointF(9, 9), QPointF(13, 9));
    p.drawLine(QPointF(11, 7), QPointF(13, 9));
    p.drawLine(QPointF(11, 11), QPointF(13, 9));
  } else {
    p.drawRoundedRect(QRectF(5, 5, 9, 9), 1.5, 1.5);
    QPainterPath back;
    back.moveTo(3, 11);
    back.lineTo(3, 3.5);
    back.quadTo(3, 2, 4.5, 2);
    back.lineTo(11, 2);
    p.drawPath(back);
  }
  return QIcon(pixmap);
}

// A row that shows its action buttons while the mouse is over it (or a button has focus).
class HoverRow : public QWidget {
 public:
  explicit HoverRow(QWidget* parent) : QWidget(parent) { setAttribute(Qt::WA_Hover); }
  QWidget* actions = nullptr;
  QColor hoverColor;

  void showActions(bool show) {
    if (!actions)
      return;
    auto* effect = static_cast<QGraphicsOpacityEffect*>(actions->graphicsEffect());
    if (effect)
      effect->setOpacity(show ? 1.0 : 0.0);
    update();
  }

 protected:
  void enterEvent(QEnterEvent* event) override {
    showActions(true);
    QWidget::enterEvent(event);
  }
  void leaveEvent(QEvent* event) override {
    showActions(actions && actions->isAncestorOf(QApplication::focusWidget()));
    QWidget::leaveEvent(event);
  }
  void paintEvent(QPaintEvent*) override {
    if (!underMouse())
      return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(hoverColor);
    p.drawRoundedRect(rect(), 4, 4);
  }
};

// The file manager has a different name on each system; the Windows texts keep their old translations.
QString showFileText() {
  switch (explorer::fileManager()) {
    case explorer::FileManager::Finder:
      return ProjectInfoDialog::tr("Show in Finder");
    case explorer::FileManager::Generic:
      return ProjectInfoDialog::tr("Show in File Manager");
    case explorer::FileManager::Explorer:
      break;
  }
  return ProjectInfoDialog::tr("Show in Explorer");
}

QString showFileAccessibleNameTemplate() {
  switch (explorer::fileManager()) {
    case explorer::FileManager::Finder:
      return ProjectInfoDialog::tr("Show %1 in Finder");
    case explorer::FileManager::Generic:
      return ProjectInfoDialog::tr("Show %1 in File Manager");
    case explorer::FileManager::Explorer:
      break;
  }
  return ProjectInfoDialog::tr("Show %1 in Explorer");
}
}  // namespace

ProjectInfoDialog::ProjectInfoDialog(QWidget* parent, Actions actions)
    : QDialog(parent), m_actions(std::move(actions)) {
  setObjectName(QStringLiteral("projectInfoDialog"));
  setWindowTitle(tr("Project info"));
  setModal(false);
  setAttribute(Qt::WA_DeleteOnClose, false);
  resize(720, 860);
  m_refreshTimer.setSingleShot(true);
  m_refreshTimer.setInterval(600);
  // Refreshes after processing reuse a known "unsaved" answer; opening and Refresh test it in full.
  connect(&m_refreshTimer, &QTimer::timeout, this, [this] { refreshLive(false); });
  m_ageTimer.setInterval(30000);
  connect(&m_ageTimer, &QTimer::timeout, this, &ProjectInfoDialog::updateAgeLabel);
  build();
}

QColor ProjectInfoDialog::accent() const {
  return accent::text();
}

QColor ProjectInfoDialog::muted() const {
  const QColor text = palette().color(QPalette::WindowText), back = palette().color(QPalette::Window);
  // 70% of the way from the background to the text: secondary, still well readable.
  return QColor((back.red() * 3 + text.red() * 7) / 10, (back.green() * 3 + text.green() * 7) / 10,
                (back.blue() * 3 + text.blue() * 7) / 10);
}

QLabel* ProjectInfoDialog::sectionTitle(const QString& text, QVBoxLayout* into) {
  auto* label = new QLabel(text.toUpper(), this);
  QFont font = label->font();
  font.setBold(true);
  font.setPointSizeF(font.pointSizeF() * 0.85);
  font.setLetterSpacing(QFont::PercentageSpacing, 106);
  label->setFont(font);
  label->setStyleSheet(QStringLiteral("color: %1; margin-top: 12px;").arg(accent().name()));
  into->addWidget(label);
  return label;
}

QLabel* ProjectInfoDialog::valueRow(QVBoxLayout* into, const QString& label, QWidget* trailing) {
  auto* row = new QWidget(this);
  auto* h = new QHBoxLayout(row);
  h->setContentsMargins(6, 3, 6, 3);
  h->setSpacing(12);
  auto* name = new QLabel(label, row);
  name->setFixedWidth(kLabelWidth);
  name->setStyleSheet(QStringLiteral("color: %1;").arg(muted().name()));
  name->setAlignment(Qt::AlignLeft | Qt::AlignTop);
  auto* value = new QLabel(row);
  value->setWordWrap(true);
  value->setTextInteractionFlags(Qt::TextSelectableByMouse);
  h->addWidget(name);
  h->addWidget(value, 1);
  if (trailing) {
    trailing->setParent(row);
    h->addWidget(trailing, 0, Qt::AlignVCenter);
  }
  into->addWidget(row);
  return value;
}

void ProjectInfoDialog::pathRow(QVBoxLayout* into,
                                const QString& label,
                                QLabel** value,
                                const QString& what,
                                bool isFile) {
  auto* row = new HoverRow(this);
  row->hoverColor = ColorSchemeManager::isDarkPalette(palette()) ? QColor(255, 255, 255, 18) : QColor(0, 0, 0, 14);
  auto* h = new QHBoxLayout(row);
  h->setContentsMargins(6, 2, 6, 2);
  h->setSpacing(12);
  auto* name = new QLabel(label, row);
  name->setFixedWidth(kLabelWidth);
  name->setStyleSheet(QStringLiteral("color: %1;").arg(muted().name()));
  auto* path = new QLabel(row);
  path->setWordWrap(true);
  path->setTextInteractionFlags(Qt::TextSelectableByMouse);
  QFont mono(QStringLiteral("Cascadia Mono"));
  mono.setStyleHint(QFont::Monospace);
  mono.setPointSizeF(font().pointSizeF() * 0.95);
  path->setFont(mono);
  *value = path;

  auto* actions = new QWidget(row);
  auto* a = new QHBoxLayout(actions);
  a->setContentsMargins(0, 0, 0, 0);
  a->setSpacing(2);
  auto* copied = new QLabel(tr("Copied"), actions);
  copied->setStyleSheet(QStringLiteral("color: #5cc95c;"));
  copied->setVisible(false);
  auto* copy = new QToolButton(actions);
  copy->setAutoRaise(true);
  copy->setIcon(lineIcon(palette().color(QPalette::WindowText), false));
  copy->setIconSize(QSize(16, 16));
  copy->setToolTip(tr("Copy the path"));
  copy->setAccessibleName(tr("Copy %1 path").arg(what));
  copy->setObjectName(QStringLiteral("copy-") + what);
  auto* show = new QToolButton(actions);
  show->setAutoRaise(true);
  show->setIcon(lineIcon(palette().color(QPalette::WindowText), true));
  show->setIconSize(QSize(16, 16));
  show->setToolTip(isFile ? showFileText() : tr("Open the folder"));
  show->setAccessibleName((isFile ? showFileAccessibleNameTemplate() : tr("Open %1")).arg(what));
  a->addWidget(copied);
  a->addWidget(copy);
  a->addWidget(show);
  auto* effect = new QGraphicsOpacityEffect(actions);
  effect->setOpacity(0.0);
  actions->setGraphicsEffect(effect);
  row->actions = actions;

  connect(copy, &QToolButton::clicked, this, [path, copied] {
    QGuiApplication::clipboard()->setText(path->text());
    copied->setVisible(true);
    QTimer::singleShot(1500, copied, [copied] { copied->setVisible(false); });
  });
  connect(show, &QToolButton::clicked, this, [path, isFile] {
    const QString target = QDir::fromNativeSeparators(path->text());
    if (target.isEmpty())
      return;
    // A file is selected in its folder; a missing file opens the folder it would be in.
    explorer::show(isFile && !QFileInfo::exists(target) ? QFileInfo(target).absolutePath() : target);
  });
  // Keyboard users see the buttons when one has focus.
  connect(qApp, &QApplication::focusChanged, row, [row](QWidget*, QWidget* now) {
    row->showActions(row->underMouse() || (now && row->actions->isAncestorOf(now)));
  });

  h->addWidget(name);
  h->addWidget(path, 1);
  h->addWidget(actions, 0, Qt::AlignVCenter);
  into->addWidget(row);
}


void ProjectInfoDialog::build() {
  auto* outer = new QVBoxLayout(this);
  outer->setContentsMargins(0, 0, 0, 0);
  outer->setSpacing(0);
  auto* scroll = new QScrollArea(this);
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  auto* content = new QWidget(scroll);
  auto* v = new QVBoxLayout(content);
  v->setContentsMargins(24, 18, 24, 12);
  v->setSpacing(2);

  buildHeader(v, content);
  buildAttention(v, content);

  sectionTitle(tr("Project"), v);
  pathRow(v, tr("Project file"), &m_projectFile, tr("project file"), true);
  m_begun = valueRow(v, tr("Begun"));
  m_lastSaved = valueRow(v, tr("Last saved"));

  sectionTitle(tr("Source scans"), v);
  pathRow(v, tr("Folder"), &m_sourceFolder, tr("source folder"), false);
  m_scans = valueRow(v, tr("Scans"));
  m_pages = valueRow(v, tr("Pages"));
  m_resolution = valueRow(v, tr("Resolution"));

  sectionTitle(tr("Output"), v);
  pathRow(v, tr("Folder"), &m_outputFolder, tr("output folder"), false);
  m_pageSize = valueRow(v, tr("Page size"));
  m_clearCache = new QPushButton(tr("Clear cache…"));
  m_clearCache->setToolTip(
      tr("Delete the editing cache (fill zones, paper and tone bases). STA rebuilds these files when it needs them. "
         "Your project, scans and finished pages are not touched."));
  connect(m_clearCache, &QPushButton::clicked, this, [this] {
    const auto answer
        = QMessageBox::question(this, tr("Clear cache"),
                                tr("Delete the editing cache (%1)?\n\nSTA rebuilds these files when it needs them, so "
                                   "the first visit to a page in Fill Zones takes longer again. "
                                   "Your project, scans and finished pages are not touched.")
                                    .arg(core::Utils::formatFileSize(m_disk.editingCacheBytes)));
    if (answer != QMessageBox::Yes)
      return;
    if (m_actions.clearEditingCache && !m_actions.clearEditingCache()) {
      QMessageBox::information(this, tr("Clear cache"), tr("The cache can't be cleared while batch processing runs."));
    }
    measureDisk();
  });
  m_onDisk = valueRow(v, tr("On disk"), m_clearCache);

  buildProgress(v, content);

  sectionTitle(tr("Settings overview"), v);
  m_modes = valueRow(v, tr("Output mode"));
  m_background = valueRow(v, tr("Background"));
  m_fillZones = valueRow(v, tr("Fill zones"));
  m_sizeFrom = valueRow(v, tr("Page size from"));
  v->addStretch(1);
  scroll->setWidget(content);
  outer->addWidget(scroll, 1);
  buildFooter(outer);
}

void ProjectInfoDialog::buildHeader(QVBoxLayout* into, QWidget* content) {
  auto* head = new QHBoxLayout();
  m_title = new QLabel(content);
  QFont titleFont = m_title->font();
  titleFont.setPointSizeF(titleFont.pointSizeF() * 1.45);
  titleFont.setBold(true);
  m_title->setFont(titleFont);
  m_title->setWordWrap(true);
  m_live = new QLabel(QStringLiteral("<span style='color:#5cc95c'>●</span> ") + tr("Updating live"), content);
  m_live->setToolTip(
      tr("Progress, output and settings update while you work. Folder sizes are measured when the window opens and on "
         "Refresh."));
  head->addWidget(m_title, 1);
  head->addWidget(m_live, 0, Qt::AlignTop);
  into->addLayout(head);
  // Only what needs attention (or that nothing does): the dates are in the Project section.
  m_status = new QLabel(content);
  m_status->setObjectName(QStringLiteral("projectInfoStatus"));
  m_status->setTextFormat(Qt::RichText);
  m_status->setWordWrap(true);
  m_status->setStyleSheet(QStringLiteral("color: %1;").arg(muted().name()));
  into->addWidget(m_status);
}

void ProjectInfoDialog::buildAttention(QVBoxLayout* into, QWidget* content) {
  m_attention = new QFrame(content);
  m_attention->setObjectName(QStringLiteral("projectInfoAttention"));
  m_attention->setStyleSheet(
      QStringLiteral("QFrame#projectInfoAttention { background: %1; border: 1px solid %2; border-radius: 4px; }")
          .arg(dark() ? QStringLiteral("#3d3320") : QStringLiteral("#fff4d6"),
               dark() ? QStringLiteral("#6b5626") : QStringLiteral("#e0b85a")));
  auto* column = new QVBoxLayout(m_attention);
  column->setContentsMargins(12, 8, 12, 8);
  column->setSpacing(6);
  auto* title = new QLabel(tr("Needs attention").toUpper(), m_attention);
  QFont font = title->font();
  font.setBold(true);
  font.setPointSizeF(font.pointSizeF() * 0.85);
  font.setLetterSpacing(QFont::PercentageSpacing, 106);
  title->setFont(font);
  title->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(warningColor().name()));
  column->addWidget(title);
  m_attentionRows = new QVBoxLayout();
  m_attentionRows->setSpacing(8);
  column->addLayout(m_attentionRows);
  into->addSpacing(8);
  into->addWidget(m_attention);
  m_attention->setVisible(false);
}

void ProjectInfoDialog::buildProgress(QVBoxLayout* into, QWidget* content) {
  auto* progressTitle = sectionTitle(tr("Progress"), into);
  progressTitle->setText(progressTitle->text()
                         + QStringLiteral("  <span style='font-weight:normal; color:%1'>%2</span>")
                               .arg(muted().name(), tr("pages processed per stage")));
  progressTitle->setTextFormat(Qt::RichText);
  const QStringList stages{tr("1 Fix Orientation"), tr("2 Split Pages"), tr("3 Deskew"),
                           tr("4 Select Content"),  tr("5 Margins"),     tr("6 Output")};
  auto* grid = new QWidget(content);
  auto* layout = new QGridLayout(grid);
  layout->setContentsMargins(6, 2, 6, 2);
  layout->setHorizontalSpacing(12);
  layout->setVerticalSpacing(4);
  layout->setColumnStretch(1, 1);
  const QColor track = dark() ? QColor(QStringLiteral("#3e3e3e")) : QColor(QStringLiteral("#dcdcdc"));
  for (int i = 0; i < 6; ++i) {
    auto* name = new QLabel(stages[i], grid);
    name->setFixedWidth(kLabelWidth);
    auto* bar = new SegmentBar(grid);
    bar->setObjectName(QStringLiteral("stageBar%1").arg(i + 1));
    bar->setColors(track, accent::mark(), QColor(QStringLiteral("#e0a83a")), QColor(QStringLiteral("#e5484d")));
    auto* count = new QLabel(grid);
    count->setObjectName(QStringLiteral("stageCount%1").arg(i + 1));
    count->setTextFormat(Qt::RichText);
    count->setMinimumWidth(80);
    count->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    layout->addWidget(name, i, 0);
    layout->addWidget(bar, i, 1, Qt::AlignVCenter);
    layout->addWidget(count, i, 2);
    m_stageBars[i] = bar;
    m_stageCounts[i] = count;
  }
  into->addWidget(grid);
}

void ProjectInfoDialog::buildFooter(QVBoxLayout* outer) {
  auto* footer = new QFrame(this);
  footer->setFrameShape(QFrame::NoFrame);
  auto* f = new QHBoxLayout(footer);
  f->setContentsMargins(24, 10, 24, 12);
  m_age = new QLabel(footer);
  m_age->setStyleSheet(QStringLiteral("color: %1;").arg(muted().name()));
  auto* refresh = new QPushButton(tr("Refresh"), footer);
  refresh->setToolTip(tr("Measure folder sizes and free space again"));
  connect(refresh, &QPushButton::clicked, this, &ProjectInfoDialog::refreshAll);
  auto* copyAll = new QPushButton(tr("Copy all"), footer);
  copyAll->setToolTip(tr("Copy this information as text"));
  connect(copyAll, &QPushButton::clicked, this, [this] { QGuiApplication::clipboard()->setText(summaryText()); });
  auto* close = new QPushButton(tr("Close"), footer);
  close->setDefault(true);
  connect(close, &QPushButton::clicked, this, &QDialog::close);
  f->addWidget(m_age, 1);
  f->addWidget(refresh);
  f->addWidget(copyAll);
  f->addWidget(close);
  outer->addWidget(footer);
}

void ProjectInfoDialog::showEvent(QShowEvent* event) {
  QDialog::showEvent(event);
  refreshAll();
  m_ageTimer.start();
}

void ProjectInfoDialog::scheduleRefresh() {
  if (isVisible()) {
    m_refreshTimer.start();
  }
}

void ProjectInfoDialog::refreshAll() {
  refreshLive();
  measureDisk();
}

bool ProjectInfoDialog::dark() const {
  return ColorSchemeManager::isDarkPalette(palette());
}

QColor ProjectInfoDialog::warningColor() const {
  // Text on the window or on the amber frame: darker amber in the light scheme, where #e0a83a is too pale to read.
  return dark() ? QColor(QStringLiteral("#e0a83a")) : QColor(QStringLiteral("#a86400"));
}

QColor ProjectInfoDialog::errorColor() const {
  return dark() ? QColor(QStringLiteral("#ff7b72")) : QColor(QStringLiteral("#c62828"));
}

QString ProjectInfoDialog::colored(const ProjectInfoLogic::TextPart& part) const {
  const QString text = part.text.toHtmlEscaped();
  switch (part.severity) {
    case ProjectInfoLogic::Severity::Warning:
      return QStringLiteral("<span style='color:%1'>%2</span>").arg(warningColor().name(), text);
    case ProjectInfoLogic::Severity::Error:
      return QStringLiteral("<span style='color:%1'>%2</span>").arg(errorColor().name(), text);
    case ProjectInfoLogic::Severity::Normal:
      break;
  }
  return text;
}

QString ProjectInfoDialog::stageName(const int stage) const {
  const QStringList stages{tr("1 Fix Orientation"), tr("2 Split Pages"), tr("3 Deskew"),
                           tr("4 Select Content"),  tr("5 Margins"),     tr("6 Output")};
  // The list shows the names with their number; a message about one stage names it without.
  return stages.value(stage).mid(2);
}

void ProjectInfoDialog::refreshLive(const bool exact) {
  if (!m_actions.collect)
    return;
  m_info = m_actions.collect(exact);
  const ProjectInfo& i = m_info;
  const QLocale locale;

  m_title->setText(i.projectName.isEmpty() ? tr("Unsaved project") : i.projectName);
  updateStatusLine();
  updateAttention();

  m_projectFile->setText(i.projectFile.isEmpty() ? tr("Not saved yet") : QDir::toNativeSeparators(i.projectFile));
  m_begun->setText(
      i.created.isValid()
          ? ProjectInfoLogic::asFieldStart(locale.toString(i.created, QStringLiteral("dddd d MMMM yyyy, HH:mm")))
                + (i.createdEstimated ? tr(" (estimated from the project's oldest file)") : QString())
          : tr("Not known"));
  m_lastSaved->setText(i.projectFile.isEmpty() ? tr("Not saved yet")
                                               : ProjectInfoLogic::asFieldStart(describeDay(i.lastSaved))
                                                     + (i.unsaved ? tr(" · unsaved changes since") : QString()));
  updateSourceRows();
  updateOutputSection();
  updateProgress();
  updateSettingsRows();
  updateDiskLabels();
}

void ProjectInfoDialog::updateStatusLine() {
  const ProjectInfoLogic::OutputCounts counts
      = ProjectInfoLogic::outputCounts(m_info.pages, m_info.outputCurrent, int(m_info.problems.size()));
  const auto parts = ProjectInfoLogic::statusParts(counts, !m_info.projectFile.isEmpty(), m_info.unsaved);
  QStringList html, plain;
  for (const ProjectInfoLogic::TextPart& part : parts) {
    html << colored(part);
    plain << part.text;
  }
  m_status->setText(html.join(QStringLiteral(" · ")));
  m_statusPlain = plain.join(QStringLiteral(" · "));
}

QString ProjectInfoDialog::statusText() const {
  return m_statusPlain;
}

// Project-wide warnings: only what needs attention.
QStringList ProjectInfoDialog::projectWarnings() const {
  const ProjectInfo& i = m_info;
  QStringList warnings;
  if (!i.missingScans.isEmpty()) {
    QStringList names;
    for (int n = 0; n < std::min<qsizetype>(3, i.missingScans.size()); ++n)
      names << QFileInfo(i.missingScans[n]).fileName();
    warnings << tr("<b>%n scan(s) missing:</b> %1%2", nullptr, int(i.missingScans.size()))
                    .arg(names.join(QStringLiteral(", ")),
                         i.missingScans.size() > 3 ? QStringLiteral(", …") : QString());
  }
  if (i.scanDpi.size() > 1) {
    QStringList parts;
    for (auto it = i.scanDpi.cbegin(); it != i.scanDpi.cend(); ++it)
      parts << tr("%1 at %2 DPI").arg(it.value()).arg(it.key());
    warnings << tr("<b>Mixed scan resolution:</b> %1.").arg(parts.join(QStringLiteral(", ")));
  }
  // A background that a failed page already names is shown in that page's row only.
  const QStringList backgrounds = ProjectInfoLogic::backgroundsNotListed(i.missingBackgrounds, i.problems);
  if (!backgrounds.isEmpty()) {
    warnings << tr("<b>Background image missing:</b> %1").arg(backgrounds.join(QStringLiteral(", ")).toHtmlEscaped());
  }
  if (m_diskMeasured && m_disk.freeBytes >= 0 && m_disk.freeBytes < 2LL * 1024 * 1024 * 1024) {
    warnings
        << tr("<b>Little free space</b> on %1: %2.").arg(m_disk.drive, core::Utils::formatFileSize(m_disk.freeBytes));
  }
  return warnings;
}

namespace {
QString plainText(QString html) {
  html.replace(QStringLiteral("<br>"), QStringLiteral("\n"));
  html.remove(QRegularExpression(QStringLiteral("<[^>]*>")));
  return html;
}
}  // namespace

// The Needs attention list as plain lines: Copy all prints it, and a change in it rebuilds the rows.
QStringList ProjectInfoDialog::attentionLines(const QStringList& warnings) const {
  QStringList lines;
  for (const QString& warning : warnings)
    lines << plainText(warning);
  for (const PageProblem& problem : m_info.problems) {
    lines << tr("%1: %2 (%3, %4)")
                 .arg(ProjectInfoLogic::pageName(problem.page), ProjectInfoLogic::reasonText(problem.failure.reason),
                      ProjectInfoLogic::detailLine(stageName(problem.stage), problem.failure.detail),
                      describeDay(problem.time));
  }
  if (!m_info.keptFiles.isEmpty())
    lines << ProjectInfoLogic::keptFilesText(int(m_info.keptFiles.size()));
  return lines;
}

void ProjectInfoDialog::updateAttention() {
  const QStringList warnings = projectWarnings();
  m_attentionPlain = attentionLines(warnings);
  m_attention->setVisible(!m_attentionPlain.isEmpty());
  // A refresh must not rebuild the rows under the mouse while nothing in them changed.
  const QString signature
      = warnings.join(QLatin1Char('\n')) + QLatin1Char('\n') + m_attentionPlain.join(QLatin1Char('\n'));
  if (signature == m_attentionSignature)
    return;
  m_attentionSignature = signature;
  rebuildAttentionRows(warnings);
}

void ProjectInfoDialog::rebuildAttentionRows(const QStringList& warnings) {
  while (QLayoutItem* item = m_attentionRows->takeAt(0)) {
    if (QWidget* widget = item->widget())
      widget->deleteLater();
    delete item;
  }
  if (!warnings.isEmpty())
    m_attentionRows->addWidget(warningsRow(warnings));
  for (const ProjectInfoLogic::ProblemRow& row : ProjectInfoLogic::groupProblems(m_info.problems))
    m_attentionRows->addWidget(problemRow(row));
  if (!m_info.keptFiles.isEmpty())
    m_attentionRows->addWidget(keptFilesRow());
}

QWidget* ProjectInfoDialog::warningsRow(const QStringList& warnings) {
  auto* row = new QWidget(m_attention);
  auto* layout = new QHBoxLayout(row);
  layout->setContentsMargins(0, 0, 0, 0);
  auto* text = new QLabel(warnings.join(QStringLiteral("<br>")), row);
  text->setObjectName(QStringLiteral("projectInfoWarningText"));
  text->setWordWrap(true);
  layout->addWidget(text, 1);
  const QStringList backgrounds = ProjectInfoLogic::backgroundsNotListed(m_info.missingBackgrounds, m_info.problems);
  if (ProjectInfoLogic::warningOffersRelink(m_info.missingScans, backgrounds))
    layout->addWidget(fixButton(ProjectInfoLogic::Fix::Relink, QStringLiteral("relink-project"), row), 0, Qt::AlignTop);
  return row;
}

QPushButton* ProjectInfoDialog::fixButton(const ProjectInfoLogic::Fix fix,
                                          const QString& objectSuffix,
                                          QWidget* parent) {
  QString label;
  switch (fix) {
    case ProjectInfoLogic::Fix::Relink:
      label = tr("Relink…");
      break;
    case ProjectInfoLogic::Fix::ChooseBackground:
      label = tr("Choose background…");
      break;
    case ProjectInfoLogic::Fix::OpenFillZones:
      label = tr("Open Fill zones");
      break;
    case ProjectInfoLogic::Fix::OpenFolder:
      label = tr("Open folder");
      break;
    case ProjectInfoLogic::Fix::None:
      return nullptr;
  }
  auto* button = new QPushButton(label, parent);
  button->setObjectName(QStringLiteral("fix-") + objectSuffix);
  return button;
}

void ProjectInfoDialog::runFix(const ProjectInfoLogic::Fix fix, const PageProblem& problem) {
  switch (fix) {
    case ProjectInfoLogic::Fix::Relink:
      if (m_actions.relink)
        m_actions.relink();
      break;
    case ProjectInfoLogic::Fix::ChooseBackground:
    case ProjectInfoLogic::Fix::OpenFillZones:
      // Both are settings of the Output stage of that page.
      if (m_actions.openPage)
        m_actions.openPage(problem.page, kOutputStage, fix == ProjectInfoLogic::Fix::OpenFillZones);
      break;
    case ProjectInfoLogic::Fix::OpenFolder:
      openOutputFolder();
      break;
    case ProjectInfoLogic::Fix::None:
      break;
  }
}

void ProjectInfoDialog::openProblemPage(const PageProblem& problem) {
  if (!m_actions.openPage)
    return;
  const bool fillZones = ProjectInfoLogic::opensFillZones(problem.failure.reason);
  m_actions.openPage(problem.page, fillZones ? kOutputStage : problem.stage, fillZones);
}

void ProjectInfoDialog::openOutputFolder() {
  if (!m_info.outputDir.isEmpty())
    explorer::show(QDir::fromNativeSeparators(m_info.outputDir));
}

QWidget* ProjectInfoDialog::problemRow(const ProjectInfoLogic::ProblemRow& row) {
  auto* widget = new QWidget(m_attention);
  widget->setObjectName(QStringLiteral("problemRow"));
  auto* layout = new QHBoxLayout(widget);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(12);
  auto* lines = new QVBoxLayout();
  lines->setSpacing(0);
  const PageProblem& lead = row.pages.front();
  const QString reason = QStringLiteral("<span style='color:%1'>%2</span>")
                             .arg(errorColor().name(), ProjectInfoLogic::reasonText(row.reason).toHtmlEscaped());
  auto* first = new QLabel(widget);
  auto* second = new QLabel(widget);
  for (QLabel* label : {first, second}) {
    label->setWordWrap(true);
    label->setTextFormat(Qt::RichText);
    QPalette linkPalette = label->palette();
    linkPalette.setColor(QPalette::Link, accent());
    label->setPalette(linkPalette);
  }
  second->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(muted().name()));
  const auto link = [](const int index, const QString& name) {
    return QStringLiteral("<a href=\"p%1\">%2</a>").arg(index).arg(name.toHtmlEscaped());
  };
  if (row.grouped) {
    first->setObjectName(QStringLiteral("problemGroupTitle"));
    first->setText(reason);
    int index = 0;
    second->setText(ProjectInfoLogic::groupPagesText(
        row, [&](const PageProblem&, const QString& name) { return link(index++, name); }));
  } else {
    first->setObjectName(QStringLiteral("problemTitle"));
    first->setText(link(0, ProjectInfoLogic::pageName(lead.page)) + QStringLiteral("  ") + reason);
    second->setText(ProjectInfoLogic::detailLine(stageName(lead.stage),
                                                 ProjectInfoLogic::shortDetail(lead.failure.detail).toHtmlEscaped()));
    second->setToolTip(QDir::toNativeSeparators(lead.failure.detail));
  }
  second->setObjectName(QStringLiteral("problemDetail"));
  const auto pages = row.pages;
  connect(first, &QLabel::linkActivated, this,
          [this, pages](const QString& href) { openProblemPage(pages.at(href.mid(1).toInt())); });
  connect(second, &QLabel::linkActivated, this,
          [this, pages](const QString& href) { openProblemPage(pages.at(href.mid(1).toInt())); });
  lines->addWidget(first);
  lines->addWidget(second);
  layout->addLayout(lines, 1);
  if (!row.grouped) {
    auto* when = new QLabel(ProjectInfoLogic::asFieldStart(describeDay(lead.time)), widget);
    when->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(muted().name()));
    layout->addWidget(when, 0, Qt::AlignTop);
  }
  const ProjectInfoLogic::Fix fix = ProjectInfoLogic::fixFor(lead.failure);
  if (QPushButton* button = fixButton(fix, QStringLiteral("page"), widget)) {
    connect(button, &QPushButton::clicked, this, [this, fix, lead] { runFix(fix, lead); });
    layout->addWidget(button, 0, Qt::AlignTop);
  }
  return widget;
}

QWidget* ProjectInfoDialog::keptFilesRow() {
  auto* row = new QWidget(m_attention);
  row->setObjectName(QStringLiteral("keptFilesRow"));
  auto* layout = new QHBoxLayout(row);
  layout->setContentsMargins(0, 0, 0, 0);
  auto* text = new QLabel(ProjectInfoLogic::keptFilesText(int(m_info.keptFiles.size())), row);
  text->setWordWrap(true);
  text->setToolTip(QDir::toNativeSeparators(m_info.keptFiles.join(QLatin1Char('\n'))));
  layout->addWidget(text, 1);
  QPushButton* button = fixButton(ProjectInfoLogic::Fix::OpenFolder, QStringLiteral("kept"), row);
  connect(button, &QPushButton::clicked, this, [this] { openOutputFolder(); });
  layout->addWidget(button, 0, Qt::AlignTop);
  return row;
}

void ProjectInfoDialog::updateSourceRows() {
  const ProjectInfo& i = m_info;
  QString folder = i.sourceFolders.isEmpty() ? QString() : QDir::toNativeSeparators(i.sourceFolders.first());
  m_sourceFolder->setText(folder);
  if (i.sourceFolders.size() > 1) {
    m_sourceFolder->setToolTip(tr("Scans come from %n folder(s):\n%1", nullptr, int(i.sourceFolders.size()))
                                   .arg(QDir::toNativeSeparators(i.sourceFolders.join(QLatin1Char('\n')))));
  }
  QStringList types;
  for (auto it = i.fileTypes.cbegin(); it != i.fileTypes.cend(); ++it)
    types << QStringLiteral("%1 %2").arg(it.value()).arg(it.key());
  m_scans->setText(tr("%n file(s) (%1) · %2%3", nullptr, int(i.scanFiles))
                       .arg(types.join(QStringLiteral(", ")), core::Utils::formatFileSize(i.scanBytes),
                            i.sourceFolders.size() > 1
                                ? tr(" · from %n folder(s)", nullptr, int(i.sourceFolders.size()))
                                : QString()));
  m_pages->setText(tr("%1 in the project").arg(i.pages));
  if (i.scanDpi.isEmpty()) {
    m_resolution->setText(tr("Not known"));
  } else if (i.scanDpi.size() == 1) {
    m_resolution->setText(tr("%1 DPI").arg(i.scanDpi.firstKey()));
  } else {
    QStringList parts;
    for (auto it = i.scanDpi.cbegin(); it != i.scanDpi.cend(); ++it)
      parts << tr("%n file(s) at %1 DPI", nullptr, int(it.value())).arg(it.key());
    m_resolution->setText(parts.join(QStringLiteral(" · ")));
  }
}

void ProjectInfoDialog::updateOutputSection() {
  const ProjectInfo& i = m_info;
  m_outputFolder->setText(QDir::toNativeSeparators(i.outputDir));
  QString size = i.pageSizeMM.isEmpty()
                     ? tr("Not set yet")
                     : tr("%1 × %2 mm").arg(qRound(i.pageSizeMM.width())).arg(qRound(i.pageSizeMM.height()));
  if (i.outputDpi.size() == 1) {
    size += tr(" · %1 DPI").arg(i.outputDpi.firstKey());
  } else if (i.outputDpi.size() > 1) {
    QStringList parts;
    for (auto it = i.outputDpi.cbegin(); it != i.outputDpi.cend(); ++it)
      parts << tr("%1 × %2 DPI").arg(it.value()).arg(it.key());
    size += QStringLiteral(" · ") + parts.join(QStringLiteral(", "));
  }
  m_pageSize->setText(size);
}

void ProjectInfoDialog::updateProgress() {
  const ProjectInfo& i = m_info;
  for (int s = 0; s < 5; ++s) {
    const int done = std::min(i.stageDone[s], i.pages);
    m_stageBars[s]->setCounts(i.pages, done, 0, 0);
    m_stageCounts[s]->setText(QStringLiteral("%1 / %2").arg(i.stageDone[s]).arg(i.pages));
  }
  // Output: up to date, not up to date and failed pages in one bar, and the same in words.
  const ProjectInfoLogic::OutputCounts counts
      = ProjectInfoLogic::outputCounts(i.pages, i.outputCurrent, int(i.problems.size()));
  const int done = counts.known ? counts.current : std::min(i.stageDone[5], i.pages);
  m_stageBars[5]->setCounts(i.pages, done, counts.stale, counts.failed);
  QStringList html;
  for (const ProjectInfoLogic::TextPart& part : ProjectInfoLogic::outputRowParts(counts, i.stageDone[5]))
    html << colored(part);
  m_stageCounts[5]->setText(html.join(QStringLiteral(" · ")));
}

void ProjectInfoDialog::updateSettingsRows() {
  const ProjectInfo& i = m_info;
  m_modes->setText(i.modes.isEmpty() ? tr("Not set yet") : joinCounts(i.modes));
  if (i.backgroundPages == 0) {
    m_background->setText(tr("Off"));
  } else {
    QStringList names;
    for (const QString& file : i.backgroundFiles)
      names << QFileInfo(file).fileName();
    m_background->setText(tr("On for %n page(s): %1", nullptr, int(i.backgroundPages))
                              .arg(names.join(QStringLiteral(", ")).toHtmlEscaped()));
  }
  m_fillZones->setText(
      i.fillZonePages == 0 && i.presets.isEmpty()
          ? tr("None")
          : tr("%n page(s)%1", nullptr, int(i.fillZonePages))
                .arg(i.presets.isEmpty()
                         ? QString()
                         : tr(" · presets: %1").arg(i.presets.join(QStringLiteral(", ")).toHtmlEscaped())));
  m_sizeFrom->setText(i.sizeExcluded == 0
                          ? tr("All %n page(s)", nullptr, int(i.sizeIncluded))
                          : tr("%n page(s) · %1 excluded", nullptr, int(i.sizeIncluded)).arg(i.sizeExcluded));
}

void ProjectInfoDialog::measureDisk() {
  const QString outDir = m_info.outputDir;
  const quint64 generation = ++m_diskGeneration;
  m_onDisk->setText(tr("Measuring…"));
  QPointer<ProjectInfoDialog> self(this);
  QThread* thread = QThread::create([outDir, generation, self] {
    DiskInfo disk;
    if (!outDir.isEmpty()) {
      disk.outputBytes = folderBytes(outDir, false, {QStringLiteral("*.tif"), QStringLiteral("*.tiff")});
      const QDir cache(outDir + QStringLiteral("/cache"));
      for (const QString& sub : cache.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const qint64 bytes = folderBytes(cache.filePath(sub), true);
        if (sub == QLatin1String("thumbs"))
          disk.thumbnailBytes += bytes;
        else
          disk.editingCacheBytes += bytes;
      }
      const QStorageInfo storage(outDir);
      if (storage.isValid()) {
        disk.freeBytes = storage.bytesAvailable();
        disk.drive = QDir::toNativeSeparators(storage.rootPath());
      }
    }
    QMetaObject::invokeMethod(
        qApp,
        [self, generation, disk] {
          if (self)
            self->diskMeasuredResult(generation, disk);
        },
        Qt::QueuedConnection);
  });
  connect(thread, &QThread::finished, thread, &QObject::deleteLater);
  thread->start(QThread::LowPriority);
}

void ProjectInfoDialog::diskMeasuredResult(quint64 generation, const DiskInfo& disk) {
  if (generation != m_diskGeneration)
    return;
  m_disk = disk;
  m_diskMeasured = true;
  m_diskAge.start();
  updateDiskLabels();
  refreshLive();  // a low-space warning may appear
}

void ProjectInfoDialog::updateDiskLabels() {
  if (!m_diskMeasured) {
    m_onDisk->setText(tr("Measuring…"));
    m_clearCache->setEnabled(false);
  } else {
    QStringList parts;
    parts << tr("pages %1").arg(core::Utils::formatFileSize(m_disk.outputBytes));
    parts << tr("editing cache %1").arg(core::Utils::formatFileSize(m_disk.editingCacheBytes));
    parts << tr("thumbnails %1").arg(core::Utils::formatFileSize(m_disk.thumbnailBytes));
    if (m_disk.freeBytes >= 0)
      parts << tr("%1 free on %2").arg(core::Utils::formatFileSize(m_disk.freeBytes), m_disk.drive);
    QString text = parts.join(QStringLiteral(" · "));
    text[0] = text[0].toUpper();
    m_onDisk->setText(text);
    m_clearCache->setEnabled(m_disk.editingCacheBytes > 0);
  }
  updateAgeLabel();
}

void ProjectInfoDialog::updateAgeLabel() {
  if (!m_diskMeasured) {
    m_age->setText(tr("Measuring folder sizes…"));
    return;
  }
  const qint64 minutes = m_diskAge.elapsed() / 60000;
  m_age->setText(minutes < 1 ? tr("Folder sizes measured just now")
                             : tr("Folder sizes measured %n minute(s) ago", nullptr, int(minutes)));
}

QString ProjectInfoDialog::summaryText() const {
  const ProjectInfo& i = m_info;
  QStringList lines;
  lines << (i.projectName.isEmpty() ? tr("Unsaved project") : i.projectName);
  lines << m_statusPlain;
  if (!m_attentionPlain.isEmpty()) {
    lines << tr("Needs attention:");
    for (const QString& line : m_attentionPlain)
      lines << QStringLiteral("  ") + line;
  }
  lines << tr("Project file: %1").arg(plainText(m_projectFile->text()));
  lines << tr("Begun: %1").arg(plainText(m_begun->text()));
  lines << tr("Last saved: %1").arg(plainText(m_lastSaved->text()));
  lines << tr("Source folder: %1").arg(plainText(m_sourceFolder->text()));
  lines << tr("Scans: %1").arg(plainText(m_scans->text()));
  lines << tr("Pages: %1").arg(plainText(m_pages->text()));
  lines << tr("Resolution: %1").arg(plainText(m_resolution->text()));
  lines << tr("Output folder: %1").arg(plainText(m_outputFolder->text()));
  lines << tr("Page size: %1").arg(plainText(m_pageSize->text()));
  lines << tr("On disk: %1").arg(plainText(m_onDisk->text()));
  for (int s = 0; s < 6; ++s)
    lines << tr("Stage %1: %2").arg(s + 1).arg(plainText(m_stageCounts[s]->text()));
  lines << tr("Output mode: %1").arg(plainText(m_modes->text()));
  lines << tr("Background: %1").arg(plainText(m_background->text()));
  lines << tr("Fill zones: %1").arg(plainText(m_fillZones->text()));
  lines << tr("Page size from: %1").arg(plainText(m_sizeFrom->text()));
  return lines.join(QLatin1Char('\n'));
}
