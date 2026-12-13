// SPDX-License-Identifier: GPL-3.0-or-later
#include "PagePreviewWindow.h"

#include <QCloseEvent>
#include <QFileInfo>
#include <QInputDialog>
#include <QKeyEvent>
#include <QPainter>
#include <QPointer>
#include <QThreadPool>
#include <QWheelEvent>
#include <algorithm>

#include "ImageLoader.h"

PagePreviewWindow::PagePreviewWindow(std::vector<Item> items, const int startIndex, QWidget* parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint), m_items(std::move(items)) {
  setObjectName(QStringLiteral("pagePreviewWindow"));
  setWindowTitle(tr("Preview"));
  setAttribute(Qt::WA_DeleteOnClose);
  setWindowModality(Qt::ApplicationModal);
  setAttribute(Qt::WA_OpaquePaintEvent);
  setFocusPolicy(Qt::StrongFocus);
  setCursor(Qt::BlankCursor);
  QPalette black = palette();
  black.setColor(QPalette::Window, Qt::black);
  setPalette(black);
  setAutoFillBackground(true);
  m_messageTimer.setSingleShot(true);
  connect(&m_messageTimer, &QTimer::timeout, this, [this] {
    m_message.clear();
    update();
  });
  m_index = m_items.empty() ? 0 : std::clamp(startIndex, 0, int(m_items.size()) - 1);
}

QSize PagePreviewWindow::targetSize() const {
  const qreal ratio = devicePixelRatioF();
  return QSize(qMax(1, int(width() * ratio)), qMax(1, int(height() * ratio)));
}

void PagePreviewWindow::showIndex(const int index) {
  if (m_items.empty())
    return;
  m_index = std::clamp(index, 0, int(m_items.size()) - 1);
  updateShown();
  // Read the neighbours ahead, so turning the page is instant.
  for (const int near : {m_index + 1, m_index - 1, m_index + 2}) {
    if (near >= 0 && near < int(m_items.size()))
      request(near);
  }
  const Item& item = currentItem();
  showMessage(tr("%1  ·  %2 of %3").arg(item.label).arg(m_index + 1).arg(m_items.size()), 1500);
}

void PagePreviewWindow::updateShown() {
  const QString& path = currentItem().path;
  m_shownMissing = m_missing.contains(path);
  if (m_cache.contains(path)) {
    m_shown = m_cache.value(path);
  } else if (!m_shownMissing) {
    m_shown = QImage();  // keeps the screen black for the moment it takes to load
    request(m_index);
  }
  // Keep only the pages around the current one.
  for (auto it = m_cache.begin(); it != m_cache.end();) {
    bool keep = false;
    for (int i = std::max(0, m_index - 3); i <= std::min(int(m_items.size()) - 1, m_index + 3); ++i) {
      if (m_items[size_t(i)].path == it.key())
        keep = true;
    }
    it = keep ? std::next(it) : m_cache.erase(it);
  }
  update();
}

void PagePreviewWindow::request(const int index) {
  const QString path = m_items[size_t(index)].path;
  if (path.isEmpty() || m_cache.contains(path) || m_missing.contains(path) || m_loading.contains(path))
    return;
  m_loading.insert(path);
  const QSize size = targetSize();
  const quint64 generation = m_generation;
  QPointer<PagePreviewWindow> self(this);
  QThreadPool::globalInstance()->start([self, path, size, generation] {
    QImage image;
    const bool exists = QFileInfo::exists(path);
    if (exists)
      image = ImageLoader::load(path);
    if (!image.isNull()) {
      if (image.format() == QImage::Format_Mono || image.format() == QImage::Format_MonoLSB
          || image.format() == QImage::Format_Indexed8) {
        image = image.convertToFormat(image.allGray() ? QImage::Format_Grayscale8 : QImage::Format_RGB32);
      }
      image = image.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    const bool missing = image.isNull();
    if (!self)
      return;
    QMetaObject::invokeMethod(
        self.data(),
        [self, path, generation, image, missing] {
          if (self)
            self->loaded(path, generation, image, missing);
        },
        Qt::QueuedConnection);
  });
}

void PagePreviewWindow::loaded(const QString& path, const quint64 generation, const QImage& image, const bool missing) {
  m_loading.remove(path);
  if (generation != m_generation) {
    if (!m_items.empty() && currentItem().path == path)
      request(m_index);
    return;
  }
  if (missing) {
    m_missing.insert(path);
  } else {
    m_cache.insert(path, image);
  }
  if (!m_items.empty() && currentItem().path == path) {
    m_shown = image;
    m_shownMissing = missing;
    update();
  }
}

void PagePreviewWindow::pageRendered(const PageId& page, const bool ok) {
  for (const Item& item : m_items) {
    if (item.page == page) {
      m_cache.remove(item.path);
      m_missing.remove(item.path);
      ++m_generation;  // a load of the old file may still be running
      m_loading.remove(item.path);
      if (currentItem().page == page) {
        request(m_index);
        showMessage(ok ? tr("%1 rendered again").arg(item.label) : tr("This page could not be rendered again."), 1500);
      }
    }
  }
  ++m_reloads;
}

void PagePreviewWindow::showMessage(const QString& text, const int ms) {
  m_message = text;
  m_messageTimer.start(ms);
  update();
}

QRectF PagePreviewWindow::imageRect() const {
  if (m_shown.isNull())
    return QRectF();
  const qreal ratio = devicePixelRatioF();
  const QSizeF size(m_shown.width() / ratio, m_shown.height() / ratio);
  return QRectF(QPointF((width() - size.width()) / 2, (height() - size.height()) / 2), size);
}

void PagePreviewWindow::paintEvent(QPaintEvent*) {
  QPainter painter(this);
  painter.fillRect(rect(), Qt::black);
  if (!m_shown.isNull()) {
    const QRectF target = imageRect();
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(target, m_shown);
  } else if (m_shownMissing && !m_items.empty()) {
    painter.setPen(QColor(200, 200, 200));
    QFont font = painter.font();
    font.setPointSizeF(font.pointSizeF() * 1.4);
    painter.setFont(font);
    const Item& item = currentItem();
    painter.drawText(
        rect(), Qt::AlignCenter | Qt::TextWordWrap,
        item.page.isNull()
            ? tr("%1\nThe file cannot be read.").arg(item.label)
            : tr("%1 is not rendered yet.\nProcess it in the Output stage to see it here.").arg(item.label));
  }
  if (!m_message.isEmpty()) {
    QFont font = painter.font();
    font.setPointSizeF(font.pointSizeF() * 1.15);
    painter.setFont(font);
    const QFontMetrics metrics(font);
    const QRect text = metrics.boundingRect(m_message).adjusted(-14, -7, 14, 7);
    const QRect box(QPoint((width() - text.width()) / 2, height() - text.height() - 28), text.size());
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 190));
    painter.drawRoundedRect(box, 6, 6);
    painter.setPen(QColor(235, 235, 235));
    painter.drawText(box, Qt::AlignCenter, m_message);
  }
}

void PagePreviewWindow::keyPressEvent(QKeyEvent* event) {
  if (m_items.empty()) {
    if (event->key() == Qt::Key_Escape)
      close();
    return;
  }
  if (m_exiting) {  // the owner is showing the page behind this window; a second Esc closes at once
    if (event->key() == Qt::Key_Escape)
      close();
    return;
  }
  switch (event->key()) {
    case Qt::Key_PageDown:
    case Qt::Key_Down:
    case Qt::Key_Right:
    case Qt::Key_Space:
      showIndex(m_index + 1);
      return;
    case Qt::Key_PageUp:
    case Qt::Key_Up:
    case Qt::Key_Left:
    case Qt::Key_Backspace:
      showIndex(m_index - 1);
      return;
    case Qt::Key_Home:
      showIndex(0);
      return;
    case Qt::Key_End:
      showIndex(int(m_items.size()) - 1);
      return;
    case Qt::Key_G:
      goToPageDialog();
      return;
    case Qt::Key_BracketLeft:
    case Qt::Key_BracketRight:
    case Qt::Key_BraceLeft:
    case Qt::Key_BraceRight: {
      const int direction = (event->key() == Qt::Key_BracketRight || event->key() == Qt::Key_BraceRight) ? 1 : -1;
      if (currentItem().page.isNull()) {
        showMessage(tr("Covers are shown as they are; [ and ] work on the pages."));
      } else if (toneRequested) {
        toneRequested(currentItem().page, direction);
      }
      return;
    }
    case Qt::Key_Escape:
      if (exitRequested && !m_exiting) {
        m_exiting = true;
        exitRequested(currentItem());
      } else {
        close();
      }
      return;
    default:
      QWidget::keyPressEvent(event);
  }
}

void PagePreviewWindow::wheelEvent(QWheelEvent* event) {
  if (m_exiting) {
    event->accept();
    return;
  }
  m_wheel += event->angleDelta().y();
  while (m_wheel <= -120) {
    m_wheel += 120;
    showIndex(m_index + 1);
  }
  while (m_wheel >= 120) {
    m_wheel -= 120;
    showIndex(m_index - 1);
  }
  event->accept();
}

void PagePreviewWindow::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  ++m_generation;
  m_cache.clear();
  m_loading.clear();
  if (!m_items.empty())
    updateShown();
}

void PagePreviewWindow::goToPageDialog() {
  setCursor(Qt::ArrowCursor);
  bool ok = false;
  const int number = QInputDialog::getInt(this, tr("Go to page"), tr("Enter the page number:"), m_index + 1, 1,
                                          int(m_items.size()), 1, &ok);
  setCursor(Qt::BlankCursor);
  if (ok)
    showIndex(number - 1);
}

void PagePreviewWindow::closeEvent(QCloseEvent* event) {
  if (!m_closing) {
    m_closing = true;
    if (closed && !m_items.empty())
      closed(currentItem());
  }
  QWidget::closeEvent(event);
}
