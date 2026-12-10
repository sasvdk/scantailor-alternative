// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPL v3 license that can be found in the LICENSE file.
// Auto oblique: Zvezdochiot; dev branch implements as requested (see ObliqueFinder.h).

#include "ObliqueFinder.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include <BWColor.h>
#include <Constants.h>
#include <BinaryImage.h>
#include <SkewFinder.h>
#include <imageproc/OrthogonalRotation.h>

namespace deskew {

using namespace imageproc;

BinaryImage buildSausageMask(const BinaryImage& image) {
  if (image.isNull()) {
    return BinaryImage();
  }
  const int w = image.width();
  const int h = image.height();
  BinaryImage result(w, h, WHITE);

  for (int y = 0; y < h; ++y) {
    int count = 0;
    int64_t sumX = 0;
    for (int x = 0; x < w; ++x) {
      if (image.getPixel(x, y) == BLACK) {
        ++count;
        sumX += x;
      }
    }
    if (count > 0) {
      const double center = static_cast<double>(sumX) / count;
      const int left = std::max(0, static_cast<int>(std::floor(center - count / 2.0)));
      const int len = std::min(count, w - left);
      if (len > 0) {
        result.fill(QRect(left, y, len, 1), BLACK);
      }
    }
  }
  return result;
}

std::optional<double> findObliqueDegrees(const BinaryImage& mask, SkewFinder& skewFinder, double maxObliqueDeg) {
  if (mask.isNull()) {
    return std::nullopt;
  }

  const BinaryImage sausage = buildSausageMask(mask);
  const BinaryImage rotated = orthogonalRotation(sausage, 90);

  const Skew s1 = skewFinder.findSkew(mask);
  const Skew s2 = skewFinder.findSkew(rotated);

  // Weight angles by confidence so low-confidence skew contributes less (PR #110, zvezdochiot).
  const double angleHor = s1.angle() * s1.confidence() / (s1.confidence() + 1.0);
  const double angleVert = s2.angle() * s2.confidence() / (s2.confidence() + 1.0);
  double oblique = angleVert - angleHor;
  oblique = std::max(-maxObliqueDeg, std::min(maxObliqueDeg, oblique));
  return oblique;
}

namespace {
struct InkPoint {
  int x;
  int y;
};

// Sharpness of the vertical projection after leaning the points by k
// (x + k * (y - yCenter)), binned to binWidth pixels: the sum of squared
// differences between neighbouring bins.
double projectionSharpness(const std::vector<InkPoint>& points,
                           const double k,
                           const int yCenter,
                           const int binWidth,
                           const int offset,
                           std::vector<int>& bins) {
  std::fill(bins.begin(), bins.end(), 0);
  const int last = static_cast<int>(bins.size()) - 1;
  for (const InkPoint& p : points) {
    const int b = static_cast<int>(std::floor((p.x + k * (p.y - yCenter)) / binWidth)) + offset;
    ++bins[std::clamp(b, 0, last)];
  }
  double sharpness = 0.0;
  for (int i = 0; i < last; ++i) {
    const double d = bins[i + 1] - bins[i];
    sharpness += d * d;
  }
  return sharpness;
}

struct LeanEstimate {
  bool enoughInk = false;
  bool found = false;  // leaning sharpens the edges noticeably
  double k = 0.0;
};

// The lean k (x + k * (y - yCenter) makes the columns upright) with the sharpest
// vertical projection, searched coarse to fine within +-maxLean.
LeanEstimate estimateLean(const std::vector<InkPoint>& points,
                          const int yCenter,
                          const int binWidth,
                          const int offset,
                          const double maxLean,
                          std::vector<int>& bins,
                          const size_t minPoints,
                          const double minGain) {
  LeanEstimate result;
  if (points.size() < minPoints) {
    return result;
  }
  result.enoughInk = true;
  double bestK = 0.0;
  double best = projectionSharpness(points, 0.0, yCenter, binWidth, offset, bins);
  const double upright = best;
  double step = maxLean / 40.0;
  double center = 0.0;
  for (int pass = 0; pass < 3; ++pass) {
    for (int i = -40; i <= 40; ++i) {
      const double k = center + i * step;
      if (std::abs(k) > maxLean) {
        continue;
      }
      const double s = projectionSharpness(points, k, yCenter, binWidth, offset, bins);
      if (s > best) {
        best = s;
        bestK = k;
      }
    }
    center = bestK;
    step /= 20.0;
  }
  result.k = bestK;
  result.found = best >= upright * minGain;
  if (!result.found) {
    result.k = 0.0;
  }
  return result;
}

// Oblique setting that makes columns of lean k upright: the oblique shear
// x - tan(o / 2) * y does that for tan(o / 2) = -k.
double obliqueForLean(const double k) {
  return 2.0 * std::atan(-k) * constants::RAD2DEG;
}
}  // namespace

std::optional<double> findObliqueFromColumnEdges(const BinaryImage& mask, const double maxObliqueDeg) {
  if (mask.isNull()) {
    return std::nullopt;
  }
  const int w = mask.width();
  const int h = mask.height();
  // About 2000 bins across the page.
  const int binWidth = std::max(1, (w + 1999) / 2000);
  // Only the column edges count: the first ink after, and the last ink before, a
  // white gap at least as wide as a narrow gutter.  Word spaces are narrower, and
  // pictures, rules and shading have no such gaps inside them, so their strokes
  // cannot pull the estimate.
  const int gap = std::max(8, static_cast<int>(0.012 * w));
  std::vector<InkPoint> points;
  const uint32_t* data = mask.data();
  const int wpl = mask.wordsPerLine();
  for (int y = 0; y < h; ++y) {
    const uint32_t* row = data + static_cast<size_t>(wpl) * y;
    int segmentStart = -1;
    int last = -1;
    auto closeSegment = [&] {
      if (segmentStart >= 0 && last - segmentStart >= 2) {  // ignore specks
        points.push_back({segmentStart, y});
        points.push_back({last, y});
      }
    };
    for (int i = 0; i < wpl; ++i) {
      const uint32_t word = row[i];
      if (word == 0) {
        continue;
      }
      for (int bit = 0; bit < 32; ++bit) {
        if (!(word & (0x80000000u >> bit))) {
          continue;
        }
        const int x = (i << 5) + bit;
        if (x >= w) {
          break;
        }
        if (last < 0 || x - last > gap) {
          closeSegment();
          segmentStart = x;
        }
        last = x;
      }
    }
    closeSegment();
  }
  // STA's oblique shears by tan(oblique / 2), so the largest oblique straightens a
  // lean of half that angle.
  const double maxLean = std::tan(0.5 * maxObliqueDeg * constants::DEG2RAD);
  const int offset = static_cast<int>(std::ceil(maxLean * h / binWidth)) + 2;
  std::vector<int> bins(static_cast<size_t>(w / binWidth + 2 * offset + 2));
  // Leave the page alone unless leaning the edges sharpens them by at least 8%.
  const LeanEstimate edges(estimateLean(points, h / 2, binWidth, offset, maxLean, bins, 200, 1.08));
  if (!edges.found) {
    return 0.0;
  }
  return -std::clamp(obliqueForLean(edges.k), -maxObliqueDeg, maxObliqueDeg);
}

}  // namespace deskew
