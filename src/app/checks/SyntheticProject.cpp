// SPDX-License-Identifier: GPL-3.0-or-later
#include "SyntheticProject.h"
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kPageWidth = 400;
constexpr int kPageHeight = 600;
constexpr int kBarLeft = 60;
constexpr int kBarTop = 70;
constexpr int kBarRowStep = 38;
constexpr int kBarHeight = 14;
constexpr int kBarMaxWidth = 280;
constexpr int kRowsPerPage = 12;
constexpr int kVariedMinRows = 4;
constexpr int kVariedRowSpan = 9;  // varied pages have 4 to 12 rows of bars

// Small dark squares, small enough for the spot finder of the fill zone editor (under 60 pixels).
void drawSpecks(QPainter& painter, const std::vector<QPoint>& centers) {
  constexpr int kSpeckSize = 5;
  for (const QPoint& center : centers)
    painter.fillRect(center.x() - kSpeckSize / 2, center.y() - kSpeckSize / 2, kSpeckSize, kSpeckSize, Qt::black);
}

// Blocks of bars instead of text, so the pages need no font and look the same on every machine.
QImage drawPage(const int pageIndex, const SyntheticProjectOptions& options, const SyntheticPage& page) {
  QImage image(kPageWidth, kPageHeight, QImage::Format_RGB32);
  image.fill(page.paper);
  image.setDotsPerMeterX(11811);
  image.setDotsPerMeterY(11811);
  QPainter painter(&image);
  painter.save();
  if (page.shearDegrees != 0) {
    painter.translate(kPageWidth / 2.0, kPageHeight / 2.0);
    painter.shear(std::tan(page.shearDegrees * kPi / 180.0), 0);
    painter.translate(-kPageWidth / 2.0, -kPageHeight / 2.0);
  }
  const int rows = options.varySizes ? kVariedMinRows + (pageIndex * 5) % kVariedRowSpan : kRowsPerPage;
  for (int row = 0; row < rows; ++row) {
    painter.fillRect(kBarLeft, kBarTop + row * kBarRowStep, kBarMaxWidth - 10 * ((row + pageIndex) % 4), kBarHeight,
                     Qt::black);
  }
  painter.restore();
  drawSpecks(painter, page.specks);
  painter.end();
  return image;
}

QString pageFileName(const int pageIndex, const SyntheticProjectOptions& options, const SyntheticPage& page) {
  const int number = options.firstNumber + pageIndex;
  return QString(options.namePattern).arg(number, options.digits, 10, QChar('0')) + (page.jpeg ? ".jpg" : ".png");
}

}  // namespace

SyntheticProjectOptions plainProject(const int pageCount) {
  SyntheticProjectOptions options;
  options.pageCount = pageCount;
  return options;
}

SyntheticProjectOptions numberedProject(const int pageCount, const int firstNumber) {
  SyntheticProjectOptions options = plainProject(pageCount);
  options.baseName = "trs";
  options.namePattern = "page-%1";
  options.digits = 3;
  options.firstNumber = firstNumber;
  return options;
}

QString writeSyntheticProject(const QString& folder, const int pageCount) {
  SyntheticProjectOptions options;
  options.pageCount = pageCount;
  return writeSyntheticProject(folder, options);
}

// A small project made on the spot: pages with a few dark blocks, so every stage has work.
QString writeSyntheticProject(const QString& folder, const SyntheticProjectOptions& options) {
  QDir().mkpath(folder + "/out/cache");
  QString files, images, pages;
  for (int i = 0; i < options.pageCount; ++i) {
    const auto found = options.pages.find(options.firstNumber + i);
    const SyntheticPage page = found == options.pages.end() ? SyntheticPage() : found->second;
    const QImage image = drawPage(i, options, page);
    const QString name = pageFileName(i, options, page);
    if (!image.save(folder + "/" + name, nullptr, page.jpeg ? 95 : -1))
      throw std::runtime_error("could not write a test page");
    const int fileId = 100 + i, imageId = 200 + i, pageId = 300 + i;
    files += QString("<file id=@%1@ dirId=@1@ name=@%2@/>").arg(fileId).arg(name);
    images += QString(
                  "<image id=@%1@ fileId=@%2@ fileImage=@0@ subPages=@1@><size width=@400@ height=@600@/>"
                  "<dpi horizontal=@300@ vertical=@300@/></image>")
                  .arg(imageId)
                  .arg(fileId);
    pages += QString("<page id=@%1@ imageId=@%2@ subPage=@single@/>").arg(pageId).arg(imageId);
  }
  QString xml = QString(
                    "<project version=@4@ outputDirectory=@out@ layoutDirection=@LTR@><directories>"
                    "<directory id=@1@ path=@.@/></directories><files>%1</files><images>%2</images>"
                    "<pages>%3</pages><filters/></project>")
                    .arg(files, images, pages);
  xml.replace(QChar('@'), QChar('"'));
  const QString path = folder + "/" + options.baseName + ".ScanTailor";
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly) || file.write(xml.toUtf8()) < 0)
    throw std::runtime_error("could not write the test project");
  return path;
}
