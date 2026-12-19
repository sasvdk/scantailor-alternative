// SPDX-License-Identifier: GPL-3.0-or-later
// JpegReader must give the pixels, format and resolution that Qt's JPEG plugin gives, and must hand
// every file it is unsure about back to Qt. Run without arguments for the self-contained checks, or
// with --compare <files or folders> to compare real scans and time both decoders.
#include <QBuffer>
#include <QByteArray>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <algorithm>
#include <csetjmp>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

#include "ImageLoader.h"
#include "JpegReader.h"

extern "C" {
#include <jpeglib.h>
}

namespace {
void require(bool ok, const QString& why) {
  if (!ok) {
    throw std::runtime_error(why.toStdString());
  }
}

// How to encode a test file. Sampling factors are those of the first component.
struct Spec {
  int components = 3;  // 1 gray, 3 color, 4 CMYK
  int hSampling = 2;
  int vSampling = 2;
  bool progressive = false;
  int densityUnit = 1;
  int xDensity = 300;
  int yDensity = 300;
  QByteArray exif;  // a complete APP1 payload, or empty
  QByteArray icc;   // a complete APP2 payload, or empty
};

struct EncodeErrors {
  jpeg_error_mgr base{};
  std::jmp_buf jump{};
};

void encodeFailed(j_common_ptr info) {
  std::longjmp(reinterpret_cast<EncodeErrors*>(info->err)->jump, 1);
}

// Detailed pixels so that upsampling and the IDCT see edges and noise in every block.
QImage makePattern(int width, int height) {
  QImage image(width, height, QImage::Format_RGB888);
  unsigned seed = 12345u + unsigned(width) * 31u + unsigned(height);
  for (int y = 0; y < height; ++y) {
    uchar* line = image.scanLine(y);
    for (int x = 0; x < width; ++x) {
      seed = seed * 1664525u + 1013904223u;
      const int noise = int(seed >> 28);
      line[3 * x] = uchar(std::min(255, (x * 255) / std::max(1, width - 1) + noise));
      line[3 * x + 1] = uchar(std::min(255, (y * 255) / std::max(1, height - 1) + ((x / 5 + y / 3) % 2) * 60));
      line[3 * x + 2] = uchar(std::min(255, 255 - ((x + y) * 255) / std::max(1, width + height - 2) + noise));
    }
  }
  return image;
}

void writeMarker(jpeg_compress_struct& info, int marker, const QByteArray& payload) {
  jpeg_write_marker(&info, marker, reinterpret_cast<const JOCTET*>(payload.constData()), unsigned(payload.size()));
}

QByteArray encode(const QImage& rgb, const Spec& spec) {
  jpeg_compress_struct info{};
  EncodeErrors errors;
  unsigned char* buffer = nullptr;
  unsigned long bufferSize = 0;
  info.err = jpeg_std_error(&errors.base);
  errors.base.error_exit = encodeFailed;
  if (setjmp(errors.jump)) {
    jpeg_destroy_compress(&info);
    std::free(buffer);
    throw std::runtime_error("Test JPEG could not be encoded");
  }
  jpeg_create_compress(&info);
  jpeg_mem_dest(&info, &buffer, &bufferSize);
  info.image_width = JDIMENSION(rgb.width());
  info.image_height = JDIMENSION(rgb.height());
  info.input_components = spec.components;
  info.in_color_space = spec.components == 1 ? JCS_GRAYSCALE : (spec.components == 4 ? JCS_CMYK : JCS_RGB);
  jpeg_set_defaults(&info);
  jpeg_set_quality(&info, 85, TRUE);
  if (spec.components == 3) {
    info.comp_info[0].h_samp_factor = spec.hSampling;
    info.comp_info[0].v_samp_factor = spec.vSampling;
  }
  if (spec.progressive) {
    jpeg_simple_progression(&info);
  }
  info.density_unit = UINT8(spec.densityUnit);
  info.X_density = UINT16(spec.xDensity);
  info.Y_density = UINT16(spec.yDensity);
  jpeg_start_compress(&info, TRUE);
  if (!spec.exif.isEmpty()) {
    writeMarker(info, JPEG_APP0 + 1, spec.exif);
  }
  if (!spec.icc.isEmpty()) {
    writeMarker(info, JPEG_APP0 + 2, spec.icc);
  }
  std::vector<uchar> row(size_t(rgb.width()) * spec.components);
  while (info.next_scanline < info.image_height) {
    const uchar* source = rgb.constScanLine(int(info.next_scanline));
    for (int x = 0; x < rgb.width(); ++x) {
      for (int c = 0; c < spec.components; ++c) {
        row[size_t(x) * spec.components + c] = source[3 * x + (c % 3)];
      }
    }
    JSAMPROW rowPointer = row.data();
    jpeg_write_scanlines(&info, &rowPointer, 1);
  }
  jpeg_finish_compress(&info);
  jpeg_destroy_compress(&info);
  const QByteArray bytes(reinterpret_cast<const char*>(buffer), qsizetype(bufferSize));
  std::free(buffer);
  return bytes;
}

// "Exif\0\0" and a TIFF block whose first IFD holds the given SHORT tags.
QByteArray makeExif(bool littleEndian, const std::vector<std::pair<quint16, quint16>>& tags) {
  QByteArray out("Exif\0\0", 6);
  auto put16 = [&](quint16 value) {
    out.append(char(littleEndian ? value & 0xFF : value >> 8));
    out.append(char(littleEndian ? value >> 8 : value & 0xFF));
  };
  out.append(littleEndian ? "II" : "MM");
  put16(0x2A);
  // The IFD offset is a 32-bit value (8): the low half comes first in little-endian files.
  put16(littleEndian ? 8 : 0);
  put16(littleEndian ? 0 : 8);
  put16(quint16(tags.size()));
  for (const auto& tag : tags) {
    put16(tag.first);
    put16(3);                     // SHORT
    put16(littleEndian ? 1 : 0);  // 32-bit count of 1
    put16(littleEndian ? 0 : 1);
    put16(tag.second);
    put16(0);
  }
  put16(0);
  put16(0);
  return out;
}

QImage qtDecode(const QByteArray& bytes) {
  QByteArray copy = bytes;
  QBuffer buffer(&copy);
  buffer.open(QIODevice::ReadOnly);
  QImageReader reader(&buffer);
  reader.setAutoTransform(true);
  reader.setFormat("jpeg");
  QImage image;
  reader.read(&image);
  return image;
}

QImage sirDecode(const QByteArray& bytes) {
  QByteArray copy = bytes;
  QBuffer buffer(&copy);
  buffer.open(QIODevice::ReadOnly);
  return JpegReader::readImage(buffer);
}

QString sameAs(const QImage& expected, const QImage& actual) {
  if (expected.format() != actual.format()) {
    return QString("format %1 against %2").arg(int(actual.format())).arg(int(expected.format()));
  }
  if (expected.size() != actual.size()) {
    return "size differs";
  }
  if (expected.dotsPerMeterX() != actual.dotsPerMeterX() || expected.dotsPerMeterY() != actual.dotsPerMeterY()) {
    return QString("dpm %1x%2 against %3x%4")
        .arg(actual.dotsPerMeterX())
        .arg(actual.dotsPerMeterY())
        .arg(expected.dotsPerMeterX())
        .arg(expected.dotsPerMeterY());
  }
  const int rowBytes = expected.width() * (expected.depth() / 8);
  for (int y = 0; y < expected.height(); ++y) {
    if (std::memcmp(expected.constScanLine(y), actual.constScanLine(y), size_t(rowBytes)) != 0) {
      return QString("pixels differ in row %1").arg(y);
    }
  }
  return QString();
}

void requireSame(const QByteArray& bytes, const QString& name) {
  const QImage expected = qtDecode(bytes);
  require(!expected.isNull(), name + ": Qt cannot decode the test file");
  const QImage actual = sirDecode(bytes);
  require(!actual.isNull(), name + ": JpegReader refused a file it should take");
  const QString difference = sameAs(expected, actual);
  require(difference.isEmpty(), name + ": " + difference);
}

void requireFallback(const QByteArray& bytes, const QString& name) {
  QByteArray copy = bytes;
  QBuffer buffer(&copy);
  buffer.open(QIODevice::ReadOnly);
  require(JpegReader::readImage(buffer).isNull(), name + ": JpegReader took a file that must go to Qt");
  require(buffer.pos() == 0, name + ": device position not restored");
  // Through the loader the result is Qt's.
  buffer.seek(0);
  const QImage loaded = ImageLoader::load(buffer, 0);
  const QString difference = sameAs(qtDecode(bytes), loaded);
  require(difference.isEmpty(), name + " through ImageLoader: " + difference);
}

void checkSampling() {
  const QSize sizes[] = {{1, 1}, {17, 9}, {33, 65}, {64, 64}, {250, 131}};
  for (const QSize& size : sizes) {
    const QImage pattern = makePattern(size.width(), size.height());
    for (const bool progressive : {false, true}) {
      for (const auto& sampling : {std::pair<int, int>{1, 1}, {2, 1}, {1, 2}, {2, 2}}) {
        Spec spec;
        spec.hSampling = sampling.first;
        spec.vSampling = sampling.second;
        spec.progressive = progressive;
        requireSame(encode(pattern, spec), QString("color %1x%2 sampling %3x%4%5")
                                               .arg(size.width())
                                               .arg(size.height())
                                               .arg(sampling.first)
                                               .arg(sampling.second)
                                               .arg(progressive ? " progressive" : ""));
      }
      Spec gray;
      gray.components = 1;
      gray.progressive = progressive;
      requireSame(encode(pattern, gray),
                  QString("gray %1x%2%3").arg(size.width()).arg(size.height()).arg(progressive ? " progressive" : ""));
    }
  }
  std::cout << "Gray and color JPEGs (sampling, progressive, odd sizes) decode like Qt" << std::endl;
}

void checkResolution() {
  const QImage pattern = makePattern(40, 30);
  const std::pair<int, int> densities[]
      = {{1, 1}, {72, 72}, {96, 96}, {150, 300}, {300, 300}, {600, 600}, {1200, 1200}};
  for (const int unit : {0, 1, 2}) {
    for (const auto& density : densities) {
      Spec spec;
      spec.densityUnit = unit;
      spec.xDensity = density.first;
      spec.yDensity = density.second;
      requireSame(encode(pattern, spec),
                  QString("density unit %1 %2x%3").arg(unit).arg(density.first).arg(density.second));
    }
  }
  std::cout << "JFIF resolution gives the same dots per meter as Qt" << std::endl;
}

void checkFallbacks() {
  const QImage pattern = makePattern(33, 21);
  Spec cmyk;
  cmyk.components = 4;
  requireFallback(encode(pattern, cmyk), "CMYK");
  for (int orientation = 2; orientation <= 8; ++orientation) {
    for (const bool littleEndian : {true, false}) {
      Spec spec;
      spec.exif = makeExif(littleEndian, {{0x0112, quint16(orientation)}});
      requireFallback(encode(pattern, spec), QString("EXIF orientation %1").arg(orientation));
    }
  }
  Spec upright;
  upright.exif = makeExif(true, {{0x0112, 1}});
  requireSame(encode(pattern, upright), "EXIF orientation 1");
  Spec resolution;
  resolution.exif = makeExif(false, {{0x011A, 72}});
  requireFallback(encode(pattern, resolution), "EXIF resolution");
  Spec broken;
  broken.exif = QByteArray("Exif\0\0II", 8);
  requireFallback(encode(pattern, broken), "short EXIF block");
  Spec icc;
  icc.icc = QByteArray("ICC_PROFILE\0\1\1", 14) + QByteArray(40, 'x');
  requireFallback(encode(pattern, icc), "ICC profile");
  const QByteArray whole = encode(makePattern(200, 150), Spec());
  requireFallback(whole.left(whole.size() / 2), "truncated file");
  requireFallback(QByteArray("\xFF\xD8\xFF not a jpeg"), "garbage after the signature");
  // The user's allocation limit holds: a 1 MB limit and a 2 MB color image go to Qt, which refuses it.
  const int savedLimit = QImageReader::allocationLimit();
  QImageReader::setAllocationLimit(1);
  const QByteArray large = encode(makePattern(700, 700), Spec());
  const bool taken = !sirDecode(large).isNull();
  const bool qtRefuses = qtDecode(large).isNull();
  QImageReader::setAllocationLimit(savedLimit);
  require(!taken && qtRefuses, "A file above the allocation limit was decoded");
  std::cout << "CMYK, rotated, ICC, damaged and over-limit files go back to Qt unchanged" << std::endl;
}

void checkLoaderOffset() {
  const QByteArray jpeg = encode(makePattern(20, 20), Spec());
  QByteArray padded = QByteArray(10, 'z') + jpeg;
  QBuffer buffer(&padded);
  buffer.open(QIODevice::ReadOnly);
  buffer.seek(10);
  const QImage image = JpegReader::readImage(buffer);
  require(!image.isNull() && sameAs(qtDecode(jpeg), image).isEmpty(), "Reading from an offset gave other pixels");
  std::cout << "Reading from a device offset works" << std::endl;
}

QByteArray readFile(const QString& path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

double medianMs(std::vector<double>& samples) {
  std::sort(samples.begin(), samples.end());
  return samples[samples.size() / 2];
}

// Real scans: byte identity and the time of both decoders (median of several runs).
int compareFiles(const QStringList& arguments) {
  QStringList files;
  for (const QString& argument : arguments) {
    if (QFileInfo(argument).isDir()) {
      QDirIterator it(argument, {"*.jpg", "*.jpeg", "*.JPG", "*.JPEG"}, QDir::Files, QDirIterator::Subdirectories);
      while (it.hasNext()) {
        files << it.next();
      }
    } else {
      files << argument;
    }
  }
  int differing = 0;
  int fallbacks = 0;
  double qtTotal = 0;
  double sirTotal = 0;
  for (const QString& path : files) {
    const QByteArray bytes = readFile(path);
    const QImage expected = qtDecode(bytes);
    const QImage actual = sirDecode(bytes);
    std::vector<double> qtTimes;
    std::vector<double> sirTimes;
    for (int run = 0; run < 5; ++run) {
      QElapsedTimer timer;
      timer.start();
      qtDecode(bytes);
      qtTimes.push_back(timer.nsecsElapsed() / 1e6);
      timer.restart();
      sirDecode(bytes);
      sirTimes.push_back(timer.nsecsElapsed() / 1e6);
    }
    const bool taken = !actual.isNull();
    const QString difference = taken ? sameAs(expected, actual) : QString();
    fallbacks += taken ? 0 : 1;
    differing += difference.isEmpty() ? 0 : 1;
    if (taken) {
      qtTotal += medianMs(qtTimes);
      sirTotal += medianMs(sirTimes);
    }
    std::cout << qPrintable(QFileInfo(path).fileName()) << " " << expected.width() << "x" << expected.height()
              << (taken ? (difference.isEmpty() ? " identical" : " DIFFERENT " + difference.toStdString())
                        : " fallback to Qt")
              << " qt " << medianMs(qtTimes) << " ms, new " << medianMs(sirTimes) << " ms" << std::endl;
  }
  std::cout << files.size() << " files, " << differing << " different, " << fallbacks << " fallbacks; decode time of "
            << "taken files: Qt " << qtTotal << " ms, new " << sirTotal << " ms" << std::endl;
  return differing == 0 ? 0 : 1;
}
}  // namespace

int main(int argc, char** argv) {
  QGuiApplication app(argc, argv);
  try {
    if (argc > 2 && QString::fromLocal8Bit(argv[1]) == "--compare") {
      return compareFiles(app.arguments().mid(2));
    }
    checkSampling();
    checkResolution();
    checkFallbacks();
    checkLoaderOffset();
  } catch (const std::exception& error) {
    std::cerr << "FAILED: " << error.what() << std::endl;
    return 1;
  }
  return 0;
}
