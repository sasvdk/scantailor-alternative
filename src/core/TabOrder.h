// (1.0.93) Keyboard Tab order that follows what is on screen. Qt's Tab order follows widget
// creation order, which does not match the layout once a panel moves sections around or adds
// controls in code. tabOrderByPosition() chains the focusable descendants of a widget in reading
// order (rows top to bottom, then left to right); installTabOrderByPosition() reruns it whenever
// the panel is shown, resized or a descendant is shown or hidden (section expand/collapse).
#ifndef STA_TAB_ORDER_H_
#define STA_TAB_ORDER_H_

#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QEvent>
#include <QFontMetrics>
#include <QObject>
#include <QPoint>
#include <QTimer>
#include <QWidget>
#include <algorithm>
#include <vector>

namespace tab_order {
// A focusable child that belongs to a composite control (the inside of a list, spin box or combo box).
inline bool insideComposite(QWidget* widget, QWidget* root) {
  for (QWidget* parent = widget->parentWidget(); parent && parent != root; parent = parent->parentWidget()) {
    if (qobject_cast<QAbstractItemView*>(parent) || qobject_cast<QAbstractSpinBox*>(parent)
        || qobject_cast<QComboBox*>(parent))
      return true;
  }
  return false;
}
}  // namespace tab_order

// Only meaningful once the layouts have set the geometry; does nothing while \p root is hidden.
inline void tabOrderByPosition(QWidget* root) {
  if (!root || !root->isVisible())
    return;
  struct Item {
    QWidget* widget;
    int x;
    int y;
  };
  std::vector<Item> items;
  for (QWidget* widget : root->findChildren<QWidget*>()) {
    if (!(widget->focusPolicy() & Qt::TabFocus) || widget->focusProxy() || widget->isWindow())
      continue;
    if (!widget->isVisibleTo(root) || tab_order::insideComposite(widget, root))
      continue;
    const QPoint at = widget->mapTo(root, QPoint(0, 0));
    items.push_back({widget, at.x(), at.y() + widget->height() / 2});
  }
  if (items.size() < 2)
    return;
  std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.y < b.y; });
  // Rows: controls whose centers are within half a line of the row's first control share a row.
  const int tolerance = std::max(4, root->fontMetrics().height() / 2);
  std::vector<Item> ordered;
  for (size_t begin = 0; begin < items.size();) {
    size_t end = begin + 1;
    while (end < items.size() && items[end].y - items[begin].y <= tolerance)
      ++end;
    std::stable_sort(items.begin() + begin, items.begin() + end,
                     [](const Item& a, const Item& b) { return a.x < b.x; });
    ordered.insert(ordered.end(), items.begin() + begin, items.begin() + end);
    begin = end;
  }
  // The chain starts where the panel's first control sat before: after the last focusable widget
  // that precedes the panel. A top-level window has no such widget and keeps its own start.
  QWidget* previous = nullptr;
  for (QWidget* candidate = root->previousInFocusChain();
       candidate && candidate != root && !root->isAncestorOf(candidate);
       candidate = candidate->previousInFocusChain()) {
    if (candidate->focusPolicy() != Qt::NoFocus && candidate->window() == root->window()) {
      previous = candidate;
      break;
    }
  }
  for (const Item& item : ordered) {
    if (previous && previous != item.widget)
      QWidget::setTabOrder(previous, item.widget);
    previous = item.widget;
  }
}

namespace tab_order {
class Follower : public QObject {
 public:
  explicit Follower(QWidget* root) : QObject(root), m_root(root) {
    root->installEventFilter(this);
    schedule();
  }

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override {
    switch (event->type()) {
      case QEvent::Show:
      case QEvent::Hide:
        schedule();
        break;
      case QEvent::LayoutRequest:
      case QEvent::Resize:
      case QEvent::ChildAdded:
        if (watched == m_root)
          schedule();
        break;
      default:
        break;
    }
    return false;
  }

 private:
  void schedule() {
    if (m_pending)
      return;
    m_pending = true;
    QTimer::singleShot(0, this, [this] {
      m_pending = false;
      // Watch every descendant for show/hide; installing the same filter twice is harmless.
      for (QWidget* widget : m_root->findChildren<QWidget*>())
        widget->installEventFilter(this);
      tabOrderByPosition(m_root);
    });
  }
  QWidget* m_root;
  bool m_pending = false;
};
}  // namespace tab_order

// Keeps the Tab order of \p root in reading order for as long as \p root lives.
inline void installTabOrderByPosition(QWidget* root) {
  if (root)
    new tab_order::Follower(root);
}

#endif
