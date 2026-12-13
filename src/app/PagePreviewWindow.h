// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_APP_PAGEPREVIEWWINDOW_H_
#define SCANTAILOR_APP_PAGEPREVIEWWINDOW_H_

#include <QHash>
#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QSet>
#include <QSize>
#include <QString>
#include <QTimer>
#include <QWidget>
#include <functional>
#include <vector>

#include "PageId.h"

/**
 * Preview from the start (Tools > Preview from the start, Ctrl+Shift+P): the rendered pages
 * (and the comic covers) one at a time, full screen on black, like a comic book reader. Page Up /
 * Page Down / the mouse wheel turn pages, Home and End go to the first and last page, G or
 * Ctrl+G asks for a page number, [ and ] make a grayscale page lighter or darker, Esc closes it.
 * It only shows; fill zones are edited in the main window's full screen Fill zones mode (Ctrl+P).
 */
class PagePreviewWindow : public QWidget {
  Q_OBJECT
 public:
  struct Item {
    PageId page;    // null for a comic book cover
    QString path;   // the rendered output file (or the cover file)
    QString label;  // "Page 12" or "Front cover"
  };

  PagePreviewWindow(std::vector<Item> items, int startIndex, QWidget* parent = nullptr);

  int currentIndex() const { return m_index; }

  const Item& currentItem() const { return m_items[size_t(m_index)]; }

  const std::vector<Item>& items() const { return m_items; }

  void showIndex(int index);

  /** The page's output file was written again: show the new version. */
  void pageRendered(const PageId& page, bool ok);

  /** A short note at the bottom of the screen. */
  void showMessage(const QString& text, int ms = 2500);

  /** The image now on screen (for checks); null while it loads or for a missing file. */
  QImage shownImage() const { return m_shown; }

  int reloadCount() const { return m_reloads; }

  /** Where the image is drawn, in logical coordinates (null while nothing is shown). */
  QRectF imageRect() const;

  /** [ (-1) or ] (+1) on a page; the owner changes its tone and re-renders it. */
  std::function<void(const PageId& page, int direction)> toneRequested;

  /** Esc: the owner shows the page seen last behind the window and closes it when that is done. */
  std::function<void(const Item& last)> exitRequested;

  /** The window closed: the item seen last. */
  std::function<void(const Item& last)> closed;

  /** The note now at the bottom of the screen (for checks). */
  QString message() const { return m_message; }

 protected:
  void paintEvent(QPaintEvent* event) override;
  void keyPressEvent(QKeyEvent* event) override;
  void wheelEvent(QWheelEvent* event) override;
  void resizeEvent(QResizeEvent* event) override;
  void closeEvent(QCloseEvent* event) override;

 private:
  void request(int index);
  void loaded(const QString& path, quint64 generation, const QImage& image, bool missing);
  void updateShown();
  void goToPageDialog();
  QSize targetSize() const;

  std::vector<Item> m_items;
  int m_index = 0;
  QImage m_shown;
  bool m_shownMissing = false;
  QHash<QString, QImage> m_cache;  // path -> image scaled to the screen
  QSet<QString> m_missing;
  QSet<QString> m_loading;
  quint64 m_generation = 1;  // bumped when the size changes, so stale results are dropped
  QString m_message;
  QTimer m_messageTimer;
  bool m_exiting = false;
  int m_wheel = 0;
  int m_reloads = 0;
  bool m_closing = false;
};

#endif
