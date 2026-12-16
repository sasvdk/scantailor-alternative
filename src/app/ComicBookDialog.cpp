#include "ComicBookDialog.h"

#include "Utils.h"

#include <algorithm>

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include "Accent.h"
#include "ApplicationSettings.h"
#include "ColorSchemeManager.h"
#include "ImageLoader.h"
#include "PictureReadability.h"
#include "ShowInExplorer.h"
#include "SourceImageOpener.h"

namespace {
const char* kSlotMime = "application/x-sta-comic-cover-slot";
// A thumbnail dragged from the page list (1.0.82): its scan becomes the cover.
const char* kPageMime = "application/x-scantailor-alternative-page";

QStringList imageFiles(const QMimeData* mime) {
  QStringList files;
  if (!mime || !mime->hasUrls())
    return files;
  for (const QUrl& url : mime->urls()) {
    if (!url.isLocalFile())
      continue;
    const QString path = url.toLocalFile();
    if (comic::isCoverExtension(QFileInfo(path).suffix())) {
      files << path;
    }
  }
  return files;
}

bool isJpeg(const QString& path) {
  const QString suffix = QFileInfo(path).suffix().toLower();
  return suffix == QLatin1String("jpg") || suffix == QLatin1String("jpeg");
}

QPixmap stepIcon(int state, const QColor& accent) {  // 0 waiting, 1 working, 2 done
  QPixmap pixmap(QSize(36, 36));
  pixmap.fill(Qt::transparent);
  QPainter p(&pixmap);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(2, 2);
  if (state == 2) {
    p.setPen(Qt::NoPen);
    p.setBrush(accent::mark());
    p.drawEllipse(QRectF(1, 1, 16, 16));
    p.setPen(QPen(accent::onMark(), 1.8));
    const QPointF tick[] = {QPointF(5, 9.5), QPointF(7.5, 12), QPointF(13, 6.5)};
    p.drawPolyline(tick, 3);
  } else {
    p.setPen(QPen(state == 1 ? accent : QColor(0x80, 0x80, 0x80), state == 1 ? 2.0 : 1.4));
    p.setBrush(Qt::NoBrush);
    if (state == 1)
      p.drawArc(QRectF(2, 2, 14, 14), 90 * 16, -270 * 16);
    else
      p.drawEllipse(QRectF(2, 2, 14, 14));
  }
  return pixmap;
}

// The file manager has a different name on each system; the Windows text keeps its old translations.
QString showFileText() {
  switch (explorer::fileManager()) {
    case explorer::FileManager::Finder:
      return ComicBookDialog::tr("Show in Finder");
    case explorer::FileManager::Generic:
      return ComicBookDialog::tr("Show in File Manager");
    case explorer::FileManager::Explorer:
      break;
  }
  return ComicBookDialog::tr("Show in Explorer");
}
}  // namespace

namespace comic_ui {
// One cover slot: shows the cover, takes dropped files and tiles dragged from other slots.
class CoverTile : public QFrame {
 public:
  CoverTile(int slot, QWidget* parent) : QFrame(parent), m_slot(slot) {
    setAcceptDrops(true);
    setObjectName(QStringLiteral("coverTile-") + comic::slotCode(slot));
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(6, 6, 6, 6);
    v->setSpacing(3);
    m_title = new QLabel(QStringLiteral("<b>%1</b> · %2").arg(comic::slotTitle(slot), comic::slotCode(slot)), this);
    m_title->setAlignment(Qt::AlignHCenter);
    m_thumb = new QLabel(this);
    m_thumb->setFixedSize(84, 112);
    m_thumb->setAlignment(Qt::AlignCenter);
    m_thumb->setWordWrap(true);
    m_file = new QLabel(this);
    m_file->setAlignment(Qt::AlignHCenter);
    m_badge = new QLabel(this);
    m_badge->setAlignment(Qt::AlignHCenter);
    QFont small = m_badge->font();
    small.setPointSizeF(small.pointSizeF() * 0.85);
    m_badge->setFont(small);
    m_file->setFont(small);
    v->addWidget(m_title);
    v->addWidget(m_thumb, 0, Qt::AlignHCenter);
    v->addWidget(m_file);
    v->addWidget(m_badge);
    m_hold.setSingleShot(true);
    m_hold.setInterval(300);
    QObject::connect(&m_hold, &QTimer::timeout, [this] {
      if (m_path.isEmpty() || !(QApplication::mouseButtons() & Qt::LeftButton) || !preview)
        return;
      m_previewing = true;
      preview(m_slot, true);
    });
    updateToolTip();
  }

  std::function<void(int slot, const QStringList& files)> filesDropped;  // slot -1: sort several files
  std::function<void(int from, int to)> moved;
  std::function<void(int slot, const QByteArray& page)> pageDropped;
  std::function<void(int slot)> choose, remove, open, edit, label;
  std::function<void(int slot, bool show)> preview;  // the cover large while the mouse button is held

  void setCover(const QString& path,
                const QPixmap& thumb,
                const QString& badge,
                const QColor& badgeColor,
                const QColor& mutedColor) {
    m_path = path;
    if (path.isEmpty()) {
      m_thumb->setPixmap(QPixmap());
      m_thumb->setText(QObject::tr("Drop a file here"));
      m_thumb->setStyleSheet(QStringLiteral("color: %1;").arg(mutedColor.name()));
      m_file->setText(QObject::tr("Empty"));
      m_file->setToolTip(QString());
    } else {
      m_thumb->setText(QString());
      m_thumb->setPixmap(thumb);
      m_file->setText(m_file->fontMetrics().elidedText(QFileInfo(path).fileName(), Qt::ElideMiddle, 124));
      m_file->setToolTip(QDir::toNativeSeparators(path));
    }
    m_badge->setText(badge);
    m_badge->setStyleSheet(QStringLiteral("color: %1;").arg(badgeColor.name()));
    updateToolTip();
    update();
  }

 protected:
  void paintEvent(QPaintEvent* event) override {
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool darkScheme = ColorSchemeManager::isDarkPalette(palette());
    if (m_dropTarget) {
      p.setPen(QPen(accent::mark(), 2));
      p.setBrush(accent::tint());
    } else if (m_path.isEmpty()) {
      p.setPen(QPen(darkScheme ? QColor(0x60, 0x60, 0x60) : QColor(0xb0, 0xb0, 0xb0), 1.5, Qt::DashLine));
      p.setBrush(Qt::NoBrush);
    } else {
      p.setPen(Qt::NoPen);
      p.setBrush(m_hover ? (darkScheme ? QColor(255, 255, 255, 14) : QColor(0, 0, 0, 10)) : Qt::transparent);
    }
    p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 5, 5);
  }
  void enterEvent(QEnterEvent* e) override {
    m_hover = true;
    update();
    QFrame::enterEvent(e);
  }
  void leaveEvent(QEvent* e) override {
    m_hover = false;
    update();
    QFrame::leaveEvent(e);
  }
  void mousePressEvent(QMouseEvent* e) override {
    if (e->button() == Qt::LeftButton) {
      m_pressPos = e->position().toPoint();
      if (!m_path.isEmpty())
        m_hold.start();
    }
    QFrame::mousePressEvent(e);
  }
  void mouseReleaseEvent(QMouseEvent* e) override {
    endHold();
    QFrame::mouseReleaseEvent(e);
  }
  void hideEvent(QHideEvent* e) override {
    endHold();
    QFrame::hideEvent(e);
  }
  void mouseMoveEvent(QMouseEvent* e) override {
    if (!(e->buttons() & Qt::LeftButton) || m_path.isEmpty() || m_previewing)
      return;
    if ((e->position().toPoint() - m_pressPos).manhattanLength() < QApplication::startDragDistance())
      return;
    m_hold.stop();
    auto* mime = new QMimeData;
    mime->setData(QString::fromLatin1(kSlotMime), QByteArray::number(m_slot));
    auto* drag = new QDrag(this);
    drag->setMimeData(mime);
    if (const QPixmap thumb = m_thumb->pixmap(); !thumb.isNull()) {
      drag->setPixmap(thumb.scaled(thumb.size() * 0.7, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    drag->exec(Qt::MoveAction);
  }
  void mouseDoubleClickEvent(QMouseEvent* e) override {
    endHold();
    if (e->button() != Qt::LeftButton)
      return;
    if (m_path.isEmpty()) {
      if (choose)
        choose(m_slot);
    } else if (open) {
      open(m_slot);
    }
  }
  void contextMenuEvent(QContextMenuEvent* e) override {
    QMenu menu(this);
    QAction* opener = menu.addAction(QObject::tr("Open"));
    opener->setEnabled(!m_path.isEmpty());
    QAction* editor = menu.addAction(QObject::tr("Edit"));
    editor->setToolTip(QObject::tr("Open in the image editor set in Settings"));
    editor->setEnabled(!m_path.isEmpty());
    QAction* labelAction = menu.addAction(QObject::tr("Label in file names…"));
    QAction* pick = menu.addAction(QObject::tr("Choose…"));
    QAction* clear = menu.addAction(QObject::tr("Remove"));
    clear->setEnabled(!m_path.isEmpty());
    QAction* chosen = menu.exec(e->globalPos());
    if (chosen == opener && open)
      open(m_slot);
    if (chosen == editor && edit)
      edit(m_slot);
    if (chosen == pick && choose)
      choose(m_slot);
    if (chosen == labelAction && label)
      label(m_slot);
    if (chosen == clear && remove)
      remove(m_slot);
  }
  void dragEnterEvent(QDragEnterEvent* e) override {
    if (accepts(e->mimeData())) {
      e->acceptProposedAction();
      m_dropTarget = true;
      update();
    }
  }
  void dragLeaveEvent(QDragLeaveEvent*) override {
    m_dropTarget = false;
    update();
  }
  void dropEvent(QDropEvent* e) override {
    m_dropTarget = false;
    update();
    const QMimeData* mime = e->mimeData();
    if (mime->hasFormat(QString::fromLatin1(kSlotMime))) {
      const int from = mime->data(QString::fromLatin1(kSlotMime)).toInt();
      if (from != m_slot && moved)
        moved(from, m_slot);
      e->acceptProposedAction();
      return;
    }
    if (mime->hasFormat(QString::fromLatin1(kPageMime)) && pageDropped) {
      pageDropped(m_slot, mime->data(QString::fromLatin1(kPageMime)));
      e->acceptProposedAction();
      return;
    }
    const QStringList files = imageFiles(mime);
    if (files.isEmpty() || !filesDropped)
      return;
    filesDropped(m_slot, files);
    e->acceptProposedAction();
  }

 private:
  bool accepts(const QMimeData* mime) const {
    if (mime->hasFormat(QString::fromLatin1(kSlotMime))) {
      return mime->data(QString::fromLatin1(kSlotMime)).toInt() != m_slot;
    }
    if (mime->hasFormat(QString::fromLatin1(kPageMime)))
      return bool(pageDropped);
    return !imageFiles(mime).isEmpty();
  }
  void endHold() {
    m_hold.stop();
    if (m_previewing) {
      m_previewing = false;
      if (preview)
        preview(m_slot, false);
    }
  }
  void updateToolTip() {
    setToolTip(m_path.isEmpty()
                   ? QObject::tr("Drop a JPG, PSD or TIFF file here, or double-click to choose one.")
                   : QObject::tr("Hold the mouse button to see the cover large. Double-click opens it in its program. "
                                 "Drag it onto another slot to move or swap it. Right-click for more."));
  }

  int m_slot;
  QString m_path;
  QLabel *m_title, *m_thumb, *m_file, *m_badge;
  QPoint m_pressPos;
  QTimer m_hold;
  bool m_previewing = false;
  bool m_dropTarget = false;
  bool m_hover = false;
};


// The cover row: several files dropped anywhere on it are sorted into the slots.
class CoverRow : public QFrame {
 public:
  explicit CoverRow(QWidget* parent) : QFrame(parent) { setAcceptDrops(true); }
  std::function<void(const QStringList& files)> filesDropped;

 protected:
  void dragEnterEvent(QDragEnterEvent* e) override {
    if (!imageFiles(e->mimeData()).isEmpty())
      e->acceptProposedAction();
  }
  void dropEvent(QDropEvent* e) override {
    const QStringList files = imageFiles(e->mimeData());
    if (!files.isEmpty() && filesDropped) {
      filesDropped(files);
      e->acceptProposedAction();
    }
  }
};
}  // namespace comic_ui

using comic_ui::CoverRow;
using comic_ui::CoverTile;

ComicBookDialog::ComicBookDialog(QWidget* parent, Context context) : QDialog(parent), m_ctx(std::move(context)) {
  setObjectName(QStringLiteral("comicBookDialog"));
  setWindowTitle(tr("Create comic book file"));
  setModal(false);
  m_export = new ComicBookExport(this);
  connect(m_export, &ComicBookExport::progress, this, &ComicBookDialog::onProgress);
  connect(m_export, &ComicBookExport::finished, this, &ComicBookDialog::onFinished);
  build();
  resize(800, 660);
}

bool ComicBookDialog::dark() const {
  return ColorSchemeManager::isDarkPalette(palette());
}

QColor ComicBookDialog::accent() const {
  return accent::text();
}

QColor ComicBookDialog::muted() const {
  const QColor text = palette().color(QPalette::WindowText), back = palette().color(QPalette::Window);
  return QColor((back.red() * 3 + text.red() * 7) / 10, (back.green() * 3 + text.green() * 7) / 10,
                (back.blue() * 3 + text.blue() * 7) / 10);
}

bool ComicBookDialog::exportRunning() const {
  return m_export && m_export->running();
}

void ComicBookDialog::build() {
  auto* outer = new QVBoxLayout(this);
  outer->setContentsMargins(0, 0, 0, 0);
  m_stack = new QStackedWidget(this);
  m_stack->addWidget(buildSetupPage());
  m_stack->addWidget(buildProgressPage());
  m_stack->addWidget(buildDonePage());
  outer->addWidget(m_stack);
}

QLabel* ComicBookDialog::sectionLabel(const QString& title, QWidget* parent) const {
  auto* label = new QLabel(title.toUpper(), parent);
  QFont font = label->font();
  font.setPointSizeF(font.pointSizeF() * 0.85);
  label->setFont(font);
  label->setStyleSheet(QStringLiteral("color: %1; font-weight: bold;").arg(accent().name()));
  return label;
}

QFont ComicBookDialog::previewFont() const {
  QFont mono(QStringLiteral("Cascadia Mono"));
  mono.setStyleHint(QFont::Monospace);
  mono.setPointSizeF(font().pointSizeF() * 0.9);
  return mono;
}

QWidget* ComicBookDialog::buildSetupPage() {
  auto* page = new QWidget(this);
  auto* pageLayout = new QVBoxLayout(page);
  pageLayout->setContentsMargins(0, 0, 0, 0);
  pageLayout->setSpacing(0);
  auto* scroll = new QScrollArea(page);
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  auto* content = new QWidget(scroll);
  auto* v = new QVBoxLayout(content);
  v->setContentsMargins(18, 12, 18, 8);
  v->setSpacing(8);

  addCoversHeader(content, v);
  addCoverRow(content, v);
  addCoverStatusFrames(content, v);
  addIssueDetails(content, v);
  auto* columns = new QHBoxLayout();
  columns->setSpacing(18);
  columns->addLayout(buildNamesColumn(content), 1);
  columns->addLayout(buildJpgColumn(content), 1);
  v->addLayout(columns);
  addArchiveSection(content, v);
  v->addStretch(1);
  scroll->setWidget(content);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);  // the window is never narrower than the content
  pageLayout->addWidget(scroll, 1);
  m_scroll = scroll;
  m_content = content;
  addFooter(page, pageLayout);
  return page;
}

// Covers and reading order: the heading with its buttons, and the notice line.
void ComicBookDialog::addCoversHeader(QWidget* content, QVBoxLayout* v) {
  auto* coversHead = new QHBoxLayout();
  coversHead->addWidget(sectionLabel(tr("Covers and reading order"), content), 1);
  auto* addCovers = new QPushButton(tr("Add covers…"), content);
  addCovers->setToolTip(tr("Choose one to four cover files; STA sorts them by their names"));
  connect(addCovers, &QPushButton::clicked, this, &ComicBookDialog::chooseCoverFiles);
  coversHead->addWidget(addCovers);
  createDefaultsButton(content);
  coversHead->addWidget(m_defaults);
  v->addLayout(coversHead);
  m_notice = new QLabel(content);
  m_notice->setObjectName(QStringLiteral("comicNotice"));
  m_notice->setWordWrap(true);
  m_notice->setStyleSheet(
      QStringLiteral("QLabel#comicNotice { background: %1; border-radius: 4px; padding: 5px 10px; }")
          .arg(accent::tint().name()));
  m_notice->hide();
  v->addWidget(m_notice);
}

void ComicBookDialog::chooseCoverFiles() {
  const QStringList files = QFileDialog::getOpenFileNames(
      this, tr("Add covers"), m_ctx.projectFolder ? m_ctx.projectFolder() : QString(), coverFileFilter());
  if (!files.isEmpty())
    addCoverFiles(files);
}

// Defaults for new projects (1.0.41): kept in STA's settings, like the JPG profiles.
void ComicBookDialog::createDefaultsButton(QWidget* content) {
  m_defaults = new QToolButton(content);
  m_defaults->setObjectName(QStringLiteral("comicDefaults"));
  m_defaults->setText(tr("Defaults"));
  m_defaults->setPopupMode(QToolButton::InstantPopup);
  m_defaults->setToolTip(tr("Names, labels, format and JPG settings that new projects start with"));
  auto* menu = new QMenu(m_defaults);
  menu->addAction(tr("Save as default for new projects"), this, [this] { saveAsDefaultForNewProjects(); });
  menu->addAction(tr("Reset to my defaults"), this, [this] { resetToMyDefaults(); });
  menu->addSeparator();
  menu->addAction(tr("STA's original settings"), this, [this] { resetToOriginalSettings(); });
  m_defaults->setMenu(menu);
  m_defaults->setMinimumWidth(m_defaults->sizeHint().width() + 16);  // room for the menu arrow
}

void ComicBookDialog::saveAsDefaultForNewProjects() {
  comic::saveDefaults(m_s);
  showNotice(
      tr("Saved as the default for new projects: both name patterns, labels and digits, %1, the JPG settings, Keep "
         "the JPG files and "
         "ComicInfo.xml%2.")
          .arg(m_s.cbz ? QStringLiteral("CBZ") : QStringLiteral("CBR"),
               m_s.publisher.trimmed().isEmpty() ? QString() : tr(", publisher %1").arg(m_s.publisher.trimmed())));
}

void ComicBookDialog::resetToMyDefaults() {
  m_s = comic::withDefaults(m_s, comic::loadDefaults());
  syncFields();
  commit();
  showNotice(tr("Back to your defaults. Covers, folder and issue details stay this project's."));
}

void ComicBookDialog::resetToOriginalSettings() {
  m_s = comic::withDefaults(m_s, comic::Settings());
  syncFields();
  commit();
  showNotice(tr("Back to STA's original: {project} for the comic book file, {project} {n}{cover} inside."));
}

// The four cover slots with the page stack between the inner covers, in a dashed drop frame.
void ComicBookDialog::addCoverRow(QWidget* content, QVBoxLayout* v) {
  auto* row = new CoverRow(content);
  row->setObjectName(QStringLiteral("comicCoverRow"));
  row->setStyleSheet(QStringLiteral("QFrame#comicCoverRow { border: 1px dashed %1; border-radius: 6px; }")
                         .arg(dark() ? QStringLiteral("#4f4f4f") : QStringLiteral("#c4c4c4")));
  row->filesDropped = [this](const QStringList& files) { addCoverFiles(files); };
  auto* rowLayout = new QHBoxLayout(row);
  rowLayout->setContentsMargins(6, 6, 6, 6);
  rowLayout->setSpacing(6);
  createCoverTile(comic::FC, row, rowLayout);
  createCoverTile(comic::IFC, row, rowLayout);
  rowLayout->addWidget(buildPagesCard(row), 1);
  createCoverTile(comic::IBC, row, rowLayout);
  createCoverTile(comic::BC, row, rowLayout);
  v->addWidget(row);
}

void ComicBookDialog::createCoverTile(int slot, QWidget* row, QHBoxLayout* rowLayout) {
  auto* tile = new CoverTile(slot, row);
  tile->filesDropped = [this](int target, const QStringList& files) { onCoverFilesDropped(target, files); };
  tile->moved = [this](int from, int to) { moveCover(from, to); };
  tile->pageDropped = [this](int target, const QByteArray& page) {
    // After the drag has ended: the page is taken out of the project's page list.
    QTimer::singleShot(0, this, [this, target, page] { pageToCover(target, page); });
  };
  tile->choose = [this](int s) { chooseCoverFile(s); };
  tile->remove = [this](int s) { setCoverFile(s, QString()); };
  tile->open = [this](int s) { openCover(s); };
  tile->edit = [this](int s) { editCover(s); };
  tile->label = [this](int s) { editLabel(s); };
  tile->preview = [this](int s, bool show) { showCoverPreview(s, show); };
  m_tiles[size_t(slot)] = tile;
  rowLayout->addWidget(tile, 1);
}

void ComicBookDialog::onCoverFilesDropped(int target, const QStringList& files) {
  if (target >= 0 && files.size() == 1)
    setCoverFile(target, files.first());
  else
    addCoverFiles(files, target);  // several files on a slot fill it and the slots after it
}

void ComicBookDialog::chooseCoverFile(int slot) {
  const QString file = QFileDialog::getOpenFileName(
      this, tr("Choose the %1 cover").arg(comic::slotTitle(slot).toLower()),
      m_s.covers[slot].isEmpty() && m_ctx.projectFolder ? m_ctx.projectFolder()
                                                        : QFileInfo(m_s.covers[slot]).absolutePath(),
      coverFileFilter());
  if (!file.isEmpty())
    setCoverFile(slot, file);
}

// The card between the inner covers: a drawn page stack, the page count and a format badge.
QFrame* ComicBookDialog::buildPagesCard(QWidget* row) {
  auto* pages = new QFrame(row);
  auto* pv = new QVBoxLayout(pages);
  pv->setContentsMargins(6, 6, 6, 6);
  pv->setSpacing(3);
  auto* title = new QLabel(tr("<b>Pages</b>"), pages);
  title->setAlignment(Qt::AlignHCenter);
  auto* art = new QLabel(pages);
  art->setFixedSize(84, 112);
  art->setPixmap(pagesStackPixmap());
  m_pagesCount = new QLabel(pages);
  m_pagesCount->setAlignment(Qt::AlignHCenter);
  auto* badge = new QLabel(tr("TIFF · converted"), pages);
  badge->setAlignment(Qt::AlignHCenter);
  QFont small = badge->font();
  small.setPointSizeF(small.pointSizeF() * 0.85);
  badge->setFont(small);
  m_pagesCount->setFont(small);
  badge->setStyleSheet(QStringLiteral("color: %1;").arg(muted().name()));
  pv->addWidget(title);
  pv->addWidget(art, 0, Qt::AlignHCenter);
  pv->addWidget(m_pagesCount);
  pv->addWidget(badge);
  return pages;
}

QPixmap ComicBookDialog::pagesStackPixmap() const {
  QPixmap stack(QSize(168, 224));
  stack.fill(Qt::transparent);
  {
    QPainter p(&stack);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor edge = palette().color(QPalette::Window);
    for (int i = 0; i < 3; ++i) {
      p.setPen(QPen(edge, 2));
      p.setBrush(QColor(0xbd + i * 0x18, 0xbd + i * 0x18, 0xbd + i * 0x18));
      p.drawRect(QRectF(40 - i * 16, 8 + i * 16, 112, 176));
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x8a, 0x8a, 0x8a));
    for (int line = 0; line < 4; ++line) {
      p.drawRect(QRectF(20, 60 + line * 14, 38, 6));
      p.drawRect(QRectF(66, 60 + line * 14, 38, 6));
    }
    p.drawRect(QRectF(20, 124, 84, 60));
  }
  return stack.scaled(84, 112, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

// The drop hint, the "covers assigned" bar with Undo, and the "pages not up to date" bar.
void ComicBookDialog::addCoverStatusFrames(QWidget* content, QVBoxLayout* v) {
  auto* hint
      = new QLabel(tr("Drop files on a slot: several fill that slot and the empty slots after it, in name order. "
                      "Dropped between the slots, STA sorts them by their names. "
                      "Drag a cover onto an empty slot to move it, or onto another cover to swap the two. Empty slots "
                      "are left out."),
                   content);
  hint->setWordWrap(true);
  hint->setStyleSheet(QStringLiteral("color: %1;").arg(muted().name()));
  v->addWidget(hint);
  createAssignedFrame(content);
  v->addWidget(m_assigned);
  createWarningFrame(content);
  v->addWidget(m_warning);
}

void ComicBookDialog::createAssignedFrame(QWidget* content) {
  m_assigned = new QFrame(content);
  m_assigned->setObjectName(QStringLiteral("comicAssigned"));
  m_assigned->setStyleSheet(QStringLiteral("QFrame#comicAssigned { background: %1; border-radius: 4px; }")
                                .arg(dark() ? QStringLiteral("#1f3434") : QStringLiteral("#e3f3f3")));
  auto* assignedLayout = new QHBoxLayout(m_assigned);
  assignedLayout->setContentsMargins(10, 4, 6, 4);
  m_assignedText = new QLabel(m_assigned);
  m_assignedText->setWordWrap(true);
  auto* undo = new QPushButton(tr("Undo"), m_assigned);
  connect(undo, &QPushButton::clicked, this, &ComicBookDialog::undoCovers);
  assignedLayout->addWidget(m_assignedText, 1);
  assignedLayout->addWidget(undo, 0, Qt::AlignVCenter);
  m_assigned->setVisible(false);
}

void ComicBookDialog::createWarningFrame(QWidget* content) {
  m_warning = new QFrame(content);
  m_warning->setObjectName(QStringLiteral("comicWarning"));
  m_warning->setStyleSheet(
      QStringLiteral("QFrame#comicWarning { background: %1; border: 1px solid %2; border-radius: 4px; }")
          .arg(dark() ? QStringLiteral("#3d3320") : QStringLiteral("#fff4d6"),
               dark() ? QStringLiteral("#6b5626") : QStringLiteral("#e0b85a")));
  auto* warningLayout = new QHBoxLayout(m_warning);
  warningLayout->setContentsMargins(10, 4, 6, 4);
  m_warningText = new QLabel(m_warning);
  m_warningText->setWordWrap(true);
  m_processButton = new QPushButton(tr("Process pages"), m_warning);
  m_processButton->setObjectName(QStringLiteral("comicProcessPages"));
  m_processButton->setToolTip(
      tr("Process the pages that are not up to date in the background. This window stays open."));
  connect(m_processButton, &QPushButton::clicked, this, &ComicBookDialog::onProcessButtonClicked);
  warningLayout->addWidget(m_warningText, 1);
  warningLayout->addWidget(m_processButton, 0, Qt::AlignVCenter);
}

void ComicBookDialog::onProcessButtonClicked() {
  if (m_processing) {
    if (m_ctx.stopProcessing)
      m_ctx.stopProcessing();
    return;
  }
  if (!m_ctx.processPages)
    return;
  m_processing = true;
  m_processButton->setText(tr("Stop"));
  m_processButton->setToolTip(tr("Stop after the page that is being processed"));
  m_warningText->setText(tr("<b>Processing the pages</b> in the background…"));
  refreshCount();
  m_ctx.processPages();
}

// Issue details: for the name patterns, and for ComicInfo.xml when that is ticked.
void ComicBookDialog::addIssueDetails(QWidget* content, QVBoxLayout* v) {
  v->addWidget(sectionLabel(tr("Issue details"), content));
  auto* grid = new QGridLayout();
  grid->setHorizontalSpacing(8);
  grid->setVerticalSpacing(2);
  struct Field {
    QString label;
    QLineEdit** edit;
    QString comic::Settings::* member;
    int stretch;
  };
  const Field fields[] = {{tr("Series"), &m_series, &comic::Settings::series, 5},
                          {tr("Volume"), &m_volume, &comic::Settings::volume, 1},
                          {tr("Number"), &m_number, &comic::Settings::number, 1},
                          {tr("Year"), &m_year, &comic::Settings::year, 1},
                          {tr("Month"), &m_month, &comic::Settings::month, 1},
                          {tr("Day"), &m_day, &comic::Settings::day, 1},
                          {tr("Publisher"), &m_publisher, &comic::Settings::publisher, 4}};
  int col = 0;
  for (const Field& field : fields) {
    auto* label = new QLabel(field.label, content);
    QFont small = label->font();
    small.setPointSizeF(small.pointSizeF() * 0.9);
    label->setFont(small);
    label->setStyleSheet(QStringLiteral("color: %1;").arg(muted().name()));
    *field.edit = new QLineEdit(content);
    (*field.edit)->setMinimumWidth(field.stretch > 1 ? 90 : 46);
    (*field.edit)->setObjectName(QStringLiteral("comicInfo") + field.label);
    label->setBuddy(*field.edit);
    const auto member = field.member;
    connect(*field.edit, &QLineEdit::textEdited, this, [this, member](const QString& text) {
      m_s.*member = text;
      commit();
    });
    grid->addWidget(label, 0, col);
    grid->addWidget(*field.edit, 1, col);
    grid->setColumnStretch(col, field.stretch);
    ++col;
  }
  v->addLayout(grid);
}

// Left column of the two below the issue details: the pattern and spaces of the files inside.
QVBoxLayout* ComicBookDialog::buildNamesColumn(QWidget* content) {
  auto* names = new QVBoxLayout();
  names->setSpacing(5);
  names->addWidget(sectionLabel(tr("File names inside the comic"), content));
  names->addLayout(buildPatternRow(content));
  names->addLayout(buildSpacesRow(content));
  m_preview = new QLabel(content);
  m_preview->setObjectName(QStringLiteral("comicNamePreview"));
  m_preview->setFont(previewFont());
  m_preview->setTextInteractionFlags(Qt::TextSelectableByMouse);
  m_preview->setStyleSheet(
      QStringLiteral(
          "QLabel#comicNamePreview { background: %1; border: 1px solid %2; border-radius: 4px; padding: 5px 7px; }")
          .arg(dark() ? QStringLiteral("#232323") : QStringLiteral("#ffffff"),
               dark() ? QStringLiteral("#444444") : QStringLiteral("#cfcfcf")));
  names->addWidget(m_preview);
  m_innerWarnings = new QLabel(content);
  m_innerWarnings->setObjectName(QStringLiteral("comicInnerWarnings"));
  m_innerWarnings->setWordWrap(true);
  m_innerWarnings->setStyleSheet(
      QStringLiteral("color: %1;").arg(dark() ? QStringLiteral("#f0c46a") : QStringLiteral("#8a5a00")));
  names->addWidget(m_innerWarnings);
  names->addStretch(1);
  return names;
}

QHBoxLayout* ComicBookDialog::buildPatternRow(QWidget* content) {
  auto* patternRow = new QHBoxLayout();
  auto* patternLabel = new QLabel(tr("Pattern"), content);
  patternLabel->setFixedWidth(52);
  m_pattern = new QLineEdit(content);
  m_pattern->setObjectName(QStringLiteral("comicInnerPattern"));
  m_pattern->setToolTip(
      tr("Codes ▾ lists the codes with their values. {n} is the number in reading order, {cover} a space and the "
         "cover label."));
  patternLabel->setBuddy(m_pattern);
  connect(m_pattern, &QLineEdit::textEdited, this, [this](const QString& text) {
    m_s.pattern = text;
    commit();
  });
  patternRow->addWidget(patternLabel);
  patternRow->addWidget(m_pattern, 1);
  m_innerCodes = codesButton(m_pattern, true, content);
  patternRow->addWidget(m_innerCodes);
  auto* innerReset = new QToolButton(content);
  innerReset->setText(tr("Reset"));
  innerReset->setToolTip(tr("Your default pattern (STA's original if you saved none)"));
  connect(innerReset, &QToolButton::clicked, this, [this] {
    m_s.pattern = comic::loadDefaults().pattern;
    m_pattern->setText(m_s.pattern);
    commit();
  });
  patternRow->addWidget(innerReset);
  return patternRow;
}

// Spaces in the files inside (1.0.43). The cover labels moved to each cover's right-click menu.
QHBoxLayout* ComicBookDialog::buildSpacesRow(QWidget* content) {
  auto* labelsRow = new QHBoxLayout();
  auto* spacesLabel = new QLabel(tr("Spaces"), content);
  spacesLabel->setFixedWidth(52);
  labelsRow->addWidget(spacesLabel);
  m_spaces = new QComboBox(content);
  m_spaces->setObjectName(QStringLiteral("comicSpaces"));
  m_spaces->addItems({tr("Keep"), tr("Remove"), tr("Use _"), tr("Use -")});
  m_spaces->setToolTip(
      tr("Spaces in the names of the files inside the comic. The comic book file's own name keeps its spaces."));
  spacesLabel->setBuddy(m_spaces);
  connect(m_spaces, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
    m_s.spaces = index;
    commit();
  });
  labelsRow->addWidget(m_spaces);
  labelsRow->addSpacing(10);
  labelsRow->addWidget(new QLabel(tr("digits"), content));
  m_digits = new QSpinBox(content);
  m_digits->setRange(1, 6);
  m_digits->setAccessibleName(tr("Number of digits"));
  connect(m_digits, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int value) {
    if (m_updating)
      return;
    m_s.digits = value;
    commit();
  });
  labelsRow->addWidget(m_digits);
  labelsRow->addStretch(1);
  return labelsRow;
}

// Right column: the JPG profile, the quality and the fold-out options.
QVBoxLayout* ComicBookDialog::buildJpgColumn(QWidget* content) {
  auto* jpg = new QVBoxLayout();
  jpg->setSpacing(5);
  jpg->addWidget(sectionLabel(tr("JPG conversion"), content));
  jpg->addLayout(buildProfileRow(content));
  m_profileChanged = new QLabel(tr("Changed from the profile; Save… keeps these settings."), content);
  m_profileChanged->setStyleSheet(QStringLiteral("color: %1;").arg(muted().name()));
  jpg->addWidget(m_profileChanged);
  jpg->addLayout(buildQualityRow(content));
  m_more = new QPushButton(tr("More options…"), content);
  m_more->setFlat(true);
  m_more->setCheckable(true);
  m_more->setStyleSheet(
      QStringLiteral("QPushButton { color: %1; text-align: left; padding: 2px 4px; }").arg(accent().name()));
  jpg->addWidget(m_more, 0, Qt::AlignLeft);
  jpg->addWidget(buildMoreOptions(content));
  auto* note = new QLabel(tr("Pages and PSD/TIFF covers. JPG covers are copied unchanged."), content);
  note->setStyleSheet(QStringLiteral("color: %1;").arg(muted().name()));
  note->setWordWrap(true);
  jpg->addWidget(note);
  jpg->addStretch(1);
  return jpg;
}

QHBoxLayout* ComicBookDialog::buildProfileRow(QWidget* content) {
  auto* profileRow = new QHBoxLayout();
  auto* profileLabel = new QLabel(tr("Profile"), content);
  profileLabel->setFixedWidth(52);
  m_profile = new QComboBox(content);
  profileLabel->setBuddy(m_profile);
  connect(m_profile, QOverload<int>::of(&QComboBox::activated), this, &ComicBookDialog::applyProfile);
  m_profileMenu = new QToolButton(content);
  m_profileMenu->setText(tr("Save…"));
  m_profileMenu->setPopupMode(QToolButton::InstantPopup);
  m_profileMenu->setMinimumWidth(m_profileMenu->sizeHint().width() + 16);
  m_profileMenu->setMenu(buildProfileMenu());
  profileRow->addWidget(profileLabel);
  profileRow->addWidget(m_profile, 1);
  profileRow->addWidget(m_profileMenu);
  return profileRow;
}

QMenu* ComicBookDialog::buildProfileMenu() {
  auto* menu = new QMenu(m_profileMenu);
  QAction* saveNew = menu->addAction(tr("Save as a new profile…"));
  QAction* update = menu->addAction(tr("Update this profile"));
  QAction* remove = menu->addAction(tr("Delete this profile"));
  connect(menu, &QMenu::aboutToShow, this, [this, update, remove] {
    update->setText(tr("Update \"%1\"").arg(m_s.profile));
    remove->setText(tr("Delete \"%1\"").arg(m_s.profile));
    remove->setEnabled(m_profiles.size() > 1);
  });
  connect(saveNew, &QAction::triggered, this, &ComicBookDialog::saveProfileAsNew);
  connect(update, &QAction::triggered, this, &ComicBookDialog::updateCurrentProfile);
  connect(remove, &QAction::triggered, this, &ComicBookDialog::deleteCurrentProfile);
  return menu;
}

void ComicBookDialog::saveProfileAsNew() {
  bool ok = false;
  const QString name = QInputDialog::getText(this, tr("Save JPG profile"), tr("Name for these JPG settings:"),
                                             QLineEdit::Normal, QString(), &ok)
                           .trimmed();
  if (!ok || name.isEmpty())
    return;
  auto it = std::find_if(m_profiles.begin(), m_profiles.end(), [&](const comic::Profile& p) { return p.name == name; });
  if (it != m_profiles.end())
    it->options = m_s.jpeg;
  else
    m_profiles.push_back({name, m_s.jpeg});
  comic::saveProfiles(m_profiles);
  m_s.profile = name;
  commit();
}

void ComicBookDialog::updateCurrentProfile() {
  for (auto& p : m_profiles) {
    if (p.name == m_s.profile)
      p.options = m_s.jpeg;
  }
  comic::saveProfiles(m_profiles);
  refreshJpeg();
}

void ComicBookDialog::deleteCurrentProfile() {
  if (m_profiles.size() <= 1)
    return;
  m_profiles.erase(std::remove_if(m_profiles.begin(), m_profiles.end(),
                                  [&](const comic::Profile& p) { return p.name == m_s.profile; }),
                   m_profiles.end());
  comic::saveProfiles(m_profiles);
  applyProfile(0);
}

QHBoxLayout* ComicBookDialog::buildQualityRow(QWidget* content) {
  auto* qualityRow = new QHBoxLayout();
  auto* qualityLabel = new QLabel(tr("Quality"), content);
  qualityLabel->setFixedWidth(52);
  m_quality = new QSlider(Qt::Horizontal, content);
  m_quality->setRange(50, 100);
  m_quality->setAccessibleName(tr("JPG quality"));
  m_qualityValue = new QLabel(content);
  m_qualityValue->setFixedWidth(26);
  m_qualityValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
  connect(m_quality, &QSlider::valueChanged, this, [this](int value) {
    m_qualityValue->setText(QString::number(value));
    if (m_updating)
      return;
    m_s.jpeg.quality = value;
    commit();
  });
  qualityRow->addWidget(qualityLabel);
  qualityRow->addWidget(m_quality, 1);
  qualityRow->addWidget(m_qualityValue);
  return qualityRow;
}

// The options behind the "More options…" button (m_more must exist): hidden until it is toggled on.
QWidget* ComicBookDialog::buildMoreOptions(QWidget* content) {
  m_moreOptions = new QWidget(content);
  auto* more = new QVBoxLayout(m_moreOptions);
  more->setContentsMargins(4, 0, 0, 0);
  more->setSpacing(3);
  auto* heightRow = new QHBoxLayout();
  m_limitHeight = new QCheckBox(tr("Limit the height to"), m_moreOptions);
  m_maxHeight = new QSpinBox(m_moreOptions);
  m_maxHeight->setRange(400, 20000);
  m_maxHeight->setSingleStep(100);
  m_maxHeight->setValue(2400);
  m_maxHeight->setAccessibleName(tr("Maximum height in pixels"));
  heightRow->addWidget(m_limitHeight);
  heightRow->addWidget(m_maxHeight);
  heightRow->addWidget(new QLabel(tr("pixels"), m_moreOptions));
  heightRow->addStretch(1);
  more->addLayout(heightRow);
  m_noSubsampling = new QCheckBox(tr("No chroma subsampling"), m_moreOptions);
  m_noSubsampling->setToolTip(tr("Full color detail (4:4:4): sharper color edges, larger files"));
  m_gray = new QCheckBox(tr("Grayscale pages as grayscale JPG"), m_moreOptions);
  m_progressive = new QCheckBox(tr("Progressive"), m_moreOptions);
  m_projectDpi = new QCheckBox(tr("Convert to the project's DPI"), m_moreOptions);
  m_projectDpi->setObjectName(QStringLiteral("comicProjectDpi"));
  m_projectDpi->setToolTip(
      tr("A cover or page with a higher DPI than the project's output is scaled down to it,\n"
         "for example a 600 dpi front cover to 300 dpi. JPG covers with a higher DPI are then converted too."));
  m_dpi = new QCheckBox(tr("Write the DPI into the JPG files"), m_moreOptions);
  m_dpi->setToolTip(
      tr("Stores each picture's resolution (300 dpi, 600 dpi …) in the JPG file. The pixels are not changed either "
         "way:\n"
         "a 600 dpi PSD cover stays 600 dpi. To make pictures smaller, use Limit the height."));
  more->addWidget(m_noSubsampling);
  more->addWidget(m_gray);
  more->addWidget(m_progressive);
  more->addWidget(m_projectDpi);
  more->addWidget(m_dpi);
  m_moreOptions->setVisible(false);
  connect(m_more, &QPushButton::toggled, this, [this](bool on) {
    m_moreOptions->setVisible(on);
    m_more->setText(on ? tr("Fewer options") : tr("More options…"));
    scheduleFit();
  });
  for (QCheckBox* box : {m_limitHeight, m_noSubsampling, m_gray, m_progressive, m_dpi, m_projectDpi})
    connect(box, &QCheckBox::toggled, this, &ComicBookDialog::onJpegOptionsChanged);
  connect(m_maxHeight, QOverload<int>::of(&QSpinBox::valueChanged), this, &ComicBookDialog::onJpegOptionsChanged);
  return m_moreOptions;
}

void ComicBookDialog::onJpegOptionsChanged() {
  if (m_updating)
    return;
  m_s.jpeg.maxHeight = m_limitHeight->isChecked() ? m_maxHeight->value() : 0;
  m_s.jpeg.noSubsampling = m_noSubsampling->isChecked();
  m_s.jpeg.grayscaleAsGray = m_gray->isChecked();
  m_s.jpeg.progressive = m_progressive->isChecked();
  m_s.jpeg.keepDpi = m_dpi->isChecked();
  m_s.jpeg.toProjectDpi = m_projectDpi->isChecked();
  commit();
}

// The comic book file: format buttons, folder, name pattern, then the keep/ComicInfo options.
void ComicBookDialog::addArchiveSection(QWidget* content, QVBoxLayout* v) {
  v->addWidget(sectionLabel(tr("Comic book file"), content));
  createFormatButtons(content);
  v->addLayout(buildFileGrid(content));
  auto* optionsRow = new QHBoxLayout();
  m_formatNote = new QLabel(content);
  m_formatNote->setStyleSheet(QStringLiteral("color: %1;").arg(muted().name()));
  m_keepJpg = new QCheckBox(tr("Keep the JPG files"), content);
  m_keepJpg->setToolTip(tr("Keep the converted JPG files in a folder next to the comic book file"));
  connect(m_keepJpg, &QCheckBox::toggled, this, [this](bool on) {
    if (m_updating)
      return;
    m_s.keepJpg = on;
    commit();
  });
  m_comicInfo = new QCheckBox(tr("Add ComicInfo.xml"), content);
  m_comicInfo->setToolTip(tr("A small file with the issue details that comic library programs read"));
  connect(m_comicInfo, &QCheckBox::toggled, this, [this](bool on) {
    if (m_updating)
      return;
    m_s.comicInfo = on;
    commit();
  });
  optionsRow->addWidget(m_formatNote, 1);
  optionsRow->addWidget(m_keepJpg);
  optionsRow->addWidget(m_comicInfo);
  v->addLayout(optionsRow);
}

void ComicBookDialog::createFormatButtons(QWidget* content) {
  m_cbr = new QToolButton(content);
  m_cbr->setText(QStringLiteral("CBR"));
  m_cbr->setCheckable(true);
  m_cbr->setMinimumWidth(46);
  m_cbr->setToolTip(tr("RAR 4, stored: opens in every comic reader. Built into STA, no WinRAR needed."));
  m_cbz = new QToolButton(content);
  m_cbz->setText(QStringLiteral("CBZ"));
  m_cbz->setCheckable(true);
  m_cbz->setMinimumWidth(46);
  m_cbz->setToolTip(tr("ZIP, stored. Built into STA."));
  connect(m_cbr, &QToolButton::clicked, this, [this] {
    m_s.cbz = false;
    commit();
  });
  connect(m_cbz, &QToolButton::clicked, this, [this] {
    m_s.cbz = true;
    commit();
  });
}

// The name as a pattern with the same codes as the files inside; the folder apart.
QGridLayout* ComicBookDialog::buildFileGrid(QWidget* content) {
  auto* nameLabel = new QLabel(tr("Name"), content);
  m_filePattern = new QLineEdit(content);
  m_filePattern->setObjectName(QStringLiteral("comicFilePattern"));
  m_filePattern->setToolTip(
      tr("The comic book file's name, without .cbr or .cbz. Codes ▾ lists the codes with their values."));
  nameLabel->setBuddy(m_filePattern);
  connect(m_filePattern, &QLineEdit::textEdited, this, [this](const QString& text) {
    m_s.filePattern = text;
    commit();
  });
  m_fileCodes = codesButton(m_filePattern, false, content);
  auto* fileReset = new QToolButton(content);
  fileReset->setText(tr("Reset"));
  fileReset->setToolTip(tr("Your default pattern (STA's original if you saved none)"));
  connect(fileReset, &QToolButton::clicked, this, [this] {
    m_s.filePattern = comic::loadDefaults().filePattern;
    m_filePattern->setText(m_s.filePattern);
    commit();
  });
  auto* folderLabel = new QLabel(tr("Folder"), content);
  m_folder = new comic_ui::PathEdit(content);
  m_folder->setObjectName(QStringLiteral("comicFolder"));
  folderLabel->setBuddy(m_folder);
  m_folder->edited = [this](const QString& path) { setFolder(QDir::fromNativeSeparators(path)); };
  auto* browse = new QPushButton(tr("Browse…"), content);
  browse->setToolTip(tr("Choose the folder for the comic book file"));
  connect(browse, &QPushButton::clicked, this, &ComicBookDialog::browseForFolder);
  createFilePreviewLabels(content);
  auto* formats = new QHBoxLayout();
  formats->setSpacing(4);
  formats->addWidget(m_cbr);
  formats->addWidget(m_cbz);
  auto* grid = new QGridLayout();
  grid->setHorizontalSpacing(8);
  grid->setVerticalSpacing(5);
  grid->addLayout(formats, 0, 0);
  // Folder first, so the name pattern sits right above the file name it gives (1.0.42).
  grid->addWidget(folderLabel, 0, 1);
  grid->addWidget(m_folder, 0, 2);
  grid->addWidget(browse, 0, 3, 1, 2);
  grid->addWidget(nameLabel, 1, 1);
  grid->addWidget(m_filePattern, 1, 2);
  grid->addWidget(m_fileCodes, 1, 3);
  grid->addWidget(fileReset, 1, 4);
  grid->addWidget(m_filePreview, 2, 2, 1, 3);
  grid->addWidget(m_fileWarnings, 3, 2, 1, 3);
  grid->setColumnStretch(2, 1);
  // (1.0.93) Tab order as drawn: CBR, CBZ, Folder, Browse, then the Name row (it followed CBZ in creation order).
  QWidget::setTabOrder(m_cbz, m_folder);
  QWidget::setTabOrder(m_folder, browse);
  QWidget::setTabOrder(browse, m_filePattern);
  QWidget::setTabOrder(m_filePattern, m_fileCodes);
  QWidget::setTabOrder(m_fileCodes, fileReset);
  return grid;
}

void ComicBookDialog::browseForFolder() {
  const QString folder = QFileDialog::getExistingDirectory(this, tr("Folder for the comic book file"), saveFolder());
  if (!folder.isEmpty())
    setFolder(QDir::fromNativeSeparators(folder));
}

void ComicBookDialog::createFilePreviewLabels(QWidget* content) {
  m_filePreview = new QLabel(content);
  m_filePreview->setObjectName(QStringLiteral("comicFilePreview"));
  m_filePreview->setTextInteractionFlags(Qt::TextSelectableByMouse);
  m_filePreview->setFont(previewFont());
  m_fileWarnings = new QLabel(content);
  m_fileWarnings->setObjectName(QStringLiteral("comicFileWarnings"));
  m_fileWarnings->setWordWrap(true);
  m_fileWarnings->setStyleSheet(
      QStringLiteral("color: %1;").arg(dark() ? QStringLiteral("#f0c46a") : QStringLiteral("#8a5a00")));
}

void ComicBookDialog::addFooter(QWidget* page, QVBoxLayout* pageLayout) {
  auto* footer = new QHBoxLayout();
  m_footerLayout = footer;
  footer->setContentsMargins(18, 8, 18, 12);
  m_count = new QLabel(page);
  m_count->setStyleSheet(QStringLiteral("color: %1;").arg(muted().name()));
  m_jpgOnly = new QPushButton(tr("Convert to JPG only"), page);
  m_jpgOnly->setToolTip(tr("Make the JPG files in a folder next to the comic book file, without packing them"));
  connect(m_jpgOnly, &QPushButton::clicked, this, [this] { startExport(false); });
  m_create = new QPushButton(page);
  m_create->setDefault(true);
  connect(m_create, &QPushButton::clicked, this, [this] { startExport(true); });
  auto* close = new QPushButton(tr("Close"), page);
  connect(close, &QPushButton::clicked, this, &QDialog::close);
  footer->addWidget(m_count, 1);
  footer->addWidget(m_jpgOnly);
  footer->addWidget(m_create);
  footer->addWidget(close);
  pageLayout->addLayout(footer);
}

QWidget* ComicBookDialog::buildProgressPage() {
  auto* page = new QWidget(this);
  auto* v = new QVBoxLayout(page);
  v->setContentsMargins(24, 20, 24, 14);
  v->setSpacing(10);
  auto* title = new QLabel(tr("Creating the comic book file…"), page);
  QFont big = title->font();
  big.setPointSizeF(big.pointSizeF() * 1.3);
  big.setBold(true);
  title->setFont(big);
  v->addWidget(title);
  const QStringList steps{tr("Convert the PSD and TIFF covers to JPG"), tr("Copy the JPG covers"),
                          tr("Convert the pages to JPG"), tr("Pack them into the comic book file")};
  for (int i = 0; i < 4; ++i) {
    auto* row = new QHBoxLayout();
    m_stepIcons[size_t(i)] = new QLabel(page);
    m_stepIcons[size_t(i)]->setFixedSize(20, 20);
    m_stepTexts[size_t(i)] = new QLabel(steps[i], page);
    m_stepCounts[size_t(i)] = new QLabel(page);
    m_stepCounts[size_t(i)]->setMinimumWidth(80);
    m_stepCounts[size_t(i)]->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    row->addWidget(m_stepIcons[size_t(i)]);
    row->addWidget(m_stepTexts[size_t(i)], 1);
    row->addWidget(m_stepCounts[size_t(i)]);
    v->addLayout(row);
  }
  m_progressBar = new QProgressBar(page);
  m_progressBar->setTextVisible(false);
  m_progressBar->setFixedHeight(8);
  v->addWidget(m_progressBar);
  m_current = new QLabel(page);
  m_current->setStyleSheet(QStringLiteral("color: %1;").arg(muted().name()));
  v->addWidget(m_current);
  v->addStretch(1);
  auto* buttons = new QHBoxLayout();
  buttons->addStretch(1);
  auto* cancel = new QPushButton(tr("Cancel"), page);
  connect(cancel, &QPushButton::clicked, this, [this] { m_export->cancel(); });
  buttons->addWidget(cancel);
  v->addLayout(buttons);
  return page;
}

QWidget* ComicBookDialog::buildDonePage() {
  auto* page = new QWidget(this);
  auto* v = new QVBoxLayout(page);
  v->setContentsMargins(24, 20, 24, 14);
  v->setSpacing(10);
  m_doneTitle = new QLabel(page);
  QFont big = m_doneTitle->font();
  big.setPointSizeF(big.pointSizeF() * 1.3);
  big.setBold(true);
  m_doneTitle->setFont(big);
  v->addWidget(m_doneTitle);
  m_donePath = new QLabel(page);
  m_donePath->setWordWrap(true);
  m_donePath->setTextInteractionFlags(Qt::TextSelectableByMouse);
  QFont mono(QStringLiteral("Cascadia Mono"));
  mono.setStyleHint(QFont::Monospace);
  m_donePath->setFont(mono);
  v->addWidget(m_donePath);
  m_doneDetails = new QLabel(page);
  m_doneDetails->setWordWrap(true);
  v->addWidget(m_doneDetails);
  v->addStretch(1);
  auto* buttons = new QHBoxLayout();
  buttons->addStretch(1);
  auto* copy = new QPushButton(tr("Copy path"), page);
  connect(copy, &QPushButton::clicked, this,
          [this] { QGuiApplication::clipboard()->setText(QDir::toNativeSeparators(m_donePathValue)); });
  auto* show = new QPushButton(showFileText(), page);
  show->setObjectName(QStringLiteral("comicShowInExplorer"));
  // The shared helper (1.0.45): Explorer needs /select,"path"; the old call quoted the whole
  // argument for a path with spaces and Explorer opened Documents instead.
  connect(show, &QPushButton::clicked, this, [this] { explorer::show(m_donePathValue); });
  auto* back = new QPushButton(tr("Back"), page);
  connect(back, &QPushButton::clicked, this, [this] { m_stack->setCurrentIndex(0); });
  auto* close = new QPushButton(tr("Close"), page);
  close->setDefault(true);
  connect(close, &QPushButton::clicked, this, &QDialog::close);
  buttons->addWidget(copy);
  buttons->addWidget(show);
  buttons->addWidget(back);
  buttons->addWidget(close);
  v->addLayout(buttons);
  return page;
}

void ComicBookDialog::showEvent(QShowEvent* event) {
  QDialog::showEvent(event);
  if (!exportRunning() && m_stack->currentIndex() != 1) {
    m_stack->setCurrentIndex(0);
    loadFromProject();
  }
  scheduleFit();
}

void ComicBookDialog::resizeEvent(QResizeEvent* event) {
  QDialog::resizeEvent(event);
  scheduleFit();  // wrapped text needs more height when the window gets narrower
}

void ComicBookDialog::scheduleFit() {
  if (m_fitPending)
    return;
  m_fitPending = true;
  QTimer::singleShot(0, this, [this] {
    m_fitPending = false;
    fitToContent();
  });
}

void ComicBookDialog::fitToContent() {
  if (!m_content || !m_scroll || !m_footerLayout)
    return;
  QLayout* layout = m_content->layout();
  layout->activate();
  const int bar = m_scroll->verticalScrollBar()->sizeHint().width();
  // Width: the content's minimum, plus room for a vertical scroll bar should the screen be short.
  const int needW = layout->totalMinimumSize().width() + bar;
  const int contentW = std::max(m_scroll->viewport()->width(), needW - bar);
  const int contentH
      = m_content->hasHeightForWidth() ? m_content->heightForWidth(contentW) : layout->totalSizeHint().height();
  const int footerH = m_footerLayout->totalSizeHint().height();
  int needH = contentH + footerH + 2 * m_scroll->frameWidth();
  if (const QScreen* s = screen()) {
    const int titleBar = std::max(0, frameGeometry().height() - geometry().height());
    needH = std::min(needH, s->availableGeometry().height() - titleBar - 16);  // a short screen: scroll
  }
  if (minimumWidth() != needW || minimumHeight() != needH)
    setMinimumSize(needW, needH);
  if (width() < needW || height() < needH)
    resize(std::max(width(), needW), std::max(height(), needH));
}

QPixmap ComicBookDialog::previewPixmap(const QString& path, const QSize& box) {
  const QString key = path + QLatin1Char('|') + QString::number(QFileInfo(path).lastModified().toMSecsSinceEpoch())
                      + QLatin1Char('|') + QString::number(box.width()) + QLatin1Char('x')
                      + QString::number(box.height());
  if (const auto it = m_previews.constFind(key); it != m_previews.constEnd())
    return *it;
  QGuiApplication::setOverrideCursor(Qt::WaitCursor);
  QImage image;
  QImageReader reader(path);
  if (isJpeg(path) && reader.canRead()) {
    if (reader.size().isValid())
      reader.setScaledSize(reader.size().scaled(box, Qt::KeepAspectRatio).boundedTo(reader.size()));
    image = reader.read();
  } else {
    QFile file(path);
    if (file.open(QIODevice::ReadOnly))
      image = ImageLoader::load(file, 0);
  }
  QGuiApplication::restoreOverrideCursor();
  QPixmap pixmap;
  if (!image.isNull()) {
    if (image.width() > box.width() || image.height() > box.height())
      image = image.scaled(box, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    pixmap = QPixmap::fromImage(image);
  }
  if (m_previews.size() >= 4)
    m_previews.clear();  // a few large pictures at most
  m_previews.insert(key, pixmap);
  return pixmap;
}

void ComicBookDialog::showCoverPreview(int slot, bool show) {
  if (!show || slot < 0 || slot >= comic::kSlots || m_s.covers[size_t(slot)].isEmpty()) {
    if (m_coverPreview)
      m_coverPreview->hide();
    return;
  }
  const QScreen* s = screen();
  const QRect avail = s ? s->availableGeometry() : QRect(0, 0, 1280, 800);
  const qreal dpr = devicePixelRatioF();
  const QSize box = avail.size() * 0.9;
  QPixmap pixmap = previewPixmap(m_s.covers[size_t(slot)], box * dpr);
  if (pixmap.isNull())
    return;
  pixmap.setDevicePixelRatio(dpr);
  if (!m_coverPreview) {
    // A borderless window over everything, shown only while the mouse button is held.
    m_coverPreview = new QLabel(this, Qt::ToolTip | Qt::FramelessWindowHint);
    m_coverPreview->setObjectName(QStringLiteral("comicCoverPreview"));
    m_coverPreview->setAttribute(Qt::WA_ShowWithoutActivating);
    m_coverPreview->setStyleSheet(QStringLiteral("QLabel#comicCoverPreview { border: 1px solid %1; background: %2; }")
                                      .arg(accent().name(), palette().color(QPalette::Window).name()));
  }
  m_coverPreview->setPixmap(pixmap);
  // Not adjustSize(): for a window it stops at two thirds of the screen and cut large covers off.
  m_coverPreview->resize(m_coverPreview->sizeHint());
  const QSize size = m_coverPreview->size();
  m_coverPreview->move(avail.center() - QPoint(size.width() / 2, size.height() / 2));
  m_coverPreview->show();
  m_coverPreview->raise();
}

void ComicBookDialog::editLabel(int slot) {
  if (slot < 0 || slot >= comic::kSlots)
    return;
  bool ok = false;
  const QString text
      = QInputDialog::getText(this, tr("Label in file names"),
                              tr("Label of the %1 cover in the names of the files inside (STA's original: %2):")
                                  .arg(comic::slotTitle(slot).toLower(), comic::slotCode(slot)),
                              QLineEdit::Normal, m_s.labels[size_t(slot)], &ok);
  if (!ok)
    return;
  m_s.labels[size_t(slot)] = text.trimmed();
  commit();
}

void ComicBookDialog::editCover(int slot) {
  if (slot < 0 || slot >= comic::kSlots)
    return;
  const QString path = m_s.covers[size_t(slot)];
  if (path.isEmpty() || !QFileInfo::exists(path))
    return;
  if (m_editFile) {
    m_editFile(path);
    return;
  }
  // The editor from Settings > Miscellaneous; without one, the program Windows associates.
  if (!source_images::openImage(QUrl::fromLocalFile(path), ApplicationSettings::getInstance().getImageEditor())) {
    QMessageBox::warning(this, windowTitle(),
                         tr("Could not open %1 in the image editor.").arg(QDir::toNativeSeparators(path)));
  }
}

void ComicBookDialog::openCover(int slot) {
  if (slot < 0 || slot >= comic::kSlots)
    return;
  const QString path = m_s.covers[size_t(slot)];
  if (path.isEmpty() || !QFileInfo::exists(path))
    return;
  if (m_openFile) {
    m_openFile(path);
  } else {
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));  // the program Windows associates with the file type
  }
}

QString ComicBookDialog::projectFolder() const {
  return m_ctx.projectFolder ? m_ctx.projectFolder() : QDir::homePath();
}

QString ComicBookDialog::projectName() const {
  return m_ctx.projectName ? m_ctx.projectName() : QStringLiteral("comic");
}

QString ComicBookDialog::saveFolder() const {
  return m_s.folder.isEmpty() ? projectFolder() : m_s.folder;
}

void ComicBookDialog::setFolder(const QString& folderIn) {
  QString folder = QDir::cleanPath(QDir::fromNativeSeparators(folderIn.trimmed()));
  if (folder == QLatin1String("."))
    folder.clear();
  // The project's own folder stays empty in the settings, so it follows a moved project.
  if (folder.compare(QDir::cleanPath(projectFolder()), Qt::CaseInsensitive) == 0)
    folder.clear();
  if (folder == m_s.folder) {
    refreshFormat();
    return;
  }
  m_s.folder = folder;
  commit();
}

QToolButton* ComicBookDialog::codesButton(QLineEdit* target, bool inner, QWidget* parent) {
  auto* button = new QToolButton(parent);
  button->setText(tr("Codes"));
  button->setObjectName(inner ? QStringLiteral("comicInnerCodes") : QStringLiteral("comicFileCodes"));
  button->setPopupMode(QToolButton::InstantPopup);
  button->setToolTip(
      tr("The codes you can use, with their value for this project; a click adds one where the cursor is"));
  auto* menu = new QMenu(button);
  connect(menu, &QMenu::aboutToShow, this, [this, menu, target, inner] {
    menu->clear();
    for (const comic::Code& c : comic::codes(m_s, projectName(), inner)) {
      const QString code = c.code;
      if (code.isEmpty()) {  // a hint, not a code
        menu->addSeparator();
        menu->addAction(c.value)->setEnabled(false);
        menu->addSeparator();
        continue;
      }
      menu->addAction(c.code + QStringLiteral("\t") + c.value, this, [this, target, code, inner] {
        target->insert(code);
        target->setFocus();
        (inner ? m_s.pattern : m_s.filePattern) = target->text();
        commit();
      });
    }
  });
  button->setMenu(menu);
  button->setMinimumWidth(button->sizeHint().width() + 16);  // room for the menu arrow
  return button;
}

void ComicBookDialog::showNotice(const QString& text) {
  m_notice->setText(text);
  m_notice->show();
  QTimer::singleShot(8000, m_notice, [this, text] {
    if (m_notice->text() == text)
      m_notice->hide();
  });
}

void ComicBookDialog::syncFields() {
  m_updating = true;
  m_pattern->setText(m_s.pattern);
  m_filePattern->setText(m_s.filePattern);
  m_spaces->setCurrentIndex(std::clamp(m_s.spaces, 0, 3));
  m_digits->setValue(m_s.digits);
  m_keepJpg->setChecked(m_s.keepJpg);
  m_comicInfo->setChecked(m_s.comicInfo);
  m_series->setText(m_s.series);
  m_volume->setText(m_s.volume);
  m_number->setText(m_s.number);
  m_year->setText(m_s.year);
  m_month->setText(m_s.month);
  m_day->setText(m_s.day);
  m_publisher->setText(m_s.publisher);
  m_updating = false;
}

void ComicBookDialog::closeEvent(QCloseEvent* event) {
  if (exportRunning()) {
    if (QMessageBox::question(this, windowTitle(), tr("Stop creating the comic book file?")) != QMessageBox::Yes) {
      event->ignore();
      return;
    }
    m_export->cancel();
  }
  QDialog::closeEvent(event);
}

void ComicBookDialog::loadFromProject() {
  m_s = m_ctx.settings ? m_ctx.settings() : comic::Settings();
  // A project that never used the window starts with your defaults, and its issue details come
  // from its name. Both are only shown: the project takes them once you change something here.
  if (m_s.isDefault())
    m_s = comic::withDefaults(m_s, comic::loadDefaults());
  if (m_s.series.isEmpty() && m_s.volume.isEmpty() && m_s.number.isEmpty() && m_s.year.isEmpty() && m_s.month.isEmpty()
      && m_s.day.isEmpty()) {
    comic::fillInfoFromName(m_s, projectName());
  }
  m_profiles = comic::loadProfiles();
  m_canUndo = false;
  m_assignNotes.clear();
  refreshPagesState();
  syncFields();
  refreshCovers();
  refreshNames();
  refreshJpeg();
  refreshFormat();
  refreshCount();
  scheduleFit();
}

void ComicBookDialog::commit() {
  if (m_ctx.setSettings)
    m_ctx.setSettings(m_s);
  refreshCovers();
  refreshNames();
  refreshJpeg();
  refreshFormat();
  refreshCount();
  scheduleFit();
}

QPixmap ComicBookDialog::thumbnail(const QString& path) {
  const QString key = path + QLatin1Char('|') + QString::number(QFileInfo(path).lastModified().toMSecsSinceEpoch());
  if (const auto it = m_thumbs.constFind(key); it != m_thumbs.constEnd())
    return *it;
  QImage image;
  QImageReader reader(path);
  if (isJpeg(path) && reader.canRead()) {
    reader.setScaledSize(reader.size().scaled(QSize(168, 224), Qt::KeepAspectRatio));
    image = reader.read();
  } else {
    QFile file(path);
    if (file.open(QIODevice::ReadOnly))
      image = ImageLoader::load(file, 0);
  }
  QPixmap pixmap;
  if (!image.isNull()) {
    const qreal dpr = devicePixelRatioF();  // sharp on scaled displays
    pixmap = QPixmap::fromImage(image.scaled(QSize(84, 112) * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    pixmap.setDevicePixelRatio(dpr);
  }
  m_thumbs.insert(key, pixmap);
  return pixmap;
}

bool ComicBookDialog::coverReadable(const QString& path) {
  const QFileInfo info(path);
  const QString key = path + QLatin1Char('|') + QString::number(info.lastModified().toMSecsSinceEpoch())
                      + QLatin1Char('|') + QString::number(info.size());
  if (const auto it = m_readable.constFind(key); it != m_readable.constEnd())
    return *it;
  const bool readable = pictureReadable(path);
  m_readable.insert(key, readable);
  return readable;
}

void ComicBookDialog::refreshCovers() {
  const QColor problem(0xe0, 0xa8, 0x3a);
  for (int s = 0; s < comic::kSlots; ++s) {
    const QString& path = m_s.covers[size_t(s)];
    if (path.isEmpty()) {
      m_tiles[size_t(s)]->setCover(QString(), QPixmap(), tr("left out"), muted(), muted());
    } else if (!QFileInfo::exists(path)) {
      m_tiles[size_t(s)]->setCover(path, QPixmap(), tr("file missing"), problem, muted());
    } else if (!coverReadable(path)) {
      // A file damaged by a failed copy: whatever part of it can be shown, with the reason.
      m_tiles[size_t(s)]->setCover(path, thumbnail(path), tr("can't be read"), problem, muted());
    } else {
      QString type = QFileInfo(path).suffix().toUpper();
      if (type == QLatin1String("TIF"))
        type = QStringLiteral("TIFF");
      const QString badge = isJpeg(path) ? tr("JPG · copied as is") : tr("%1 · converted").arg(type);
      const QColor color = isJpeg(path) ? (dark() ? QColor(0xb8, 0xe6, 0xb8) : QColor(0x2e, 0x6b, 0x2e)) : accent();
      m_tiles[size_t(s)]->setCover(path, thumbnail(path), badge, color, muted());
    }
  }
  m_assigned->setVisible(m_canUndo && !m_assignNotes.isEmpty());
  m_assignedText->setText(m_assignNotes.join(QStringLiteral("  ·  ")));
}

void ComicBookDialog::processingProgress(const int done, const int total) {
  m_warningText->setText(tr("<b>Processing the pages</b> in the background: %1 of %2 done.").arg(done).arg(total));
  m_warning->setVisible(true);
}

void ComicBookDialog::processingFinished(const bool stopped) {
  m_processing = false;
  m_processButton->setText(tr("Process pages"));
  m_processButton->setToolTip(
      tr("Process the pages that are not up to date in the background. This window stays open."));
  refreshPagesState();  // the warning goes away once every page is up to date
  if (stopped && m_warning->isVisible())
    m_warningText->setText(m_warningText->text() + tr(" Processing was stopped."));
  refreshCount();
}

// A page of the project dropped on a cover slot (1.0.82): its scan file becomes that cover and the
// page leaves the project, so it is not in the comic twice. Used by the checks too.
bool ComicBookDialog::pageToCover(int slot, const QByteArray& pages) {
  if (!m_ctx.pageToCover || slot < 0 || slot >= int(m_s.covers.size()))
    return false;
  // Several pages (1.0.85): the first goes onto this slot, the next ones onto the empty slots after
  // it, in list order. A page without a free slot stays in the project.
  std::vector<int> places{slot};
  for (int s = slot + 1; s < int(m_s.covers.size()); ++s)
    if (m_s.covers[size_t(s)].isEmpty())
      places.push_back(s);
  QStringList problems;
  size_t used = 0;
  bool changed = false;
  const auto undo = m_s.covers;
  const QList<QByteArray> records = [&] {
    QList<QByteArray> list;
    QByteArray rest = pages;
    int at;
    while ((at = rest.indexOf("\n\n")) >= 0) {
      list << rest.left(at);
      rest = rest.mid(at + 2);
    }
    if (!rest.isEmpty())
      list << rest;
    return list;
  }();
  int unplaced = 0;
  for (const QByteArray& page : records) {
    if (used >= places.size()) {
      ++unplaced;
      continue;
    }
    QString error;
    const QString file = m_ctx.pageToCover(page, &error);
    if (file.isEmpty()) {
      if (!error.isEmpty() && !problems.contains(error))
        problems << error;
      continue;
    }
    m_s.covers[places[used++]] = file;
    changed = true;
  }
  if (unplaced > 0)
    problems << tr("%n page(s) had no free cover slot and stay in the project.", nullptr, unplaced);
  if (changed) {
    m_undo = undo;
    m_canUndo = false;
    m_assignNotes.clear();
    commit();
    refreshPagesState();
    refreshCount();
  }
  m_coverProblems = problems;
  if (!problems.isEmpty()) {
    // Not modal: the window stays usable while the note is shown.
    auto* box = new QMessageBox(QMessageBox::Information, windowTitle(), problems.join("\n"), QMessageBox::Ok, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
  }
  return changed;
}

void ComicBookDialog::scheduleRefresh() {
  if (!m_refreshTimer) {
    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setSingleShot(true);
    m_refreshTimer->setInterval(700);
    connect(m_refreshTimer, &QTimer::timeout, this, [this] {
      if (!isVisible() || m_processing || exportRunning())
        return;
      refreshPagesState();
      refreshCount();
    });
  }
  m_refreshTimer->start();
}

void ComicBookDialog::refreshPagesState() {
  if (m_processing)
    return;  // the progress line stays until the processing is finished
  m_pageFiles = m_ctx.pageFiles ? m_ctx.pageFiles() : QStringList();
  m_notCurrent = m_ctx.pagesNotCurrent ? m_ctx.pagesNotCurrent() : -1;
  int missing = 0;
  for (const QString& file : m_pageFiles) {
    if (!QFileInfo::exists(file))
      ++missing;
  }
  m_pagesCount->setText(tr("%n page(s)", nullptr, int(m_pageFiles.size())));
  QString text;
  if (missing > 0) {
    text = tr("<b>%n of %1 pages have no finished file yet.</b> Process them first.", nullptr, missing)
               .arg(m_pageFiles.size());
  } else if (m_notCurrent > 0) {
    text = tr("<b>%n of %1 pages are not up to date</b> and would go in as their older version.", nullptr, m_notCurrent)
               .arg(m_pageFiles.size());
  }
  m_warningText->setText(text);
  m_warning->setVisible(!text.isEmpty());
}

std::vector<int> ComicBookDialog::readingOrder() const {
  std::vector<int> order;
  for (int s : {comic::FC, comic::IFC}) {
    if (!m_s.covers[size_t(s)].isEmpty())
      order.push_back(s);
  }
  order.insert(order.end(), size_t(m_pageFiles.size()), -1);
  for (int s : {comic::IBC, comic::BC}) {
    if (!m_s.covers[size_t(s)].isEmpty())
      order.push_back(s);
  }
  return order;
}

QString ComicBookDialog::previewText() const {
  const QString project = m_ctx.projectName ? m_ctx.projectName() : QString();
  const std::vector<int> order = readingOrder();
  const int n = int(order.size());
  QStringList lines;
  if (n == 0)
    return QString();
  // The covers in front, the first page, "…", the last file.
  int shown = 0;
  for (int i = 0; i < n; ++i) {
    lines << comic::entryName(m_s, project, i + 1, order[size_t(i)]);
    shown = i;
    if (order[size_t(i)] < 0)
      break;
  }
  if (n - 1 > shown + 1)
    lines << QStringLiteral("…");
  if (n - 1 > shown)
    lines << comic::entryName(m_s, project, n, order.back());
  return lines.join(QLatin1Char('\n'));
}

void ComicBookDialog::refreshNames() {
  if (!m_pattern->hasFocus() && m_pattern->text() != m_s.pattern)
    m_pattern->setText(m_s.pattern);
  m_preview->setText(previewText());
  const QStringList warnings
      = comic::expandPattern(m_s.pattern, m_s, projectName(), true, QStringLiteral("001"), QStringLiteral("fc"))
            .warnings;
  m_innerWarnings->setText(warnings.join(QLatin1Char('\n')));
  m_innerWarnings->setVisible(!warnings.isEmpty());
}

void ComicBookDialog::applyProfile(int index) {
  if (index < 0 || index >= int(m_profiles.size()))
    return;
  m_s.profile = m_profiles[size_t(index)].name;
  m_s.jpeg = m_profiles[size_t(index)].options;
  commit();
}

void ComicBookDialog::refreshJpeg() {
  m_updating = true;
  m_profile->clear();
  int current = -1;
  for (size_t i = 0; i < m_profiles.size(); ++i) {
    m_profile->addItem(m_profiles[i].name);
    if (m_profiles[i].name == m_s.profile)
      current = int(i);
  }
  if (current < 0) {
    m_profile->addItem(m_s.profile.isEmpty() ? tr("Custom") : m_s.profile);
    current = m_profile->count() - 1;
  }
  m_profile->setCurrentIndex(current);
  const bool matches = current < int(m_profiles.size()) && m_profiles[size_t(current)].options == m_s.jpeg;
  m_profileChanged->setVisible(!matches);
  m_quality->setValue(m_s.jpeg.quality);
  m_qualityValue->setText(QString::number(m_s.jpeg.quality));
  m_limitHeight->setChecked(m_s.jpeg.maxHeight > 0);
  if (m_s.jpeg.maxHeight > 0)
    m_maxHeight->setValue(m_s.jpeg.maxHeight);
  m_maxHeight->setEnabled(m_s.jpeg.maxHeight > 0);
  m_noSubsampling->setChecked(m_s.jpeg.noSubsampling);
  m_gray->setChecked(m_s.jpeg.grayscaleAsGray);
  m_progressive->setChecked(m_s.jpeg.progressive);
  m_dpi->setChecked(m_s.jpeg.keepDpi);
  m_projectDpi->setChecked(m_s.jpeg.toProjectDpi);
  const int dpi = m_ctx.projectDpi ? m_ctx.projectDpi() : 0;
  m_projectDpi->setText(dpi > 0 ? tr("Convert to the project's DPI (%1 dpi)").arg(dpi)
                                : tr("Convert to the project's DPI"));
  m_updating = false;
}

QString ComicBookDialog::archivePath() const {
  const QString suffix = m_s.cbz ? QStringLiteral(".cbz") : QStringLiteral(".cbr");
  return saveFolder() + QLatin1Char('/') + comic::comicFileName(m_s, projectName()) + suffix;
}

void ComicBookDialog::refreshFormat() {
  m_cbr->setChecked(!m_s.cbz);
  m_cbz->setChecked(m_s.cbz);
  if (!m_filePattern->hasFocus() && m_filePattern->text() != m_s.filePattern)
    m_filePattern->setText(m_s.filePattern);
  m_folder->setPath(QDir::toNativeSeparators(saveFolder()));
  m_filePreview->setText(QFileInfo(archivePath()).fileName());
  QStringList warnings = comic::expandPattern(m_s.filePattern, m_s, projectName(), false).warnings;
  if (m_s.comicInfo)
    warnings << comic::comicInfoWarnings(m_s);  // 1.0.93: no silent loss
  m_fileWarnings->setText(warnings.join(QLatin1Char('\n')));
  m_fileWarnings->setVisible(!warnings.isEmpty());
  m_formatNote->setText(m_s.cbz ? tr("CBZ: ZIP, stored. Built into STA.")
                                : tr("CBR: RAR 4, stored. Built into STA, no WinRAR needed."));
  m_create->setText(m_s.cbz ? tr("Create CBZ") : tr("Create CBR"));
  m_updating = true;
  m_keepJpg->setChecked(m_s.keepJpg);
  m_comicInfo->setChecked(m_s.comicInfo);
  m_updating = false;
  auto setText = [](QLineEdit* edit, const QString& text) {
    if (!edit->hasFocus() && edit->text() != text)
      edit->setText(text);
  };
  setText(m_series, m_s.series);
  setText(m_volume, m_s.volume);
  setText(m_number, m_s.number);
  setText(m_year, m_s.year);
  setText(m_month, m_s.month);
  setText(m_day, m_s.day);
  setText(m_publisher, m_s.publisher);
}

QString ComicBookDialog::contentsText(const int files, const int covers, const int pages) {
  return tr("%1: %2 and %3")
      .arg(tr("%n file(s)", nullptr, files), tr("%n cover(s)", nullptr, covers), tr("%n page(s)", nullptr, pages));
}

void ComicBookDialog::refreshCount() {
  int covers = 0;
  for (const QString& c : m_s.covers) {
    if (!c.isEmpty())
      ++covers;
  }
  m_count->setText(contentsText(covers + int(m_pageFiles.size()), covers, int(m_pageFiles.size())));
  const bool any = !m_pageFiles.isEmpty();
  m_create->setEnabled(any && !m_processing);
  m_jpgOnly->setEnabled(any && !m_processing);
}

QString ComicBookDialog::coverFileFilter() const {
  return tr("Covers (*.jpg *.jpeg *.psd *.tif *.tiff)");
}

void ComicBookDialog::addCoverFiles(const QStringList& files, const int startSlot) {
  if (files.isEmpty())
    return;
  m_undo = m_s.covers;
  const comic::Assignment a = comic::assignCovers(files, m_s.covers, startSlot);
  m_s.covers = a.covers;
  m_assignNotes = a.notes;
  for (const QString& file : a.unplaced)
    m_assignNotes << tr("no free slot for %1").arg(QFileInfo(file).fileName());
  m_canUndo = true;
  commit();
}

void ComicBookDialog::setCoverFile(int slot, const QString& file) {
  if (slot < 0 || slot >= comic::kSlots)
    return;
  m_undo = m_s.covers;
  m_s.covers[size_t(slot)] = file;
  m_canUndo = false;
  m_assignNotes.clear();
  commit();
}

void ComicBookDialog::moveCover(int from, int to) {
  if (from < 0 || to < 0 || from >= comic::kSlots || to >= comic::kSlots || from == to
      || m_s.covers[size_t(from)].isEmpty())
    return;
  m_undo = m_s.covers;
  std::swap(m_s.covers[size_t(from)], m_s.covers[size_t(to)]);  // an empty slot: a move; a filled one: a swap
  m_canUndo = false;
  m_assignNotes.clear();
  commit();
}

void ComicBookDialog::undoCovers() {
  if (!m_canUndo)
    return;
  m_s.covers = m_undo;
  m_canUndo = false;
  m_assignNotes.clear();
  commit();
}

QString ComicBookDialog::assignmentText() const {
  return m_assignNotes.join(QStringLiteral("  ·  "));
}

ComicExportJob ComicBookDialog::buildJob(bool makeArchive, QString* error) const {
  ComicExportJob job;
  job.projectDpi = m_ctx.projectDpi ? m_ctx.projectDpi() : 0;
  const QString project = m_ctx.projectName ? m_ctx.projectName() : QString();
  const std::vector<int> order = readingOrder();
  QStringList names;
  int page = 0;
  for (size_t i = 0; i < order.size(); ++i) {
    ComicExportJob::Entry e;
    e.slot = order[i];
    e.source = e.slot >= 0 ? m_s.covers[size_t(e.slot)] : m_pageFiles[page++];
    e.name = comic::entryName(m_s, project, int(i) + 1, e.slot);
    e.copyAsIs = e.slot >= 0 && isJpeg(e.source);
    if (e.copyAsIs && m_s.jpeg.toProjectDpi && job.projectDpi > 0
        && comic::statedDpi(e.source) > job.projectDpi * 1.02) {
      e.copyAsIs = false;  // a JPG cover above the project's DPI is converted to it
    }
    if (!QFileInfo::exists(e.source)) {
      if (error)
        *error = tr("%1 does not exist.").arg(QDir::toNativeSeparators(e.source));
      return ComicExportJob();
    }
    if (names.contains(e.name, Qt::CaseInsensitive)) {
      if (error)
        *error = tr("Two files would get the same name, \"%1\". Put {n} in the name pattern.").arg(e.name);
      return ComicExportJob();
    }
    names << e.name;
    job.entries.push_back(e);
  }
  if (m_pageFiles.isEmpty()) {
    if (error)
      *error = tr("The project has no pages.");
    return ComicExportJob();
  }
  job.jpeg = m_s.jpeg;
  job.makeArchive = makeArchive;
  job.cbz = m_s.cbz;
  job.archivePath = archivePath();
  const QFileInfo archive(job.archivePath);
  if (m_s.keepJpg || !makeArchive)
    job.jpgFolder = archive.absolutePath() + QLatin1Char('/') + archive.completeBaseName() + QStringLiteral(" jpg");
  if (makeArchive && m_s.comicInfo) {
    std::vector<int> slotOrder;
    for (const auto& e : job.entries)
      slotOrder.push_back(e.slot);
    job.comicInfo = comic::comicInfoXml(m_s, slotOrder);
  }
  return job;
}

void ComicBookDialog::startExport(bool makeArchive) {
  refreshPagesState();
  QString error;
  const ComicExportJob job = buildJob(makeArchive, &error);
  for (const auto& entry : job.entries) {
    if (error.isEmpty() && entry.slot >= 0 && !coverReadable(entry.source)) {
      error = tr("The cover file %1 can't be read; it may be damaged. Replace it or leave that slot empty.")
                  .arg(QDir::toNativeSeparators(entry.source));
    }
  }
  if (!error.isEmpty()) {
    QMessageBox::warning(this, windowTitle(), error);
    return;
  }
  if (m_notCurrent > 0
      && QMessageBox::question(
             this, windowTitle(),
             tr("%n page(s) are not up to date and would go in as their older version. Continue anyway?", nullptr,
                m_notCurrent))
             != QMessageBox::Yes) {
    return;
  }
  if (makeArchive && QFileInfo::exists(job.archivePath)
      && QMessageBox::question(this, windowTitle(),
                               tr("%1 exists. Replace it?").arg(QDir::toNativeSeparators(job.archivePath)))
             != QMessageBox::Yes) {
    return;
  }
  m_exportMakesArchive = makeArchive;
  m_stepTexts[3]->setText(makeArchive ? (job.cbz ? tr("Pack them into a CBZ file") : tr("Pack them into a RAR 4 file"))
                                      : tr("No comic book file (JPG only)"));
  for (int i = 0; i < 4; ++i) {
    m_stepIcons[size_t(i)]->setPixmap(
        stepIcon(0, accent()).scaled(20, 20, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    m_stepCounts[size_t(i)]->clear();
  }
  m_progressBar->setRange(0, 1);
  m_progressBar->setValue(0);
  m_current->clear();
  m_stack->setCurrentIndex(1);
  m_export->start(job);
}

void ComicBookDialog::onProgress(int step, int done, int total, const QString& current) {
  for (int i = 0; i < 4; ++i) {
    const int state = i < step ? 2 : i == step ? (done >= total ? 2 : 1) : 0;
    m_stepIcons[size_t(i)]->setPixmap(
        stepIcon(state, accent()).scaled(20, 20, Qt::KeepAspectRatio, Qt::SmoothTransformation));
  }
  m_stepCounts[size_t(step)]->setText(total > 0 ? QStringLiteral("%1 / %2").arg(done).arg(total) : tr("none"));
  m_progressBar->setRange(0, std::max(1, total));
  m_progressBar->setValue(std::min(done, std::max(1, total)));
  if (!current.isEmpty())
    m_current->setText(current);
}

void ComicBookDialog::onFinished(const ComicExportResult& result) {
  if (result.cancelled) {
    m_stack->setCurrentIndex(0);
    return;
  }
  if (!result.ok) {
    m_stack->setCurrentIndex(0);
    QMessageBox::warning(this, windowTitle(), result.error);
    return;
  }
  const bool archive = !result.archivePath.isEmpty();
  m_donePathValue = archive ? result.archivePath : result.jpgFolder;
  m_doneTitle->setText(archive ? tr("Comic book file created") : tr("JPG files created"));
  m_donePath->setText(QDir::toNativeSeparators(m_donePathValue));
  QStringList details;
  details << tr("Contents: %1%2")
                 .arg(contentsText(result.files, result.covers, result.pages),
                      result.files > result.covers + result.pages ? tr(", plus ComicInfo.xml") : QString());
  details << tr("Size: %1").arg(core::Utils::formatFileSize(result.bytes));
  if (archive)
    details << tr("Format: %1, stored (no compression)")
                   .arg(m_s.cbz ? QStringLiteral("ZIP (CBZ)") : QStringLiteral("RAR 4 (CBR)"));
  if (archive && !result.jpgFolder.isEmpty())
    details << tr("JPG files kept in %1").arg(QDir::toNativeSeparators(result.jpgFolder));
  details << tr("Took %1 seconds").arg(QString::number(result.seconds, 'f', 1));
  int empty = 0;
  for (const QString& c : m_s.covers) {
    if (c.isEmpty())
      ++empty;
  }
  if (empty > 0)
    details << tr("%n cover slot(s) were empty and are not in the file.", nullptr, empty);
  m_doneDetails->setText(details.join(QLatin1Char('\n')));
  m_stack->setCurrentIndex(2);
}
