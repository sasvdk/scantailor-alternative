// SPDX-License-Identifier: GPL-3.0-or-later
#include "PsdReader.h"
#include "Dpm.h"
#include <QDataStream>
#include <QIODevice>
#include <algorithm>
#include <stdexcept>
#include <vector>

namespace {
void check(bool valid) {
  if (!valid)
    throw std::runtime_error(
        "Unsupported or damaged PSD. Use an 8-bit RGB or grayscale PSD with a saved composite image and raw or RLE "
        "compression.");
}
struct Header {
  quint16 channels = 0, mode = 0, compression = 0;
  quint32 width = 0, height = 0;
  Dpi dpi;
  int colors() const { return mode == 3 ? 3 : 1; }
};
void skip(QIODevice& device, qint64 bytes, qint64 end) {
  check(bytes >= 0 && device.pos() >= 0 && device.pos() <= end && bytes <= end - device.pos());
  check(device.seek(device.pos() + bytes));
}
Header readHeader(QIODevice& device) {
  check(device.isReadable() && !device.isSequential());
  QDataStream stream(&device);
  stream.setByteOrder(QDataStream::BigEndian);
  check(device.read(4) == "8BPS");
  quint16 version = 0, depth = 0;
  Header header;
  stream >> version;
  check(version == 1);
  check(device.read(6).size() == 6);
  stream >> header.channels >> header.height >> header.width >> depth >> header.mode;
  check(stream.status() == QDataStream::Ok && depth == 8 && (header.mode == 1 || header.mode == 3) && header.width > 0
        && header.height > 0 && header.width <= 100000 && header.height <= 100000
        && quint64(header.width) * header.height <= 300000000 && header.channels >= header.colors()
        && header.channels <= 16);
  quint32 length = 0;
  stream >> length;
  skip(device, length, device.size());  // Colour mode data.
  stream >> length;
  check(stream.status() == QDataStream::Ok && length <= device.size() - device.pos());
  const qint64 resourceEnd = device.pos() + length;
  while (device.pos() < resourceEnd) {
    check(resourceEnd - device.pos() >= 12 && device.read(4) == "8BIM");
    quint16 id = 0;
    quint8 nameLength = 0;
    stream >> id >> nameLength;
    skip(device, nameLength + ((nameLength + 1) % 2), resourceEnd);
    quint32 size = 0;
    stream >> size;
    check(stream.status() == QDataStream::Ok && size <= resourceEnd - device.pos());
    const qint64 end = device.pos() + size;
    if (id == 1005) {
      check(size >= 16);
      quint32 horizontal = 0, vertical = 0;
      quint16 horizontalUnit = 0, widthUnit = 0, verticalUnit = 0, heightUnit = 0;
      stream >> horizontal >> horizontalUnit >> widthUnit >> vertical >> verticalUnit >> heightUnit;
      // ResolutionInfo stores 16.16 pixels/inch. The unit fields only control
      // Photoshop's display units; they do not change the stored resolution.
      header.dpi = Dpi(qRound(horizontal / 65536.0), qRound(vertical / 65536.0));
    }
    skip(device, end - device.pos() + (size % 2), resourceEnd);
  }
  stream >> length;
  skip(device, length, device.size());  // Layer and mask data.
  stream >> header.compression;
  check(stream.status() == QDataStream::Ok && header.compression <= 1);
  const quint64 minimum = header.compression == 0 ? quint64(header.channels) * header.width * header.height
                                                  : quint64(header.channels) * header.height * 2;
  check(minimum <= quint64(device.size() - device.pos()));
  return header;
}
}  // namespace
bool PsdReader::canRead(QIODevice& device) {
  return device.peek(4) == "8BPS";
}
ImageMetadata PsdReader::readMetadata(QIODevice& device) {
  const auto header = readHeader(device);
  return ImageMetadata(QSize(int(header.width), int(header.height)), header.dpi);
}
QImage PsdReader::readImage(QIODevice& device) {
  const auto header = readHeader(device);
  const auto w = header.width, h = header.height;
  QDataStream stream(&device);
  stream.setByteOrder(QDataStream::BigEndian);
  std::vector<quint16> lengths;
  if (header.compression == 1) {
    lengths.resize(quint64(header.channels) * h);
    for (auto& length : lengths)
      stream >> length;
    check(stream.status() == QDataStream::Ok);
  }
  QImage image(int(w), int(h), QImage::Format_RGB32);
  if (image.isNull())
    throw std::bad_alloc();
  image.fill(Qt::white);
  QByteArray decoded(int(w), 0);
  // The established background reader's planar RGB/grayscale and PackBits
  // decoding is also used for source pages. No layer compositing takes place.
  for (int channel = 0; channel < header.colors(); ++channel)
    for (quint32 y = 0; y < h; ++y) {
      if (header.compression == 0)
        check(device.read(decoded.data(), w) == w);
      else {
        auto row = device.read(lengths[quint64(channel) * h + y]);
        check(row.size() == lengths[quint64(channel) * h + y]);
        int pos = 0, x = 0;
        while (pos < row.size()) {
          const int count = static_cast<signed char>(row[pos++]);
          if (count >= 0) {
            const int run = count + 1;
            check(pos + run <= row.size() && x + run <= int(w));
            std::copy_n(row.constData() + pos, run, decoded.data() + x);
            pos += run;
            x += run;
          } else if (count != -128) {
            const int run = 1 - count;
            check(pos < row.size() && x + run <= int(w));
            std::fill_n(decoded.data() + x, run, row[pos++]);
            x += run;
          }
        }
        check(x == int(w));
      }
      auto* dst = reinterpret_cast<QRgb*>(image.scanLine(y));
      for (quint32 x = 0; x < w; ++x) {
        const int value = static_cast<unsigned char>(decoded[int(x)]);
        if (header.colors() == 1)
          dst[x] = qRgb(value, value, value);
        else if (channel == 0)
          dst[x] = qRgb(value, qGreen(dst[x]), qBlue(dst[x]));
        else if (channel == 1)
          dst[x] = qRgb(qRed(dst[x]), value, qBlue(dst[x]));
        else
          dst[x] = qRgb(qRed(dst[x]), qGreen(dst[x]), value);
      }
    }
  if (!header.dpi.isNull()) {
    const Dpm dpm(header.dpi);
    image.setDotsPerMeterX(dpm.horizontal());
    image.setDotsPerMeterY(dpm.vertical());
  }
  check(stream.status() == QDataStream::Ok);
  return image;
}
