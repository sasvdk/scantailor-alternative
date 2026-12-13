#include "SourceImageOpener.h"
#include <QApplication>
#include <QPalette>
#include "StyledIconPack.h"
#include <QTemporaryDir>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <iostream>
#include <stdexcept>
static void check(bool value) {
  if (!value)
    throw std::runtime_error("Source opener check failed");
}
int main(int argc, char** argv) {
  QApplication app(argc, argv);
  auto icons = StyledIconPack::createDefault();
  for (const QColor color : {QColor(Qt::white), QColor(Qt::black)}) {
    QPalette palette;
    palette.setColor(QPalette::WindowText, color);
    app.setPalette(palette);
    QImage image = icons->getIcon("edit-source").pixmap(24, 24).toImage().convertToFormat(QImage::Format_ARGB32);
    bool found = false;
    for (int y = 0; y < image.height(); ++y)
      for (int x = 0; x < image.width(); ++x) {
        QColor pixel = image.pixelColor(x, y);
        if (pixel.alpha() > 250) {
          check(pixel.red() == color.red() && pixel.green() == color.green() && pixel.blue() == color.blue());
          found = true;
        }
      }
    check(found);
  }
  QTemporaryDir temp;
  check(temp.isValid());
  PageSequence pages;
  std::set<PageId> selected;
  auto add = [&](QString path, int frame, PageId::SubPage half) {
    PageId id(ImageId(path, frame), half);
    pages.append(PageInfo(id, ImageMetadata(), 2, false, false));
    selected.insert(id);
  };
  QStringList expected;
  for (int i = 0; i < 11; ++i) {
    QString path = temp.path() + QString::fromUtf8("/scan é # % ") + QString::number(i) + ".tif";
    QFile file(path);
    check(file.open(QIODevice::WriteOnly));
    file.write("test");
    file.close();
    expected.append(QFileInfo(path).canonicalFilePath());
    add(path, 1, PageId::LEFT_PAGE);
  }
  add(expected[0], 1, PageId::RIGHT_PAGE);
  add(expected[0], 2, PageId::SINGLE_PAGE);
  add(temp.path() + "/missing.tif", 0, PageId::SINGLE_PAGE);
  auto selection = source_images::collect(pages, selected);
  check(selection.files == expected && selection.missing.size() == 1);
  int confirmations = 0, opens = 0;
  auto cancel = source_images::dispatch(
      selection.files,
      [&](int n) {
        ++confirmations;
        check(n == 11);
        return false;
      },
      [&](const QUrl&) {
        ++opens;
        return true;
      });
  check(cancel.cancelled && confirmations == 1 && opens == 0);
  auto accepted = source_images::dispatch(
      selection.files,
      [&](int n) {
        ++confirmations;
        check(n == 11);
        return true;
      },
      [&](const QUrl& url) {
        check(url.isLocalFile());
        check(url.toLocalFile() == expected[opens]);
        ++opens;
        return opens != 3;
      });
  check(!accepted.cancelled && opens == 11 && accepted.failed == QStringList{expected[2]});
  opens = 0;
  source_images::dispatch(
      expected.mid(0, 10),
      [&](int) {
        throw std::runtime_error("Unexpected confirmation");
        return false;
      },
      [&](const QUrl&) {
        ++opens;
        return true;
      });
  check(opens == 10);
  check(source_images::collect(pages, {}).files.isEmpty());
  QString chosen = QString::fromUtf8("C:/Program Files/Image éditeur/editor.exe");
  int launched = 0, associated = 0;
  auto launcher = [&](const QString& program, const QStringList& args) {
    ++launched;
    check(program == chosen && args == QStringList{QDir::toNativeSeparators(expected[0])});
    return true;
  };
  auto defaultOpen = [&](const QUrl& file) {
    ++associated;
    check(file.toLocalFile() == expected[0]);
    return true;
  };
  check(source_images::openImage(QUrl::fromLocalFile(expected[0]), chosen, launcher, defaultOpen));
  check(launched == 1 && associated == 0);
  check(source_images::openImage(QUrl::fromLocalFile(expected[0]), QString(), launcher, defaultOpen));
  check(launched == 1 && associated == 1);
  check(!source_images::openImage(
      QUrl::fromLocalFile(expected[0]), chosen, [](const QString&, const QStringList&) { return false; }, defaultOpen));
  check(associated == 1);
  check(!source_images::openImage(QUrl("https://example.invalid/image.tif"), chosen, launcher, defaultOpen));
  check(launched == 1);
  std::cout << "PASS: deduplication, missing files, Unicode URLs, 10/11 threshold, cancellation, failures; no external "
               "apps launched\n";
}
