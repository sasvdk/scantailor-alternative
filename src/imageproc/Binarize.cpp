// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "Binarize.h"

#include <QDebug>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <stdexcept>
#include <vector>

#include "BinaryImage.h"
#include "Grayscale.h"
#include "IntegralImage.h"

namespace imageproc {
namespace {
struct WindowStats {
  double mean;
  double deviation;
};

/** The window sizes split as the callers need them: pixels before and after the current one. */
struct WindowGeometry {
  WindowGeometry(const QSize windowSize, const int imageWidth, const int imageHeight)
      : width(imageWidth),
        height(imageHeight),
        windowWidth(windowSize.width()),
        lowerHalf(windowSize.height() >> 1),
        upperHalf(windowSize.height() - (windowSize.height() >> 1)),
        leftHalf(windowSize.width() >> 1),
        rightHalf(windowSize.width() - (windowSize.width() >> 1)) {}

  int width;
  int height;
  int windowWidth;
  int lowerHalf;
  int upperHalf;
  int leftHalf;
  int rightHalf;
};

/** The arithmetic is the same for every pixel; only the way the window sums are found differs. */
inline WindowStats computeWindowStats(const double windowSum, const double windowSqsum, const double rArea) {
  const double mean = windowSum * rArea;
  const double sqmean = windowSqsum * rArea;
  const double variance = sqmean - mean * mean;
  return {mean, std::sqrt(std::fabs(variance))};
}

/** Window at the image border: clamped to the image, so the area differs from pixel to pixel. */
template <typename Visitor>
void visitBorderPixels(const IntegralImage<uint32_t>& integralImage,
                       const IntegralImage<uint64_t>& integralSqimage,
                       const WindowGeometry& geometry,
                       const int top,
                       const int bottom,
                       const int xBegin,
                       const int xEnd,
                       Visitor& visitor) {
  for (int x = xBegin; x < xEnd; ++x) {
    const int left = std::max(0, x - geometry.leftHalf);
    const int right = std::min(geometry.width, x + geometry.rightHalf);  // exclusive
    const int area = (bottom - top) * (right - left);
    assert(area > 0);  // because windowSize > 0 and w > 0 and h > 0
    const QRect rect(left, top, right - left, bottom - top);
    const double windowSum = integralImage.sum(rect);
    const double windowSqsum = integralSqimage.sum(rect);
    visitor(x, computeWindowStats(windowSum, windowSqsum, 1.0 / area));
  }
}

/**
 * Window fully inside the image: the area is the same for the whole stretch and the four corners of
 * the integral images are plain offsets from two rows.
 */
template <typename Visitor>
void visitInteriorPixels(const IntegralImage<uint32_t>& integralImage,
                         const IntegralImage<uint64_t>& integralSqimage,
                         const WindowGeometry& geometry,
                         const int top,
                         const int bottom,
                         const int xBegin,
                         const int xEnd,
                         Visitor& visitor) {
  const double rArea = 1.0 / ((bottom - top) * geometry.windowWidth);
  const uint32_t* const sumTop = integralImage.row(top);
  const uint32_t* const sumBottom = integralImage.row(bottom);
  const uint64_t* const sqsumTop = integralSqimage.row(top);
  const uint64_t* const sqsumBottom = integralSqimage.row(bottom);
  for (int x = xBegin; x < xEnd; ++x) {
    const int left = x - geometry.leftHalf;
    const int right = x + geometry.rightHalf;
    // Same order and same wrap-around as IntegralImage::sum().
    uint32_t windowSum = sumBottom[right];
    windowSum -= sumTop[right];
    windowSum += sumTop[left];
    windowSum -= sumBottom[left];
    uint64_t windowSqsum = sqsumBottom[right];
    windowSqsum -= sqsumTop[right];
    windowSqsum += sqsumTop[left];
    windowSqsum -= sqsumBottom[left];
    visitor(x, computeWindowStats(windowSum, windowSqsum, rArea));
  }
}

/**
 * Calls visitor(x, stats) for every pixel of row y in increasing x, between visitor.beginRow(y) and
 * visitor.endRow(). Columns whose window lies inside the image form the interior of the row.
 */
template <typename Visitor>
void visitWindowRow(const IntegralImage<uint32_t>& integralImage,
                    const IntegralImage<uint64_t>& integralSqimage,
                    const WindowGeometry& geometry,
                    const int y,
                    Visitor& visitor) {
  const int top = std::max(0, y - geometry.lowerHalf);
  const int bottom = std::min(geometry.height, y + geometry.upperHalf);  // exclusive
  const int interiorBegin = geometry.leftHalf;
  const int interiorEnd = geometry.width - geometry.rightHalf + 1;

  visitor.beginRow(y);
  if (interiorBegin < interiorEnd) {
    visitBorderPixels(integralImage, integralSqimage, geometry, top, bottom, 0, interiorBegin, visitor);
    visitInteriorPixels(integralImage, integralSqimage, geometry, top, bottom, interiorBegin, interiorEnd, visitor);
    visitBorderPixels(integralImage, integralSqimage, geometry, top, bottom, interiorEnd, geometry.width, visitor);
  } else {
    visitBorderPixels(integralImage, integralSqimage, geometry, top, bottom, 0, geometry.width, visitor);
  }
  visitor.endRow();
}

/** Collects the bits of one row in a word and stores the word when it is full. */
class BitRowWriter {
 public:
  void beginRow(uint32_t* const bwLine) {
    m_bwLine = bwLine;
    m_word = 0;
  }

  void add(const int x, const bool black) {
    if (black) {
      m_word |= (uint32_t(1) << 31) >> (x & 31);
    }
    if ((x & 31) == 31) {
      m_bwLine[x >> 5] = m_word;
      m_word = 0;
    }
  }

  /** Stores the last, partly filled word; the unused bits stay white. */
  void endRow(const int width) {
    if (width & 31) {
      m_bwLine[width >> 5] = m_word;
    }
  }

 private:
  uint32_t* m_bwLine = nullptr;
  uint32_t m_word = 0;
};

class SauvolaRowVisitor {
 public:
  SauvolaRowVisitor(const QImage& gray, BinaryImage& bwImg, const double k, const double delta)
      : m_gray(gray.bits()),
        m_grayBpl(gray.bytesPerLine()),
        m_bw(bwImg.data()),
        m_bwWpl(bwImg.wordsPerLine()),
        m_width(gray.width()),
        m_k(k),
        m_fracD(delta / 128.0) {}

  void beginRow(const int y) {
    m_grayLine = m_gray + y * m_grayBpl;
    m_writer.beginRow(m_bw + y * m_bwWpl);
  }

  void operator()(const int x, const WindowStats& stats) {
    const double fracS = stats.deviation / 128.0;
    const double threshold = stats.mean * (1.0 - m_k * (1.0 - (fracS + m_fracD)));
    m_writer.add(x, int(m_grayLine[x]) < threshold);
  }

  void endRow() { m_writer.endRow(m_width); }

 private:
  const uint8_t* m_gray;
  int m_grayBpl;
  uint32_t* m_bw;
  int m_bwWpl;
  int m_width;
  double m_k;
  double m_fracD;
  const uint8_t* m_grayLine = nullptr;
  BitRowWriter m_writer;
};

/** First Wolf pass: the window mean and deviation of every pixel, and the largest deviation. */
class WolfStatsVisitor {
 public:
  WolfStatsVisitor(std::vector<float>& means, std::vector<float>& deviations, const int width)
      : m_means(means), m_deviations(deviations), m_width(width) {}

  void beginRow(const int y) { m_rowOffset = m_width * y; }

  void operator()(const int x, const WindowStats& stats) {
    m_maxDeviation = std::max(m_maxDeviation, stats.deviation);
    m_means[m_rowOffset + x] = (float) stats.mean;
    m_deviations[m_rowOffset + x] = (float) stats.deviation;
  }

  void endRow() {}

  double maxDeviation() const { return m_maxDeviation; }

 private:
  std::vector<float>& m_means;
  std::vector<float>& m_deviations;
  int m_width;
  int m_rowOffset = 0;
  double m_maxDeviation = 0;
};

struct WolfThresholdParams {
  uint32_t minGrayLevel;
  double maxDeviation;
  unsigned char lowerBound;
  unsigned char upperBound;
  double k;
  double fracD;
};

/** Second Wolf pass: one output row from the stored means and deviations. */
void writeWolfRow(const uint8_t* const grayLine,
                  const float* const meanLine,
                  const float* const deviationLine,
                  const int width,
                  const WolfThresholdParams& params,
                  uint32_t* const bwLine) {
  BitRowWriter writer;
  writer.beginRow(bwLine);
  for (int x = 0; x < width; ++x) {
    const float mean = meanLine[x];
    const float deviation = deviationLine[x];
    const double base = mean - params.minGrayLevel;
    const double fracSn = deviation / params.maxDeviation;
    const double threshold = base * (1.0 - params.k * (1.0 - (fracSn + params.fracD))) + params.minGrayLevel;
    const uint8_t gray = grayLine[x];
    writer.add(x, (gray < params.lowerBound) || ((gray <= params.upperBound) && (int(gray) < threshold)));
  }
  writer.endRow(width);
}
}  // namespace

BinaryImage binarizeOtsu(const QImage& src) {
  return BinaryImage(src, BinaryThreshold::otsuThreshold(src));
}

BinaryImage binarizeMokji(const QImage& src, const unsigned maxEdgeWidth, const unsigned minEdgeMagnitude) {
  const BinaryThreshold threshold(BinaryThreshold::mokjiThreshold(src, maxEdgeWidth, minEdgeMagnitude));
  return BinaryImage(src, threshold);
}

/*
 * sauvola = mean * (1.0 + k * (stderr / 128.0 - 1.0)), k = 0.34
 * modification by zvezdochiot:
 * sauvola = base * (1.0 - k * (1.0 - (frac_s + frac_d))), k = 0.30, delta = 0
 *      base = mean, frac_s = stderr / 128.0, frac_d = delta / 128.0
 */
BinaryImage binarizeSauvola(const QImage& src, const QSize windowSize, const double k, const double delta) {
  if (windowSize.isEmpty()) {
    throw std::invalid_argument("binarizeSauvola: invalid windowSize");
  }

  if (src.isNull()) {
    return BinaryImage();
  }

  const QImage gray(toGrayscale(src));
  if (gray.isNull()) {
    return BinaryImage();
  }
  const int w = gray.width();
  const int h = gray.height();

  IntegralImage<uint32_t> integralImage(w, h);
  IntegralImage<uint64_t> integralSqimage(w, h);

  const uint8_t* grayLine = gray.bits();
  const int grayBpl = gray.bytesPerLine();

  for (int y = 0; y < h; ++y) {
    integralImage.beginRow();
    integralSqimage.beginRow();
    for (int x = 0; x < w; ++x) {
      const uint32_t pixel = grayLine[x];
      integralImage.push(pixel);
      integralSqimage.push(pixel * pixel);
    }
    grayLine += grayBpl;
  }

  const WindowGeometry geometry(windowSize, w, h);

  BinaryImage bwImg(w, h);
  SauvolaRowVisitor visitor(gray, bwImg, k, delta);
  for (int y = 0; y < h; ++y) {
    visitWindowRow(integralImage, integralSqimage, geometry, y, visitor);
  }
  return bwImg;
}  // binarizeSauvola

/*
 * wolf = mean - k * (mean - min_v) * (1.0 - stderr / stdmax), k = 0.3
 * modification by zvezdochiot:
 * wolf = base * (1.0 - k * (1.0 - (frac_sn + frac_d))) + min_v, k = 0.3, delta = 0
 *      base = mean - min_v, frac_sn = stderr / stdmax, frac_d = delta / 128.0
 */
BinaryImage binarizeWolf(const QImage& src,
                         const QSize windowSize,
                         const unsigned char lowerBound,
                         const unsigned char upperBound,
                         const double k,
                         const double delta) {
  if (windowSize.isEmpty()) {
    throw std::invalid_argument("binarizeWolf: invalid windowSize");
  }

  if (src.isNull()) {
    return BinaryImage();
  }

  const QImage gray(toGrayscale(src));
  if (gray.isNull()) {
    return BinaryImage();
  }
  const int w = gray.width();
  const int h = gray.height();

  IntegralImage<uint32_t> integralImage(w, h);
  IntegralImage<uint64_t> integralSqimage(w, h);

  const uint8_t* grayLine = gray.bits();
  const int grayBpl = gray.bytesPerLine();

  uint32_t minGrayLevel = 255;

  for (int y = 0; y < h; ++y) {
    integralImage.beginRow();
    integralSqimage.beginRow();
    for (int x = 0; x < w; ++x) {
      const uint32_t pixel = grayLine[x];
      integralImage.push(pixel);
      integralSqimage.push(pixel * pixel);
      minGrayLevel = std::min(minGrayLevel, pixel);
    }
    grayLine += grayBpl;
  }

  const WindowGeometry geometry(windowSize, w, h);

  std::vector<float> means(w * h, 0);
  std::vector<float> deviations(w * h, 0);

  WolfStatsVisitor statsVisitor(means, deviations, w);
  for (int y = 0; y < h; ++y) {
    visitWindowRow(integralImage, integralSqimage, geometry, y, statsVisitor);
  }

  // TODO: integral images can be disposed at this point.

  BinaryImage bwImg(w, h);
  uint32_t* bwLine = bwImg.data();
  const int bwWpl = bwImg.wordsPerLine();

  const WolfThresholdParams params{minGrayLevel,          statsVisitor.maxDeviation(), lowerBound, upperBound, k,
                                   (double) delta / 128.0};
  grayLine = gray.bits();
  for (int y = 0; y < h; ++y) {
    writeWolfRow(grayLine, &means[y * w], &deviations[y * w], w, params, bwLine);
    grayLine += grayBpl;
    bwLine += bwWpl;
  }
  return bwImg;
}  // binarizeWolf

/*
 * fox= base * (1.0 - k * 0.5 * (1.0 - (frac_sn + frac_d))) +  min_v, k = 0.3, delta = 0
 *      base = mean - min_v, dI = origin - mean, frac_s = dI / (256 - dI), frac_sn = frac_s / max(frac_s), frac_d =
 * delta / 128.0
 */
BinaryImage binarizeFox(const QImage& src,
                        const QSize windowSize,
                        const unsigned char lowerBound,
                        const unsigned char upperBound,
                        const double k,
                        const double delta) {
  if (windowSize.isEmpty()) {
    throw std::invalid_argument("binarizeFox: invalid windowSize");
  }

  if (src.isNull()) {
    return BinaryImage();
  }

  const QImage gray(toGrayscale(src));
  if (gray.isNull()) {
    return BinaryImage();
  }
  const int w = gray.width();
  const int h = gray.height();

  IntegralImage<uint32_t> integralImage(w, h);

  const uint8_t* grayLine = gray.bits();
  const int grayBpl = gray.bytesPerLine();

  uint32_t minGrayLevel = 255;

  for (int y = 0; y < h; ++y) {
    integralImage.beginRow();
    for (int x = 0; x < w; ++x) {
      const uint32_t pixel = grayLine[x];
      integralImage.push(pixel);
      minGrayLevel = (pixel < minGrayLevel) ? pixel : minGrayLevel;
    }
    grayLine += grayBpl;
  }

  const int windowLowerHalf = windowSize.height() >> 1;
  const int windowUpperHalf = windowSize.height() - windowLowerHalf;
  const int windowLeftHalf = windowSize.width() >> 1;
  const int windowRightHalf = windowSize.width() - windowLeftHalf;

  double maxDeviation = 0.0;

  grayLine = gray.bits();
  for (int y = 0; y < h; ++y) {
    const int top = (y > windowLowerHalf) ? (y - windowLowerHalf) : 0;
    const int bottom = ((y + windowUpperHalf) < h) ? (y + windowUpperHalf) : h;
    for (int x = 0; x < w; ++x) {
      const int left = (x > windowLeftHalf) ? (x - windowLeftHalf) : 0;
      const int right = ((x + windowRightHalf) < w) ? (x + windowRightHalf) : w;
      const int area = (bottom - top) * (right - left);
      assert(area > 0);  // because windowSize > 0 and w > 0 and h > 0
      const QRect rect(left, top, right - left, bottom - top);
      const double windowSum = integralImage.sum(rect);

      const double rArea = 1.0 / area;
      const double mean = windowSum * rArea;
      const double di = (double) grayLine[x] - mean;
      const double deviation = di / (256.0 - di);

      maxDeviation = (deviation > maxDeviation) ? deviation : maxDeviation;
    }
    grayLine += grayBpl;
  }
  maxDeviation = (maxDeviation > 0.0) ? maxDeviation : 1.0;

  BinaryImage bwImg(w, h);
  uint32_t* bwLine = bwImg.data();
  const int bwWpl = bwImg.wordsPerLine();

  const double frac_d = (double) delta / 128.0;
  grayLine = gray.bits();
  for (int y = 0; y < h; ++y) {
    const int top = (y > windowLowerHalf) ? (y - windowLowerHalf) : 0;
    const int bottom = ((y + windowUpperHalf) < h) ? (y + windowUpperHalf) : h;
    for (int x = 0; x < w; ++x) {
      const int left = (x > windowLeftHalf) ? (x - windowLeftHalf) : 0;
      const int right = ((x + windowRightHalf) < w) ? (x + windowRightHalf) : w;
      const int area = (bottom - top) * (right - left);
      assert(area > 0);  // because windowSize > 0 and w > 0 and h > 0
      const QRect rect(left, top, right - left, bottom - top);
      const double windowSum = integralImage.sum(rect);

      const double rArea = 1.0 / area;
      const double mean = windowSum * rArea;
      const double di = (double) grayLine[x] - mean;
      const double deviation = di / (256.0 - di);

      const double base = mean - minGrayLevel;
      const double frac_sn = deviation / maxDeviation;

      const double threshold = base * (1.0 - k * 0.5 * (1.0 - (frac_sn + frac_d))) + minGrayLevel;

      const uint32_t msb = uint32_t(1) << 31;
      const uint32_t mask = msb >> (x & 31);
      if ((grayLine[x] < lowerBound) || ((grayLine[x] <= upperBound) && (int(grayLine[x]) < threshold))) {
        // black
        bwLine[x >> 5] |= mask;
      } else {
        // white
        bwLine[x >> 5] &= ~mask;
      }
    }
    grayLine += grayBpl;
    bwLine += bwWpl;
  }
  return bwImg;
}  // binarizeFox

/*
 * window = mean * (1 - k * md / kd), k = 1.0
 * where:
 * md = (mean + 1) / (meanFull + deviation + 1)
 * kd = 1 + kdm * kds
 * kdm = (2 * meanFull + 1) / (deviation + 1)
 * deviationD = deviationMax - deviationMin
 * kds = (deviation - deviationMin) / deviationD if deviationD > 0, 1 if other
 * modification by zvezdochiot:
 * md = (mean + 1 - delta) / (meanFull + deviation + 1), delta = 0
 */
BinaryImage binarizeWindow(const QImage& src,
                           const QSize windowSize,
                           const unsigned char lowerBound,
                           const unsigned char upperBound,
                           const double k,
                           const double delta) {
  if (windowSize.isEmpty()) {
    throw std::invalid_argument("binarizeWindow: invalid windowSize");
  }

  if (src.isNull()) {
    return BinaryImage();
  }

  const QImage gray(toGrayscale(src));
  if (gray.isNull()) {
    return BinaryImage();
  }
  const int w = gray.width();
  const int h = gray.height();

  IntegralImage<uint32_t> integralImage(w, h);
  IntegralImage<uint64_t> integralSqimage(w, h);

  const uint8_t* grayLine = gray.bits();
  const int grayBpl = gray.bytesPerLine();

  for (int y = 0; y < h; ++y) {
    integralImage.beginRow();
    integralSqimage.beginRow();
    for (int x = 0; x < w; ++x) {
      const uint32_t pixel = grayLine[x];
      integralImage.push(pixel);
      integralSqimage.push(pixel * pixel);
    }
    grayLine += grayBpl;
  }

  const int windowLowerHalf = windowSize.height() >> 1;
  const int windowUpperHalf = windowSize.height() - windowLowerHalf;
  const int windowLeftHalf = windowSize.width() >> 1;
  const int windowRightHalf = windowSize.width() - windowLeftHalf;

  const int areaFull = w * h;
  assert(areaFull > 0);
  const uint64_t meanFull = integralImage.sum(QRect(0, 0, w, h)) / areaFull;
  double deviationMax = 0.0;
  double deviationMin = 256.0;
  const double coefw = k * 3.0;  // translate from Wolf to Window coef.

  grayLine = gray.bits();
  for (int y = 0; y < h; ++y) {
    const int top = (y > windowLowerHalf) ? (y - windowLowerHalf) : 0;
    const int bottom = ((y + windowUpperHalf) < h) ? (y + windowUpperHalf) : h;
    for (int x = 0; x < w; ++x) {
      const int left = (x > windowLeftHalf) ? (x - windowLeftHalf) : 0;
      const int right = ((x + windowRightHalf) < w) ? (x + windowRightHalf) : w;
      const int area = (bottom - top) * (right - left);
      assert(area > 0);  // because windowSize > 0 and w > 0 and h > 0
      const QRect rect(left, top, right - left, bottom - top);
      const double windowSum = integralImage.sum(rect);
      const double windowSqsum = integralSqimage.sum(rect);

      const double rArea = 1.0 / area;
      const double mean = windowSum * rArea;
      const double sqmean = windowSqsum * rArea;

      const double variance = std::fabs(sqmean - mean * mean);
      const double deviation = std::sqrt(variance);

      deviationMax = (deviation > deviationMax) ? deviation : deviationMax;
      deviationMin = (deviation < deviationMin) ? deviation : deviationMin;
    }
    grayLine += grayBpl;
  }

  const double deviationD = deviationMax - deviationMin;

  BinaryImage bwImg(w, h);
  uint32_t* bwLine = bwImg.data();
  const int bwWpl = bwImg.wordsPerLine();

  const uint32_t msb = uint32_t(1) << 31;
  grayLine = gray.bits();
  for (int y = 0; y < h; ++y) {
    const int top = (y > windowLowerHalf) ? (y - windowLowerHalf) : 0;
    const int bottom = ((y + windowUpperHalf) < h) ? (y + windowUpperHalf) : h;
    for (int x = 0; x < w; ++x) {
      const int left = (x > windowLeftHalf) ? (x - windowLeftHalf) : 0;
      const int right = ((x + windowRightHalf) < w) ? (x + windowRightHalf) : w;
      const int area = (bottom - top) * (right - left);
      assert(area > 0);  // because windowSize > 0 and w > 0 and h > 0
      const QRect rect(left, top, right - left, bottom - top);
      const double windowSum = integralImage.sum(rect);
      const double windowSqsum = integralSqimage.sum(rect);

      const double rArea = 1.0 / area;
      const double mean = windowSum * rArea;
      const double sqmean = windowSqsum * rArea;

      const double variance = std::fabs(sqmean - mean * mean);
      const double deviation = std::sqrt(variance);

      const double md = (mean + 1.0 - delta) / (meanFull + deviation + 1.0);
      const double kdm = (meanFull + meanFull + 1.0) / (deviation + 1.0);
      const double kds = (deviationD > 0.0) ? ((deviation - deviationMin) / deviationD) : 1.0;
      const double kd = 1.0 + kdm * kds;

      const double threshold = mean * (1.0 - coefw * md / kd);

      const uint32_t mask = msb >> (x & 31);
      if ((grayLine[x] < lowerBound) || ((grayLine[x] <= upperBound) && (int(grayLine[x]) < threshold))) {
        // black
        bwLine[x >> 5] |= mask;
      } else {
        // white
        bwLine[x >> 5] &= ~mask;
      }
    }
    grayLine += grayBpl;
    bwLine += bwWpl;
  }
  return bwImg;
}  // binarizeWindow

/*
 * bradlay = mean * (1 - k) + delta, k = 0.34, delta = 0
 */
BinaryImage binarizeBradley(const QImage& src, const QSize windowSize, const double k, const double delta) {
  if (windowSize.isEmpty()) {
    throw std::invalid_argument("binarizeBradley: invalid windowSize");
  }

  if (src.isNull()) {
    return BinaryImage();
  }

  QImage gray(toGrayscale(src));
  if (gray.isNull()) {
    return BinaryImage();
  }
  const int w = gray.width();
  const int h = gray.height();

  IntegralImage<uint32_t> integralImage(w, h);

  uint8_t* grayLine = gray.bits();
  const int grayBpl = gray.bytesPerLine();

  for (int y = 0; y < h; ++y) {
    integralImage.beginRow();
    for (int x = 0; x < w; ++x) {
      const uint32_t pixel = grayLine[x];
      integralImage.push(pixel);
    }
    grayLine += grayBpl;
  }

  const int windowLowerHalf = windowSize.height() >> 1;
  const int windowUpperHalf = windowSize.height() - windowLowerHalf;
  const int windowLeftHalf = windowSize.width() >> 1;
  const int windowRightHalf = windowSize.width() - windowLeftHalf;

  BinaryImage bwImg(w, h);
  uint32_t* bwLine = bwImg.data();
  const int bwWpl = bwImg.wordsPerLine();

  grayLine = gray.bits();
  for (int y = 0; y < h; ++y) {
    const int top = std::max(0, y - windowLowerHalf);
    const int bottom = std::min(h, y + windowUpperHalf);  // exclusive
    for (int x = 0; x < w; ++x) {
      const int left = std::max(0, x - windowLeftHalf);
      const int right = std::min(w, x + windowRightHalf);  // exclusive
      const int area = (bottom - top) * (right - left);
      assert(area > 0);  // because windowSize > 0 and w > 0 and h > 0
      const QRect rect(left, top, right - left, bottom - top);
      const double windowSum = integralImage.sum(rect);

      const double rArea = 1.0 / area;
      const double mean = windowSum * rArea;
      const double threshold = (k < 1.0) ? (mean * (1.0 - k)) : 0;
      const uint32_t msb = uint32_t(1) << 31;
      const uint32_t mask = msb >> (x & 31);
      if (int(grayLine[x]) < (threshold + delta)) {
        // black
        bwLine[x >> 5] |= mask;
      } else {
        // white
        bwLine[x >> 5] &= ~mask;
      }
    }
    grayLine += grayBpl;
    bwLine += bwWpl;
  }
  return bwImg;
}  // binarizeBradley

/*
 * grad = mean * k + meanG * (1.0 - k), meanG = mean(I * G) / mean(G), G = |I - mean|, k = 0.75
 * modification by zvezdochiot:
 * mean = mean + delta, delta = 0
 */
BinaryImage binarizeGrad(const QImage& src,
                         const QSize windowSize,
                         const unsigned char lowerBound,
                         const unsigned char upperBound,
                         const double k,
                         const double delta) {
  if (windowSize.isEmpty()) {
    throw std::invalid_argument("binarizeGrad: invalid windowSize");
  }

  if (src.isNull()) {
    return BinaryImage();
  }

  QImage gray(toGrayscale(src));
  if (gray.isNull()) {
    return BinaryImage();
  }
  QImage gmean(toGrayscale(src));
  if (gmean.isNull()) {
    return BinaryImage();
  }
  const int w = gray.width();
  const int h = gray.height();

  const uint8_t* grayLine = gray.bits();
  const int grayBpl = gray.bytesPerLine();

  uint8_t* gmeanLine = gmean.bits();
  const int gmeanBpl = gmean.bytesPerLine();

  IntegralImage<uint32_t> integralImage(w, h);

  for (int y = 0; y < h; ++y) {
    integralImage.beginRow();
    for (int x = 0; x < w; ++x) {
      const uint32_t pixel = grayLine[x];
      integralImage.push(pixel);
    }
    grayLine += grayBpl;
  }

  const int windowLowerHalf = windowSize.height() >> 1;
  const int windowUpperHalf = windowSize.height() - windowLowerHalf;
  const int windowLeftHalf = windowSize.width() >> 1;
  const int windowRightHalf = windowSize.width() - windowLeftHalf;

  for (int y = 0; y < h; ++y) {
    const int top = std::max(0, y - windowLowerHalf);
    const int bottom = std::min(h, y + windowUpperHalf);  // exclusive
    for (int x = 0; x < w; ++x) {
      const int left = std::max(0, x - windowLeftHalf);
      const int right = std::min(w, x + windowRightHalf);  // exclusive
      const int area = (bottom - top) * (right - left);
      assert(area > 0);  // because windowSize > 0 and w > 0 and h > 0
      const QRect rect(left, top, right - left, bottom - top);
      const double windowSum = integralImage.sum(rect);

      const double rArea = 1.0 / area;
      const double mean = windowSum * rArea + 0.5 + delta;
      const int imean = (int) ((mean < 0.0) ? 0.0 : (mean < 255.0) ? mean : 255.0);
      gmeanLine[x] = imean;
    }
    gmeanLine += gmeanBpl;
  }

  double gvalue = 127.5;
  double sum_g = 0.0, sum_gi = 0.0;
  grayLine = gray.bits();
  gmeanLine = gmean.bits();
  for (int y = 0; y < h; y++) {
    double sum_gl = 0.0;
    double sum_gil = 0.0;
    for (int x = 0; x < w; x++) {
      double gi = grayLine[x];
      double g = gmeanLine[x];
      g -= gi;
      g = (g < 0.0) ? -g : g;
      gi *= g;
      sum_gl += g;
      sum_gil += gi;
    }
    sum_g += sum_gl;
    sum_gi += sum_gil;
    grayLine += grayBpl;
    gmeanLine += gmeanBpl;
  }
  gvalue = (sum_g > 0.0) ? (sum_gi / sum_g) : gvalue;

  double const meanGrad = gvalue * (1.0 - k);

  BinaryImage bwImg(w, h);
  uint32_t* bwLine = bwImg.data();
  const int bwWpl = bwImg.wordsPerLine();

  grayLine = gray.bits();
  gmeanLine = gmean.bits();
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const double origin = grayLine[x];
      const double mean = gmeanLine[x];
      const double threshold = meanGrad + mean * k;
      const uint32_t msb = uint32_t(1) << 31;
      const uint32_t mask = msb >> (x & 31);
      if ((grayLine[x] < lowerBound) || ((grayLine[x] <= upperBound) && (origin < threshold))) {
        // black
        bwLine[x >> 5] |= mask;
      } else {
        // white
        bwLine[x >> 5] &= ~mask;
      }
    }
    grayLine += grayBpl;
    gmeanLine += gmeanBpl;
    bwLine += bwWpl;
  }
  return bwImg;
}  // binarizeGrad

/*
 * edgediv == EdgeDiv image prefilter before the Otsu threshold
 */
BinaryImage binarizeEdgeDiv(const QImage& src,
                            const QSize windowSize,
                            const double kep,
                            const double kbd,
                            const double delta) {
  if (windowSize.isEmpty()) {
    throw std::invalid_argument("binarizeBlurDiv: invalid windowSize");
  }

  if (src.isNull()) {
    return BinaryImage();
  }

  QImage gray(toGrayscale(src));
  if (gray.isNull()) {
    return BinaryImage();
  }
  const int w = gray.width();
  const int h = gray.height();

  IntegralImage<uint32_t> integralImage(w, h);

  uint8_t* grayLine = gray.bits();
  const int grayBpl = gray.bytesPerLine();

  for (int y = 0; y < h; ++y) {
    integralImage.beginRow();
    for (int x = 0; x < w; ++x) {
      const uint32_t pixel = grayLine[x];
      integralImage.push(pixel);
    }
    grayLine += grayBpl;
  }

  const int windowLowerHalf = windowSize.height() >> 1;
  const int windowUpperHalf = windowSize.height() - windowLowerHalf;
  const int windowLeftHalf = windowSize.width() >> 1;
  const int windowRightHalf = windowSize.width() - windowLeftHalf;

  grayLine = gray.bits();
  for (int y = 0; y < h; ++y) {
    const int top = std::max(0, y - windowLowerHalf);
    const int bottom = std::min(h, y + windowUpperHalf);  // exclusive
    for (int x = 0; x < w; ++x) {
      const int left = std::max(0, x - windowLeftHalf);
      const int right = std::min(w, x + windowRightHalf);  // exclusive
      const int area = (bottom - top) * (right - left);
      assert(area > 0);  // because windowSize > 0 and w > 0 and h > 0
      const QRect rect(left, top, right - left, bottom - top);
      const double windowSum = integralImage.sum(rect);

      const double rArea = 1.0 / area;
      const double mean = windowSum * rArea;
      const double origin = grayLine[x];
      double retval = origin;
      if (kep > 0.0) {
        // EdgePlus
        // edge = I / blur (shift = -0.5) {0.0 .. >1.0}, mean value = 0.5
        const double edge = (retval + 1) / (mean + 1) - 0.5;
        // edgeplus = I * edge, mean value = 0.5 * mean(I)
        const double edgeplus = origin * edge;
        // return k * edgeplus + (1 - k) * I
        retval = kep * edgeplus + (1.0 - kep) * origin;
      }
      if (kbd > 0.0) {
        // BlurDiv
        // edge = blur / I (shift = -0.5) {0.0 .. >1.0}, mean value = 0.5
        const double edgeinv = (mean + 1) / (retval + 1) - 0.5;
        // edgenorm = edge * k + max * (1 - k), mean value = {0.5 .. 1.0} * mean(I)
        const double edgenorm = kbd * edgeinv + (1.0 - kbd);
        // return I / edgenorm
        retval = (edgenorm > 0.0) ? (origin / edgenorm) : origin;
      }
      // trim value {0..255}
      retval = (retval < 0.0) ? 0.0 : (retval < 255.0) ? retval : 255.0;
      grayLine[x] = (int) retval;
    }
    grayLine += grayBpl;
  }
  return BinaryImage(gray, (BinaryThreshold::otsuThreshold(gray) + delta));
}  // binarizeBlurDiv

BinaryImage peakThreshold(const QImage& image) {
  return BinaryImage(image, BinaryThreshold::peakThreshold(image));
}
}  // namespace imageproc
