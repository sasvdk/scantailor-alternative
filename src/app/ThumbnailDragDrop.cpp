// SPDX-License-Identifier: GPL-3.0-or-later
#include "ThumbnailDragDrop.h"

#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFrame>
#include <QGraphicsView>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QUrl>
#include <algorithm>

#include "Accent.h"
#include "ImageFileTypes.h"
#include "PageInfo.h"
#include "ThumbnailSequence.h"

namespace {
const char* const kMoveMime = "application/x-scantailor-alternative-thumbnail-move";
const char* const kPageMime = "application/x-scantailor-alternative-page";
}  // namespace

// file path, image number in the file, sub-page: one per line.
QByteArray ThumbnailDragDrop::pageMimeData(const PageId& page) {
  return (page.imageId().filePath() + '\n' + QString::number(page.imageId().page()) + '\n'
          + QString::number(int(page.subPage())))
      .toUtf8();
}

PageId ThumbnailDragDrop::pageFromMimeData(const QByteArray& data) {
  const QStringList parts = QString::fromUtf8(data).split('\n');
  if (parts.size() != 3)
    return PageId();
  return PageId(ImageId(parts[0], parts[1].toInt()), PageId::SubPage(parts[2].toInt()));
}

// The drop marker: a bar with an arrow head at each end (1.0.84).
class ThumbnailDragDrop::DropLine : public QWidget {
 public:
  explicit DropLine(QWidget* parent) : QWidget(parent) { setAttribute(Qt::WA_TransparentForMouseEvents); }
  void setFlat(bool flat) {
    if (flat != m_flat) {
      m_flat = flat;
      update();
    }
  }

 protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(accent::mark());
    const QRectF r = QRectF(rect());
    const double bar = 4, head = 7;
    if (m_flat) {
      const double y = r.center().y();
      p.drawRoundedRect(QRectF(r.left() + head, y - bar / 2, r.width() - 2 * head, bar), 2, 2);
      p.drawPolygon(
          QPolygonF{QPointF(r.left(), y - head), QPointF(r.left() + head + 1, y), QPointF(r.left(), y + head)});
      p.drawPolygon(
          QPolygonF{QPointF(r.right(), y - head), QPointF(r.right() - head - 1, y), QPointF(r.right(), y + head)});
    } else {
      const double x = r.center().x();
      p.drawRoundedRect(QRectF(x - bar / 2, r.top() + head, bar, r.height() - 2 * head), 2, 2);
      p.drawPolygon(QPolygonF{QPointF(x - head, r.top()), QPointF(x, r.top() + head + 1), QPointF(x + head, r.top())});
      p.drawPolygon(
          QPolygonF{QPointF(x - head, r.bottom()), QPointF(x, r.bottom() - head - 1), QPointF(x + head, r.bottom())});
    }
  }

 private:
  bool m_flat = true;
};

ThumbnailDragDrop::ThumbnailDragDrop(QGraphicsView* view, ThumbnailSequence& thumbs, Hooks hooks)
    : QObject(view), m_view(view), m_thumbs(thumbs), m_hooks(std::move(hooks)), m_line(new DropLine(view->viewport())) {
  view->viewport()->setAcceptDrops(true);
  view->viewport()->installEventFilter(this);
  m_line->hide();
  m_scroll.setInterval(30);
  connect(&m_scroll, &QTimer::timeout, this, [this] {
    if (m_scrollDir == 0)
      return m_scroll.stop();
    // Faster the deeper the pointer is in the edge band, and faster the longer it stays there
    // (1.0.85): a long list is crossed in seconds, a short move stays controllable.
    const int h = m_view->viewport()->height();
    const double boost = std::min(16.0, 1.0 + m_scrollTime.elapsed() / 250.0);
    m_scrollStep = m_scrollDir * int(std::min(0.6 * h, (3.0 + 30.0 * m_scrollDepth * m_scrollDepth) * boost));
    m_line->hide();  // the place under the pointer changes; the next move shows it again
    QScrollBar* bar = m_view->verticalScrollBar();
    bar->setValue(bar->value() + m_scrollStep);
  });
}

QStringList ThumbnailDragDrop::imageFiles(const QMimeData* mime) {
  QStringList files;
  if (!mime || !mime->hasUrls())
    return files;
  for (const QUrl& url : mime->urls()) {
    if (!url.isLocalFile())
      continue;
    const QFileInfo info(url.toLocalFile());
    if (info.isFile() && imagefiles::isScanExtension(info.suffix()))
      files << info.absoluteFilePath();
  }
  return files;
}

ThumbnailDragDrop::Gap ThumbnailDragDrop::gapAt(const QPointF& p) const {
  Gap gap;
  const auto rects = m_thumbs.itemSceneRects();
  const int n = int(rects.size());
  if (n == 0) {
    gap.valid = true;
    gap.index = 0;
    return gap;
  }
  // Rows: thumbnails side by side share their top (one per row in a single column).
  struct Row {
    int first, last;
    double top, bottom, left, right;
    // The later page stands on the left: a page of a right-to-left project with facing pages.
    bool reversed = false;
  };
  std::vector<Row> rows;
  std::vector<int> rowOf(static_cast<size_t>(n), 0);
  for (int i = 0; i < n; ++i) {
    const QRectF& r = rects[size_t(i)].second;
    if (!rows.empty() && std::abs(rows.back().top - r.top()) < 2) {
      Row& row = rows.back();
      row.last = i;
      row.bottom = std::max(row.bottom, r.bottom());
      row.left = std::min(row.left, r.left());
      row.right = std::max(row.right, r.right());
      row.reversed = r.left() < rects[size_t(i - 1)].second.left();
    } else {
      rows.push_back({i, i, r.top(), r.bottom(), r.left(), r.right(), false});
    }
    rowOf[size_t(i)] = int(rows.size()) - 1;
  }
  int index = -1;
  // On a thumbnail (1.0.84): its outer quarter counts as the gap next to it (at least 24 px), so
  // the target is easy to hit; only the middle of a thumbnail refuses the drop.
  for (int i = 0; i < n && index < 0; ++i) {
    const QRectF& r = rects[size_t(i)].second;
    if (!r.contains(p))
      continue;
    const bool sideBySide = rows[size_t(rowOf[size_t(i)])].first != rows[size_t(rowOf[size_t(i)])].last;
    const bool reversed = rows[size_t(rowOf[size_t(i)])].reversed;
    const double extent = sideBySide ? r.width() : r.height();
    const double band = std::min(extent / 3, std::max(24.0, extent / 4));
    const double at = sideBySide ? p.x() - r.left() : p.y() - r.top();
    const bool before = reversed ? at > extent - band : at < band;
    const bool after = reversed ? at < band : at > extent - band;
    if (before)
      index = i;
    else if (after)
      index = i + 1;
    else
      return gap;  // the middle of a thumbnail: never
  }
  if (index < 0) {
    for (const Row& row : rows) {
      if (p.y() >= row.top && p.y() <= row.bottom) {
        // Beside thumbnails: only the space between two of them in one row counts.
        if (row.first == row.last || p.x() < row.left || p.x() > row.right)
          return gap;
        for (int i = row.first + 1; i <= row.last; ++i) {
          const QRectF& page = rects[size_t(i)].second;
          if (row.reversed ? p.x() > page.right() : p.x() < page.left()) {
            index = i;
            break;
          }
        }
        if (index < 0)
          return gap;
        break;
      }
    }
  }
  if (index < 0) {
    // Between rows, above the first or below the last.
    size_t next = 0;
    while (next < rows.size() && rows[next].top < p.y())
      ++next;
    index = next < rows.size() ? rows[next].first : n;
  }
  // Never between the two halves of one split scan.
  if (index > 0 && index < n && rects[size_t(index - 1)].first.imageId() == rects[size_t(index)].first.imageId())
    return gap;
  // The line: between two thumbnails side by side it stands upright, otherwise it lies flat.
  if (index > 0 && index < n && rowOf[size_t(index - 1)] == rowOf[size_t(index)]) {
    const QRectF& a = rects[size_t(index - 1)].second;
    const QRectF& b = rects[size_t(index)].second;
    const QRectF& leftOne = a.left() < b.left() ? a : b;
    const QRectF& rightOne = a.left() < b.left() ? b : a;
    const double x = (leftOne.right() + rightOne.left()) / 2;
    gap.line = QLineF(x, std::min(a.top(), b.top()), x, std::max(a.bottom(), b.bottom()));
  } else if (index == 0) {
    const QRectF& r = rects[0].second;
    gap.line = QLineF(r.left(), r.top() - 4, r.right(), r.top() - 4);
  } else if (index == n) {
    const QRectF& r = rects[size_t(n - 1)].second;
    gap.line = QLineF(r.left(), r.bottom() + 4, r.right(), r.bottom() + 4);
  } else {
    const QRectF& r = rects[size_t(index)].second;
    const double y = (rows[size_t(rowOf[size_t(index - 1)])].bottom + r.top()) / 2;
    gap.line = QLineF(r.left(), y, r.right(), y);
  }
  gap.valid = true;
  gap.index = index;
  gap.before = index < n ? rects[size_t(index)].first.imageId() : ImageId();
  return gap;
}

void ThumbnailDragDrop::showLine(const Gap& gap) {
  if (!gap.valid || gap.line.isNull())
    return hideLine();
  const QPoint a = m_view->mapFromScene(gap.line.p1()), b = m_view->mapFromScene(gap.line.p2());
  // A thick bar with an arrow head at each end, pointing into the gap (1.0.84).
  const int across = 14;
  const bool flat = a.y() == b.y();
  static_cast<DropLine*>(m_line)->setFlat(flat);
  if (flat)
    m_line->setGeometry(QRect(QPoint(a.x() - 8, a.y() - across / 2), QSize(std::max(24, b.x() - a.x() + 16), across)));
  else
    m_line->setGeometry(QRect(QPoint(a.x() - across / 2, a.y() - 8), QSize(across, std::max(24, b.y() - a.y() + 16))));
  m_line->show();
  m_line->raise();
}

void ThumbnailDragDrop::hideLine() {
  m_line->hide();
  m_scrollStep = 0;
  m_scrollDir = 0;
  m_scroll.stop();
}

void ThumbnailDragDrop::autoScroll(const int y) {
  const int h = m_view->viewport()->height();
  const int edge = std::clamp(h / 8, 48, 120);  // the scroll band at the top and bottom (1.0.85)
  const int dir = y < edge ? -1 : y > h - edge ? 1 : 0;
  if (dir == 0) {
    m_scrollDir = 0;
    m_scrollStep = 0;
    m_scroll.stop();
    return;
  }
  m_scrollDepth = std::clamp(dir < 0 ? double(edge - y) / edge : double(y - (h - edge)) / edge, 0.0, 1.0);
  if (dir != m_scrollDir)
    m_scrollTime.restart();
  m_scrollDir = dir;
  if (!m_scroll.isActive())
    m_scroll.start();
}

bool ThumbnailDragDrop::acceptsAt(QDropEvent* event, Gap* gapOut) {
  const QString refusal = m_hooks.refusal ? m_hooks.refusal() : QString();
  if (!refusal.isEmpty()) {
    if (m_hooks.status)
      m_hooks.status(refusal);
    return false;
  }
  const bool internal = m_dragging && event->mimeData()->hasFormat(kMoveMime);
  if (!internal) {
    QStringList files = imageFiles(event->mimeData());
    files.erase(std::remove_if(files.begin(), files.end(),
                               [&](const QString& f) { return m_hooks.inProject && m_hooks.inProject(f); }),
                files.end());
    if (files.isEmpty())
      return false;
  }
  Gap gap = gapAt(m_view->mapToScene(event->position().toPoint()));
  if (gapOut)
    *gapOut = gap;
  return gap.valid;
}

void ThumbnailDragDrop::startDrag() {
  const auto rects = m_thumbs.itemSceneRects();
  const auto selection = m_hooks.selection ? m_hooks.selection() : std::vector<PageId>();
  const bool fromSelection = std::find(selection.begin(), selection.end(), m_pressed) != selection.end();
  m_dragImages.clear();
  QRectF pressedRect;
  for (const auto& item : rects) {
    const PageId id = item.first.id();
    if (id == m_pressed)
      pressedRect = item.second;
    const bool take
        = fromSelection ? std::find(selection.begin(), selection.end(), id) != selection.end() : id == m_pressed;
    if (take && std::find(m_dragImages.begin(), m_dragImages.end(), id.imageId()) == m_dragImages.end())
      m_dragImages.push_back(id.imageId());
  }
  if (m_dragImages.empty())
    return;
  auto* drag = new QDrag(m_view->viewport());
  auto* mime = new QMimeData;
  mime->setData(kMoveMime, QByteArray::number(qulonglong(m_dragImages.size())));
  // One page can also go onto a cover slot of the Create comic book window (1.0.82).
  // The dragged pages can also go onto the cover slots of the Create comic book window (1.0.82),
  // all of them in list order (1.0.85): one record per page, separated by a blank line.
  {
    QByteArray pages;
    for (const auto& item : rects) {
      const PageId id = item.first.id();
      const bool take
          = fromSelection ? std::find(selection.begin(), selection.end(), id) != selection.end() : id == m_pressed;
      if (!take)
        continue;
      if (!pages.isEmpty())
        pages += "\n\n";
      pages += pageMimeData(id);
    }
    mime->setData(kPageMime, pages);
  }
  drag->setMimeData(mime);
  if (!pressedRect.isNull()) {
    const QRect area = m_view->mapFromScene(pressedRect).boundingRect().intersected(m_view->viewport()->rect());
    QPixmap shot = m_view->viewport()->grab(area);
    if (!shot.isNull()) {
      QPixmap faded(shot.size());
      faded.fill(Qt::transparent);
      {
        QPainter p(&faded);
        p.setOpacity(0.6);
        p.drawPixmap(0, 0, shot);
      }
      drag->setPixmap(faded);
      drag->setHotSpot(m_pressPos - area.topLeft());
    }
  }
  m_dragging = true;
  drag->exec(Qt::MoveAction);
  m_dragging = false;
  m_pressed = PageId();
  hideLine();
}

bool ThumbnailDragDrop::eventFilter(QObject* watched, QEvent* event) {
  if (watched != m_view->viewport())
    return QObject::eventFilter(watched, event);
  switch (event->type()) {
    case QEvent::MouseButtonPress: {
      auto* me = static_cast<QMouseEvent*>(event);
      m_pressed = PageId();
      if (me->button() == Qt::LeftButton && !(me->modifiers() & Qt::ControlModifier)) {
        const QPointF p = m_view->mapToScene(me->position().toPoint());
        for (const auto& item : m_thumbs.itemSceneRects())
          if (item.second.contains(p)) {
            m_pressed = item.first.id();
            m_pressPos = me->position().toPoint();
            break;
          }
      }
      return false;
    }
    case QEvent::MouseMove: {
      auto* me = static_cast<QMouseEvent*>(event);
      if (m_pressed.isNull() || !(me->buttons() & Qt::LeftButton) || m_dragging)
        return false;
      if ((me->position().toPoint() - m_pressPos).manhattanLength() < QApplication::startDragDistance())
        return false;
      const QString refusal = m_hooks.refusal ? m_hooks.refusal() : QString();
      if (!refusal.isEmpty()) {
        if (m_hooks.status)
          m_hooks.status(refusal);
        m_pressed = PageId();
        return false;
      }
      startDrag();
      return true;
    }
    case QEvent::MouseButtonRelease:
      m_pressed = PageId();
      return false;
    case QEvent::DragEnter: {
      auto* e = static_cast<QDragEnterEvent*>(event);
      const bool internal = m_dragging && e->mimeData()->hasFormat(kMoveMime);
      const QString refusal = m_hooks.refusal ? m_hooks.refusal() : QString();
      if (!internal && imageFiles(e->mimeData()).isEmpty())
        return false;  // not ours: let the window see it
      if (!refusal.isEmpty()) {
        if (m_hooks.status)
          m_hooks.status(refusal);
        e->ignore();
        return true;
      }
      // Accept the drag itself, so moves keep coming; each move decides drop or no drop.
      e->setDropAction(internal ? Qt::MoveAction : Qt::CopyAction);
      e->accept();
      Gap gap;
      if (acceptsAt(e, &gap))
        showLine(gap);
      else {
        hideLine();
        e->setDropAction(Qt::IgnoreAction);
      }
      return true;
    }
    case QEvent::DragMove: {
      auto* e = static_cast<QDragMoveEvent*>(event);
      const bool internal = m_dragging && e->mimeData()->hasFormat(kMoveMime);
      autoScroll(e->position().toPoint().y());
      Gap gap;
      if (acceptsAt(e, &gap)) {
        showLine(gap);
        e->setDropAction(internal ? Qt::MoveAction : Qt::CopyAction);
        e->accept();
      } else {
        m_line->hide();
        e->ignore();
      }
      return true;
    }
    case QEvent::DragLeave:
      hideLine();
      return true;
    case QEvent::Drop: {
      auto* e = static_cast<QDropEvent*>(event);
      const bool internal = m_dragging && e->mimeData()->hasFormat(kMoveMime);
      Gap gap;
      const bool ok = acceptsAt(e, &gap);
      hideLine();
      if (!ok) {
        e->ignore();
        return true;
      }
      e->setDropAction(internal ? Qt::MoveAction : Qt::CopyAction);
      e->accept();
      if (internal) {
        // In front of the first scan from the gap on that does not move along (else: the end).
        ImageId before;
        const auto rects = m_thumbs.itemSceneRects();
        for (size_t i = size_t(gap.index); i < rects.size(); ++i) {
          const ImageId id = rects[i].first.imageId();
          if (std::find(m_dragImages.begin(), m_dragImages.end(), id) == m_dragImages.end()) {
            before = id;
            break;
          }
        }
        const auto images = m_dragImages;
        QTimer::singleShot(0, this, [this, images, before] {
          if (m_hooks.move)
            m_hooks.move(images, before);
        });
      } else {
        QStringList files = imageFiles(e->mimeData());
        files.erase(std::remove_if(files.begin(), files.end(),
                                   [&](const QString& f) { return m_hooks.inProject && m_hooks.inProject(f); }),
                    files.end());
        const ImageId before = gap.before;
        QTimer::singleShot(0, this, [this, files, before] {
          if (m_hooks.insert)
            m_hooks.insert(files, before);
        });
      }
      return true;
    }
    default:
      return false;
  }
}
