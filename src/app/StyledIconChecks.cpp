// SPDX-License-Identifier: GPL-3.0-or-later
// Checks that the recolored SVG icons are drawn once and then reused, and that a reused
// icon is never stale: it follows the palette, the mode and the size.
#include <QApplication>
#include <QIcon>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <iostream>
#include <stdexcept>
#include <string>

#include "StyledIconPack.h"

static void require(bool condition, const char* what) {
  if (!condition) {
    throw std::runtime_error(std::string("Styled icon check failed: ") + what);
  }
}

static const QSize kIconSize(48, 64);

static QImage drawnDirectly(const QIcon& icon, QIcon::Mode mode) {
  QImage image(kIconSize, QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::transparent);
  QPainter painter(&image);
  icon.paint(&painter, QRect(QPoint(0, 0), kIconSize), Qt::AlignCenter, mode);
  painter.end();
  return image;
}

static QImage asImage(const QPixmap& pixmap) {
  return pixmap.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

static bool hasVisiblePixels(const QImage& image) {
  for (int y = 0; y < image.height(); ++y) {
    for (int x = 0; x < image.width(); ++x) {
      if (qAlpha(image.pixel(x, y)) != 0) {
        return true;
      }
    }
  }
  return false;
}

static void setTextColors(const QColor& normal, const QColor& disabled) {
  QPalette palette = QApplication::palette();
  palette.setColor(QPalette::Normal, QPalette::WindowText, normal);
  palette.setColor(QPalette::Inactive, QPalette::WindowText, normal);
  palette.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
  QApplication::setPalette(palette);
}

static void checkReuse(const QIcon& icon) {
  const QPixmap first = icon.pixmap(kIconSize, 1.0);
  const QPixmap second = icon.pixmap(kIconSize, 1.0);
  require(first.size() == kIconSize, "the pixmap has the requested size");
  require(hasVisiblePixels(asImage(first)), "the icon is drawn");
  require(first.cacheKey() == second.cacheKey(), "the second request reuses the first pixmap");
  require(asImage(first) == drawnDirectly(icon, QIcon::Normal), "the reused pixmap equals a direct drawing");
}

static void checkNeverStale(const QIcon& icon) {
  const QImage dark = asImage(icon.pixmap(kIconSize, 1.0));
  const QImage disabled = asImage(icon.pixmap(kIconSize, 1.0, QIcon::Disabled));
  require(dark != disabled, "the disabled icon has its own color");

  const QPixmap smaller = icon.pixmap(QSize(24, 32), 1.0);
  require(smaller.size() == QSize(24, 32), "another size gets its own pixmap");

  // A color scheme change: the same request must give the new color.
  setTextColors(QColor(0xf0, 0xf0, 0xf0), QColor(0x70, 0x70, 0x70));
  const QImage light = asImage(icon.pixmap(kIconSize, 1.0));
  require(light != dark, "the icon follows the palette");
  require(light == drawnDirectly(icon, QIcon::Normal), "the icon in the new palette equals a direct drawing");

  // Back to the first scheme: the first drawing is valid again.
  setTextColors(QColor(0x10, 0x10, 0x10), QColor(0xa0, 0xa0, 0xa0));
  require(asImage(icon.pixmap(kIconSize, 1.0)) == dark, "the first palette gives the first icon again");
}

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  try {
    setTextColors(QColor(0x10, 0x10, 0x10), QColor(0xa0, 0xa0, 0xa0));
    const auto iconPack = StyledIconPack::createDefault();
    const QIcon leftPage = iconPack->getIcon("left_page_thumb");
    const QIcon rightPage = iconPack->getIcon("right_page_thumb");
    require(!leftPage.isNull() && !rightPage.isNull(), "the page icons exist");
    checkReuse(leftPage);
    checkReuse(rightPage);
    require(asImage(leftPage.pixmap(kIconSize, 1.0)) != asImage(rightPage.pixmap(kIconSize, 1.0)),
            "two icons of the same size do not share a pixmap");
    checkNeverStale(leftPage);
  } catch (const std::exception& error) {
    std::cerr << error.what() << "\n";
    return 1;
  }
  std::cout << "PASS: styled icons are drawn once per file, size, mode and color\n";
  return 0;
}
