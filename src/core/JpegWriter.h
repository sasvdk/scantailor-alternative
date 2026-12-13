#ifndef SCANTAILOR_CORE_JPEGWRITER_H_
#define SCANTAILOR_CORE_JPEGWRITER_H_

#include <QImage>
#include <QString>

// JPG settings for converting finished pages and covers (Tools > Create comic book file).
struct JpegOptions {
  int quality = 80;            // libjpeg's quality scale, the same as IrfanView's
  bool noSubsampling = false;  // colour: 4:4:4 instead of 4:2:0
  bool progressive = false;
  bool grayscaleAsGray = true;  // grayscale content as a one-channel JPG
  bool keepDpi = true;          // the image's resolution in the JFIF header
  int maxHeight = 0;            // 0: keep the size; else scale down to this height
  bool toProjectDpi = false;    // pictures above the project's DPI are scaled down to it
  int targetDpi = 0;            // set per picture by the export: scale down to this DPI (0: no)

  bool operator==(const JpegOptions& o) const {
    return quality == o.quality && noSubsampling == o.noSubsampling && progressive == o.progressive
           && grayscaleAsGray == o.grayscaleAsGray && keepDpi == o.keepDpi && maxHeight == o.maxHeight
           && toProjectDpi == o.toProjectDpi;
  }
  bool operator!=(const JpegOptions& o) const { return !(*this == o); }
};

// Writes image as a baseline (or progressive) JPG with libjpeg-turbo. Returns false and sets error
// on failure (no partial file is left behind, and a file already at path stays as it was).
bool writeJpegFile(const QImage& image, const QString& path, const JpegOptions& options, QString* error);

// Whether every pixel of image is gray (R = G = B).
bool isGrayImage(const QImage& image);

#endif  // SCANTAILOR_CORE_JPEGWRITER_H_
