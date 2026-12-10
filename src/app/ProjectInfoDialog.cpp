#include "ProjectInfoDialog.h"

#include "Accent.h"
#include "ShowInExplorer.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QProgressBar>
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

QString formatBytes(qint64 bytes) {
  if (bytes < 0) {
    return QStringLiteral("?");
  }
  if (bytes == 0) {
    return QStringLiteral("0 KB");
  }
  const double kb = 1024.0, mb = kb * 1024, gb = mb * 1024;
  if (bytes >= gb) return QString::number(bytes / gb, 'f', 2) + QStringLiteral(" GB");
  if (bytes >= mb) return QString::number(bytes / mb, 'f', bytes >= 100 * mb ? 0 : 1) + QStringLiteral(" MB");
  return QString::number(qMax<qint64>(1, bytes / 1024)) + QStringLiteral(" KB");
}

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
  if (when.date() == today) return ProjectInfoDialog::tr("today %1").arg(time);
  if (when.date() == today.addDays(-1)) return ProjectInfoDialog::tr("yesterday %1").arg(time);
  return QLocale().toString(when.date(), QLocale::ShortFormat) + QLatin1Char(' ') + time;
}

QString joinCounts(const QMap<QString, int>& counts) {
  // Largest first: "126 Color to grayscale · 2 Color".
  QList<QPair<int, QString>> items;
  for (auto it = counts.cbegin(); it != counts.cend(); ++it) items.append({it.value(), it.key()});
  std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  QStringList parts;
  for (const auto& item : items) parts << QStringLiteral("%1 %2").arg(item.first).arg(item.second);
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
    if (!actions) return;
    auto* effect = static_cast<QGraphicsOpacityEffect*>(actions->graphicsEffect());
    if (effect) effect->setOpacity(show ? 1.0 : 0.0);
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
    if (!underMouse()) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(hoverColor);
    p.drawRoundedRect(rect(), 4, 4);
  }
};
}  // namespace

ProjectInfoDialog::ProjectInfoDialog(QWidget* parent, Actions actions) : QDialog(parent), m_actions(std::move(actions)) {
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

void ProjectInfoDialog::pathRow(QVBoxLayout* into, const QString& label, QLabel** value, const QString& what, bool isFile) {
  auto* row = new HoverRow(this);
  row->hoverColor = palette().color(QPalette::Window).lightness() < 128 ? QColor(255, 255, 255, 18) : QColor(0, 0, 0, 14);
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
  show->setToolTip(isFile ? tr("Show in Explorer") : tr("Open the folder"));
  show->setAccessibleName((isFile ? tr("Show %1 in Explorer") : tr("Open %1")).arg(what));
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
    if (target.isEmpty()) return;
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

  auto* head = new QHBoxLayout();
  m_title = new QLabel(content);
  QFont titleFont = m_title->font();
  titleFont.setPointSizeF(titleFont.pointSizeF() * 1.45);
  titleFont.setBold(true);
  m_title->setFont(titleFont);
  m_title->setWordWrap(true);
  m_live = new QLabel(QStringLiteral("<span style='color:#5cc95c'>●</span> ") + tr("Updating live"), content);
  m_live->setToolTip(tr("Progress, output and settings update while you work. Folder sizes are measured when the window opens and on Refresh."));
  head->addWidget(m_title, 1);
  head->addWidget(m_live, 0, Qt::AlignTop);
  v->addLayout(head);
  m_summary = new QLabel(content);
  m_summary->setStyleSheet(QStringLiteral("color: %1;").arg(muted().name()));
  v->addWidget(m_summary);

  m_warnings = new QFrame(content);
  m_warnings->setObjectName(QStringLiteral("projectInfoWarnings"));
  m_warnings->setStyleSheet(QStringLiteral("QFrame#projectInfoWarnings { background: %1; border: 1px solid %2; border-radius: 4px; }")
                                .arg(palette().color(QPalette::Window).lightness() < 128 ? QStringLiteral("#3d3320") : QStringLiteral("#fff4d6"),
                                     palette().color(QPalette::Window).lightness() < 128 ? QStringLiteral("#6b5626") : QStringLiteral("#e0b85a")));
  auto* w = new QHBoxLayout(m_warnings);
  w->setContentsMargins(12, 8, 12, 8);
  m_warningText = new QLabel(m_warnings);
  m_warningText->setWordWrap(true);
  m_relinkButton = new QPushButton(tr("Relink…"), m_warnings);
  connect(m_relinkButton, &QPushButton::clicked, this, [this] {
    if (m_actions.relink) m_actions.relink();
  });
  w->addWidget(m_warningText, 1);
  w->addWidget(m_relinkButton, 0, Qt::AlignTop);
  v->addSpacing(8);
  v->addWidget(m_warnings);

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
  m_exported = valueRow(v, tr("Exported"));
  m_pageSize = valueRow(v, tr("Page size"));
  m_clearCache = new QPushButton(tr("Clear cache…"));
  m_clearCache->setToolTip(tr("Delete the editing cache (fill zones, paper and tone bases). STA rebuilds these files when it needs them. Your project, scans and finished pages are not touched."));
  connect(m_clearCache, &QPushButton::clicked, this, [this] {
    const auto answer = QMessageBox::question(
        this, tr("Clear cache"),
        tr("Delete the editing cache (%1)?\n\nSTA rebuilds these files when it needs them, so the first visit to a page in Fill Zones takes longer again. "
           "Your project, scans and finished pages are not touched.")
            .arg(formatBytes(m_disk.editingCacheBytes)));
    if (answer != QMessageBox::Yes) return;
    if (m_actions.clearEditingCache && !m_actions.clearEditingCache()) {
      QMessageBox::information(this, tr("Clear cache"), tr("The cache can't be cleared while batch processing runs."));
    }
    measureDisk();
  });
  m_onDisk = valueRow(v, tr("On disk"), m_clearCache);

  auto* progressTitle = sectionTitle(tr("Progress"), v);
  progressTitle->setText(progressTitle->text() + QStringLiteral("  <span style='font-weight:normal; color:%1'>%2</span>").arg(muted().name(), tr("pages processed per stage")));
  progressTitle->setTextFormat(Qt::RichText);
  const QStringList stages{tr("1 Fix Orientation"), tr("2 Split Pages"), tr("3 Deskew"), tr("4 Select Content"), tr("5 Margins"), tr("6 Output")};
  for (int i = 0; i < 6; ++i) {
    auto* row = new QWidget(content);
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(6, 2, 6, 2);
    h->setSpacing(12);
    auto* name = new QLabel(stages[i], row);
    name->setFixedWidth(kLabelWidth);
    auto* bar = new QProgressBar(row);
    bar->setTextVisible(false);
    bar->setFixedHeight(8);
    bar->setStyleSheet(QStringLiteral("QProgressBar { border: none; border-radius: 4px; background: %1; } QProgressBar::chunk { border-radius: 4px; background: %2; }")
                           .arg(palette().color(QPalette::Window).lightness() < 128 ? QStringLiteral("#3e3e3e") : QStringLiteral("#dcdcdc"), accent::mark().name()));
    auto* count = new QLabel(row);
    count->setFixedWidth(80);
    count->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    h->addWidget(name);
    h->addWidget(bar, 1);
    h->addWidget(count);
    m_stageBars[i] = bar;
    m_stageCounts[i] = count;
    v->addWidget(row);
  }

  sectionTitle(tr("Settings overview"), v);
  m_modes = valueRow(v, tr("Output mode"));
  m_background = valueRow(v, tr("Background"));
  m_fillZones = valueRow(v, tr("Fill zones"));
  m_sizeFrom = valueRow(v, tr("Page size from"));
  v->addStretch(1);
  scroll->setWidget(content);
  outer->addWidget(scroll, 1);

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

void ProjectInfoDialog::refreshLive(const bool exact) {
  if (!m_actions.collect) return;
  m_info = m_actions.collect(exact);
  const ProjectInfo& i = m_info;
  const QLocale locale;

  m_title->setText(i.projectName.isEmpty() ? tr("Unsaved project") : i.projectName);
  QStringList summary;
  if (i.created.isValid()) {
    summary << tr("Begun %1%2").arg(locale.toString(i.created.date(), QLocale::ShortFormat), i.createdEstimated ? tr(" (estimated)") : QString());
  }
  if (i.projectFile.isEmpty()) {
    summary << tr("not saved yet");
  } else {
    summary << tr("last saved %1").arg(describeDay(i.lastSaved));
    if (i.unsaved) summary << QStringLiteral("<span style='color:#e0a83a'>%1</span>").arg(tr("unsaved changes"));
  }
  m_summary->setText(summary.join(QStringLiteral(" · ")));

  // Warnings: only what needs attention.
  QStringList warnings;
  if (!i.missingScans.isEmpty()) {
    QStringList names;
    for (int n = 0; n < std::min<qsizetype>(3, i.missingScans.size()); ++n) names << QFileInfo(i.missingScans[n]).fileName();
    warnings << tr("<b>%n scan(s) missing:</b> %1%2", nullptr, int(i.missingScans.size()))
                    .arg(names.join(QStringLiteral(", ")), i.missingScans.size() > 3 ? QStringLiteral(", …") : QString());
  }
  if (i.scanDpi.size() > 1) {
    QStringList parts;
    for (auto it = i.scanDpi.cbegin(); it != i.scanDpi.cend(); ++it) parts << tr("%1 at %2 DPI").arg(it.value()).arg(it.key());
    warnings << tr("<b>Mixed scan resolution:</b> %1.").arg(parts.join(QStringLiteral(", ")));
  }
  if (!i.missingBackgrounds.isEmpty()) {
    warnings << tr("<b>Background image missing:</b> %1").arg(i.missingBackgrounds.join(QStringLiteral(", ")).toHtmlEscaped());
  }
  if (m_diskMeasured && m_disk.freeBytes >= 0 && m_disk.freeBytes < 2LL * 1024 * 1024 * 1024) {
    warnings << tr("<b>Little free space</b> on %1: %2.").arg(m_disk.drive, formatBytes(m_disk.freeBytes));
  }
  m_warningText->setText(warnings.join(QStringLiteral("<br>")));
  m_warnings->setVisible(!warnings.isEmpty());
  m_relinkButton->setVisible(!i.missingScans.isEmpty());

  m_projectFile->setText(i.projectFile.isEmpty() ? tr("Not saved yet") : QDir::toNativeSeparators(i.projectFile));
  m_begun->setText(i.created.isValid()
                       ? locale.toString(i.created, QStringLiteral("dddd d MMMM yyyy, HH:mm")) + (i.createdEstimated ? tr(" (estimated from the project's oldest file)") : QString())
                       : tr("Not known"));
  m_lastSaved->setText(i.projectFile.isEmpty() ? tr("Not saved yet")
                                               : describeDay(i.lastSaved) + (i.unsaved ? tr(" · unsaved changes since") : QString()));

  QString folder = i.sourceFolders.isEmpty() ? QString() : QDir::toNativeSeparators(i.sourceFolders.first());
  m_sourceFolder->setText(folder);
  if (i.sourceFolders.size() > 1) {
    m_sourceFolder->setToolTip(tr("Scans come from %1 folders:\n%2").arg(i.sourceFolders.size()).arg(QDir::toNativeSeparators(i.sourceFolders.join(QLatin1Char('\n')))));
  }
  QStringList types;
  for (auto it = i.fileTypes.cbegin(); it != i.fileTypes.cend(); ++it) types << QStringLiteral("%1 %2").arg(it.value()).arg(it.key());
  m_scans->setText(tr("%1 files (%2) · %3%4")
                       .arg(i.scanFiles)
                       .arg(types.join(QStringLiteral(", ")), formatBytes(i.scanBytes),
                            i.sourceFolders.size() > 1 ? tr(" · from %1 folders").arg(i.sourceFolders.size()) : QString()));
  m_pages->setText(tr("%1 in the project").arg(i.pages));
  if (i.scanDpi.isEmpty()) {
    m_resolution->setText(tr("Not known"));
  } else if (i.scanDpi.size() == 1) {
    m_resolution->setText(tr("%1 DPI").arg(i.scanDpi.firstKey()));
  } else {
    QStringList parts;
    for (auto it = i.scanDpi.cbegin(); it != i.scanDpi.cend(); ++it) parts << tr("%1 files at %2 DPI").arg(it.value()).arg(it.key());
    m_resolution->setText(parts.join(QStringLiteral(" · ")));
  }

  m_outputFolder->setText(QDir::toNativeSeparators(i.outputDir));
  if (i.outputCurrent >= 0) {
    const int stale = i.pages - i.outputCurrent;
    m_exported->setText(stale > 0 ? tr("%1 of %2 up to date · <span style='color:#e0a83a'>%3 not up to date</span>").arg(i.outputCurrent).arg(i.pages).arg(stale)
                                  : tr("All %1 pages up to date").arg(i.pages));
  } else {
    m_exported->setText(tr("%1 of %2 pages exported").arg(i.outputExported).arg(i.pages));
  }
  QString size = i.pageSizeMM.isEmpty() ? tr("Not set yet")
                                        : tr("%1 × %2 mm").arg(qRound(i.pageSizeMM.width())).arg(qRound(i.pageSizeMM.height()));
  if (i.outputDpi.size() == 1) {
    size += tr(" · %1 DPI").arg(i.outputDpi.firstKey());
  } else if (i.outputDpi.size() > 1) {
    QStringList parts;
    for (auto it = i.outputDpi.cbegin(); it != i.outputDpi.cend(); ++it) parts << tr("%1 × %2 DPI").arg(it.value()).arg(it.key());
    size += QStringLiteral(" · ") + parts.join(QStringLiteral(", "));
  }
  m_pageSize->setText(size);

  for (int s = 0; s < 6; ++s) {
    m_stageBars[s]->setRange(0, std::max(1, i.pages));
    m_stageBars[s]->setValue(std::min(i.stageDone[s], i.pages));
    m_stageCounts[s]->setText(QStringLiteral("%1 / %2").arg(i.stageDone[s]).arg(i.pages));
  }

  m_modes->setText(i.modes.isEmpty() ? tr("Not set yet") : joinCounts(i.modes));
  if (i.backgroundPages == 0) {
    m_background->setText(tr("Off"));
  } else {
    QStringList names;
    for (const QString& file : i.backgroundFiles) names << QFileInfo(file).fileName();
    m_background->setText(tr("On for %1 pages: %2").arg(i.backgroundPages).arg(names.join(QStringLiteral(", ")).toHtmlEscaped()));
  }
  m_fillZones->setText(i.fillZonePages == 0 && i.presets.isEmpty()
                           ? tr("None")
                           : tr("%1 pages%2").arg(i.fillZonePages).arg(i.presets.isEmpty() ? QString() : tr(" · presets: %1").arg(i.presets.join(QStringLiteral(", ")).toHtmlEscaped())));
  m_sizeFrom->setText(i.sizeExcluded == 0 ? tr("All %1 pages").arg(i.sizeIncluded)
                                          : tr("%1 pages · %2 excluded").arg(i.sizeIncluded).arg(i.sizeExcluded));
  updateDiskLabels();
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
        if (sub == QLatin1String("thumbs")) disk.thumbnailBytes += bytes;
        else disk.editingCacheBytes += bytes;
      }
      const QStorageInfo storage(outDir);
      if (storage.isValid()) {
        disk.freeBytes = storage.bytesAvailable();
        disk.drive = QDir::toNativeSeparators(storage.rootPath());
      }
    }
    QMetaObject::invokeMethod(qApp, [self, generation, disk] {
      if (self) self->diskMeasuredResult(generation, disk);
    }, Qt::QueuedConnection);
  });
  connect(thread, &QThread::finished, thread, &QObject::deleteLater);
  thread->start(QThread::LowPriority);
}

void ProjectInfoDialog::diskMeasuredResult(quint64 generation, const DiskInfo& disk) {
  if (generation != m_diskGeneration) return;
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
    parts << tr("pages %1").arg(formatBytes(m_disk.outputBytes));
    parts << tr("editing cache %1").arg(formatBytes(m_disk.editingCacheBytes));
    parts << tr("thumbnails %1").arg(formatBytes(m_disk.thumbnailBytes));
    if (m_disk.freeBytes >= 0) parts << tr("%1 free on %2").arg(formatBytes(m_disk.freeBytes), m_disk.drive);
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
  m_age->setText(minutes < 1 ? tr("Folder sizes measured just now") : tr("Folder sizes measured %n minute(s) ago", nullptr, int(minutes)));
}

QString ProjectInfoDialog::summaryText() const {
  const ProjectInfo& i = m_info;
  auto plain = [](const QLabel* label) {
    QString text = label->text();
    text.replace(QStringLiteral("<br>"), QStringLiteral("\n"));
    text.remove(QRegularExpression(QStringLiteral("<[^>]*>")));
    return text;
  };
  QStringList lines;
  lines << (i.projectName.isEmpty() ? tr("Unsaved project") : i.projectName);
  lines << tr("Project file: %1").arg(plain(m_projectFile));
  lines << tr("Begun: %1").arg(plain(m_begun));
  lines << tr("Last saved: %1").arg(plain(m_lastSaved));
  lines << tr("Source folder: %1").arg(plain(m_sourceFolder));
  lines << tr("Scans: %1").arg(plain(m_scans));
  lines << tr("Pages: %1").arg(plain(m_pages));
  lines << tr("Resolution: %1").arg(plain(m_resolution));
  lines << tr("Output folder: %1").arg(plain(m_outputFolder));
  lines << tr("Exported: %1").arg(plain(m_exported));
  lines << tr("Page size: %1").arg(plain(m_pageSize));
  lines << tr("On disk: %1").arg(plain(m_onDisk));
  for (int s = 0; s < 6; ++s) lines << tr("Stage %1: %2").arg(s + 1).arg(m_stageCounts[s]->text());
  lines << tr("Output mode: %1").arg(plain(m_modes));
  lines << tr("Background: %1").arg(plain(m_background));
  lines << tr("Fill zones: %1").arg(plain(m_fillZones));
  lines << tr("Page size from: %1").arg(plain(m_sizeFrom));
  if (m_warnings->isVisible()) lines << tr("Warnings: %1").arg(plain(m_warningText));
  return lines.join(QLatin1Char('\n'));
}
