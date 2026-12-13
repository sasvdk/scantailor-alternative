// Frozen .69 algorithm (.68 plus the ink-evidence gate and dense-ink protection), test-only reference for
// pixel-equivalence checks.
#include <limits>
// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <opencv2/imgproc.hpp>
#include <stdexcept>
#include "filters/output/restoration/Restoration.h"

namespace edge_reference {
using restoration::Options;
using restoration::Result;
using restoration::CheckCancel;
namespace {
float clip(float x) {
  return std::clamp(x, 0.f, 1.f);
}
int evenRound(double x) {
  return static_cast<int>(std::nearbyint(x));
}
void check(const CheckCancel& c) {
  if (c)
    c();
}
cv::Mat bytes(const cv::Mat& x) {
  cv::Mat out;
  x.convertTo(out, CV_8U, 255);
  return out;
}
cv::Mat grayBytes(const cv::Mat& x) {
  cv::Mat out;
  cv::cvtColor(bytes(x), out, cv::COLOR_RGB2GRAY);
  return out;
}
float percentile(std::vector<float>& v, double percent) {
  if (v.empty())
    throw std::invalid_argument("Empty percentile population");
  const double pos = (v.size() - 1) * percent / 100.;
  const size_t lo = static_cast<size_t>(pos), hi = static_cast<size_t>(std::ceil(pos));
  std::nth_element(v.begin(), v.begin() + lo, v.end());
  const float a = v[lo];
  if (hi == lo)
    return a;
  // The interpolation neighbor is always lo+1. Find the minimum of the
  // already-partitioned tail rather than partitioning that entire tail again.
  const float b = *std::min_element(v.begin() + lo + 1, v.end());
  return static_cast<float>(a + (b - a) * (pos - lo));
}
cv::Mat stretch(const cv::Mat& x, float percent, const CheckCancel& cancel) {
  cv::Mat out = x;  // Float working image is owned by process(); channels are independent.
  bool neutral = true;
  for (int y = 0; y < x.rows && neutral; ++y) {
    const auto* p = x.ptr<cv::Vec3f>(y);
    for (int i = 0; i < x.cols; ++i)
      if (p[i][0] != p[i][1] || p[i][1] != p[i][2]) {
        neutral = false;
        break;
      }
  }
  for (int ch = 0; ch < (neutral ? 1 : 3); ++ch) {
    check(cancel);
    std::vector<float> v;
    v.reserve(x.total());
    for (int y = 0; y < x.rows; ++y) {
      const auto* p = x.ptr<cv::Vec3f>(y);
      for (int i = 0; i < x.cols; ++i)
        v.push_back(p[i][ch]);
    }
    float lo = percentile(v, percent), hi = percentile(v, 100. - percent);
    if (hi - lo <= 1.f / 255)
      continue;
    for (int y = 0; y < x.rows; ++y) {
      if (y % 128 == 0)
        check(cancel);
      auto* p = out.ptr<cv::Vec3f>(y);
      for (int i = 0; i < x.cols; ++i) {
        p[i][ch] = clip((p[i][ch] - lo) / (hi - lo));
        if (neutral)
          p[i][1] = p[i][2] = p[i][0];
      }
    }
  }
  return out;
}
cv::Mat grayscaleLevels(const cv::Mat& x, const Options& o, Result& result, const CheckCancel& cancel) {
  cv::Mat channel;
  cv::extractChannel(x, channel, 0);
  cv::Mat g = bytes(channel);
  std::array<size_t, 256> hist{};
  for (int y = 0; y < g.rows; ++y) {
    if (y % 128 == 0)
      check(cancel);
    const auto* row = g.ptr<uchar>(y);
    for (int i = 0; i < g.cols; ++i)
      ++hist[row[i]];
  }
  auto histPercentile = [](const std::array<size_t, 256>& counts, size_t total, double percent) {
    const double pos = (total - 1) * percent / 100.;
    size_t low = size_t(pos), high = size_t(std::ceil(pos)), sum = 0;
    int a = 0, b = 0;
    for (int i = 0; i < 256; ++i) {
      sum += counts[i];
      if (sum > low) {
        a = i;
        break;
      }
    }
    sum = 0;
    for (int i = 0; i < 256; ++i) {
      sum += counts[i];
      if (sum > high) {
        b = i;
        break;
      }
    }
    return float(a + (b - a) * (pos - low));
  };
  int start = int(histPercentile(hist, g.total(), 60)), mode = start;
  for (int i = start + 1; i < 256; ++i)
    if (hist[i] > hist[mode])
      mode = i;
  std::array<size_t, 256> band{};
  size_t bandSize = 0;
  for (int i = 0; i < 256; ++i)
    if (std::abs(float(i - mode)) <= o.tolerance) {
      band[i] = hist[i];
      bandSize += hist[i];
    }
  float lo = histPercentile(hist, g.total(), o.autoClipPercent);
  float white = bandSize ? histPercentile(band, bandSize, o.grayscalePaperPercentile) : float(mode);
  if (white - lo < 32 || bandSize < .1 * x.total()) {
    result.warnings.push_back("Uncertain grayscale paper estimate; ordinary auto levels used.");
    return stretch(x, o.autoClipPercent, cancel);
  }
  channel.release();
  g.release();
  cv::Mat out = x;
  for (int y = 0; y < x.rows; ++y) {
    if (y % 128 == 0)
      check(cancel);
    auto* p = out.ptr<cv::Vec3f>(y);
    for (int i = 0; i < x.cols; ++i)
      for (int c = 0; c < 3; ++c)
        p[i][c] = clip((p[i][c] - lo / 255) / ((white - lo) / 255));
  }
  return out;
}
// Sample small patches throughout the page, rejecting ink and achromatic
// holes on color scans. Pick a dense color cluster, then average its inliers.
// No single coordinate (including the action's 83,40) has special significance.
bool paperConsensus(const cv::Mat& rgb,
                    const cv::Mat& adjusted,
                    bool neutral,
                    cv::Vec3f& sample,
                    const CheckCancel& cancel) {
  struct Candidate {
    cv::Vec3f original, adjusted;
  };
  std::vector<Candidate> candidates;
  for (int gy = 0; gy < 40; ++gy) {
    check(cancel);
    for (int gx = 0; gx < 32; ++gx) {
      const int x = std::min(rgb.cols - 1, int((gx + .5) * rgb.cols / 32));
      const int y = std::min(rgb.rows - 1, int((gy + .5) * rgb.rows / 40));
      std::vector<float> channels[3], values[3];
      cv::Vec3f transformed;
      for (int yy = std::max(0, y - 2); yy <= std::min(rgb.rows - 1, y + 2); ++yy)
        for (int xx = std::max(0, x - 2); xx <= std::min(rgb.cols - 1, x + 2); ++xx) {
          const auto v = rgb.at<cv::Vec3b>(yy, xx);
          for (int c = 0; c < 3; ++c)
            channels[c].push_back(v[c]);
          for (int c = 0; c < 3; ++c)
            values[c].push_back(adjusted.at<cv::Vec3f>(yy, xx)[c]);
        }
      cv::Vec3f color;
      for (int c = 0; c < 3; ++c) {
        color[c] = percentile(channels[c], 50);
        transformed[c] = percentile(values[c], 50);
      }
      const float hi = std::max({color[0], color[1], color[2]}), lo = std::min({color[0], color[1], color[2]});
      if (neutral
              ? hi < 100
              : (hi < 110 || hi > 248 || hi - lo < 12 || hi - lo > 160 || color[0] < color[1] || color[1] < color[2]))
        continue;
      candidates.push_back({color, transformed});
    }
  }
  if (candidates.size() < 12)
    return false;
  auto distance = [](cv::Vec3f a, cv::Vec3f b) {
    auto d = a - b;
    return std::max({std::abs(d[0]), std::abs(d[1]), std::abs(d[2])});
  };
  size_t best = 0;
  int support = 0;
  for (size_t i = 0; i < candidates.size(); ++i) {
    if (i % 64 == 0)
      check(cancel);
    int count = 0;
    for (const auto& c : candidates)
      if (distance(c.original, candidates[i].original) <= 16)
        ++count;
    if (count > support) {
      best = i;
      support = count;
    }
  }
  if (support < 12 || support < int(candidates.size() / 10))
    return false;
  sample = {0, 0, 0};
  int count = 0;
  for (const auto& c : candidates)
    if (distance(c.original, candidates[best].original) <= 16) {
      sample += c.adjusted;
      ++count;
    }
  sample *= 1.f / count;
  return true;
}
cv::Mat nearColor(const cv::Mat& x, cv::Vec3f sample, float tolerance) {
  cv::Mat mask(x.size(), CV_8U);
  for (int y = 0; y < x.rows; ++y) {
    auto* p = x.ptr<cv::Vec3f>(y);
    auto* m = mask.ptr<uchar>(y);
    for (int i = 0; i < x.cols; ++i) {
      float d = std::max({std::abs(p[i][0] - sample[0]), std::abs(p[i][1] - sample[1]), std::abs(p[i][2] - sample[2])});
      m[i] = d <= tolerance ? 255 : 0;
    }
  }
  return mask;
}
void margins(const cv::Mat& rgb, const Options& o, Result& result, const CheckCancel& cancel) {
  cv::Mat g;
  cv::cvtColor(rgb, g, cv::COLOR_RGB2GRAY);
  const int w = g.cols, h = g.rows;
  const double scale = std::min(1., 1600. / std::max(w, h));
  cv::Mat small;
  cv::resize(g, small, {std::max(1, evenRound(w * scale)), std::max(1, evenRound(h * scale))}, 0, 0, cv::INTER_AREA);
  cv::Mat dark = (small < 176);
  dark /= 255;
  cv::Mat joined;
  cv::dilate(dark, joined, cv::getStructuringElement(cv::MORPH_RECT, {7, 3}));
  cv::Mat labels, stats, centers;
  int n = cv::connectedComponentsWithStats(joined, labels, stats, centers, 8);
  std::vector<int> mass(n, 0);
  for (int y = 0; y < small.rows; ++y)
    for (int i = 0; i < small.cols; ++i)
      mass[labels.at<int>(y, i)] += dark.at<uchar>(y, i);
  int left = small.cols, top = small.rows, right = 0, bottom = 0, count = 0;
  for (int i = 1; i < n; ++i) {
    int bw = stats.at<int>(i, cv::CC_STAT_WIDTH), bh = stats.at<int>(i, cv::CC_STAT_HEIGHT);
    if (mass[i] < std::max(20., small.total() * .00002) || std::max(bw, bh) < .006 * std::min(small.cols, small.rows))
      continue;
    int x = stats.at<int>(i, cv::CC_STAT_LEFT), y = stats.at<int>(i, cv::CC_STAT_TOP);
    left = std::min(left, x);
    top = std::min(top, y);
    right = std::max(right, x + bw);
    bottom = std::max(bottom, y + bh);
    ++count;
  }
  check(cancel);
  if (!count || (right - left) / scale < w * .45 || (bottom - top) / scale < h * .45) {
    result.warnings.push_back("Margins skipped: insufficient printed-content groups.");
    return;
  }
  int px = std::max(3, evenRound(w * o.marginPaddingFraction)),
      py = std::max(3, evenRound(h * o.marginPaddingFraction));
  int x0 = std::max(0, std::min(int(left / scale) - px, evenRound(w * o.marginBandFraction)));
  int y0 = std::max(0, std::min(int(top / scale) - py, evenRound(h * o.marginBandFraction)));
  int x1 = std::min(w, std::max(int(std::ceil(right / scale)) + px, w - evenRound(w * o.marginBandFraction)));
  int y1 = std::min(h, std::max(int(std::ceil(bottom / scale)) + py, h - evenRound(h * o.marginBandFraction)));
  cv::Mat region(g.size(), CV_8U, cv::Scalar(255));
  result.contentBox = {x0, y0, x1 - x0, y1 - y0};
  region(result.contentBox) = 0;
  if (!cv::countNonZero(region)) {
    result.warnings.push_back("Margins skipped: content reaches page edges.");
    return;
  }
  cv::Mat protectedMask = cv::Mat::zeros(g.size(), CV_8U);
  if (o.preserveMarginMarks) {
    cv::Mat bg, delta;
    cv::morphologyEx(g, bg, cv::MORPH_CLOSE, cv::getStructuringElement(cv::MORPH_ELLIPSE, {7, 7}));
    cv::subtract(bg, g, delta);
    cv::Mat marks = ((g < 176) | (delta > 24)) & region;
    n = cv::connectedComponentsWithStats(marks, labels, stats, centers, 8);
    std::vector<bool> keep(n, false);
    for (int i = 1; i < n; ++i)
      keep[i] = stats.at<int>(i, cv::CC_STAT_AREA) >= o.marginKeepArea;
    for (int y = 0; y < h; ++y)
      for (int i = 0; i < w; ++i)
        protectedMask.at<uchar>(y, i) = keep[labels.at<int>(y, i)] ? 255 : 0;
    cv::dilate(protectedMask, protectedMask, cv::getStructuringElement(cv::MORPH_ELLIPSE, {5, 5}));
  }
  result.marginMask = region & ~protectedMask;
  result.marginAccepted = true;
  if (o.diagnostics) {
    result.overlay = rgb.clone();
    for (int y = 0; y < h; ++y)
      for (int i = 0; i < w; ++i) {
        auto& p = result.overlay.at<cv::Vec3b>(y, i);
        if (result.marginMask.at<uchar>(y, i))
          for (int c = 0; c < 3; ++c)
            p[c] = cv::saturate_cast<uchar>(p[c] * .6 + cv::Vec3b(40, 220, 80)[c] * .4);
        if (protectedMask.at<uchar>(y, i))
          p = {60, 120, 255};
      }
    cv::rectangle(result.overlay, {x0, y0}, {x1 - 1, y1 - 1}, {255, 40, 40}, 3);
  }
}
// Project context changes the confidence of individual components, never an erase boundary.
void contextualMargins(const cv::Mat& adjusted,
                       const cv::Mat& original,
                       const Options& o,
                       Result& result,
                       const CheckCancel& cancel) {
  if (o.preserveMarginMarks)
    return;
  const bool strong = !o.contextContent.empty();
  const double mm = o.pixelsPerMm, ch = 20. * mm / (300. / constants::INCH2MM), pad = 2 * mm;
  const auto box = strong ? o.contextContent : result.contentBox;
  if (box.empty())
    return;
  const int w = adjusted.cols, h = adjusted.rows;
  cv::Mat g;
  cv::cvtColor(adjusted, g, cv::COLOR_RGB2GRAY);
  cv::Mat labels, stats, centres;
  const int n = cv::connectedComponentsWithStats(g < 245, labels, stats, centres, 8);
  if (n > 30000) {
    result.warnings.push_back("Context cleanup skipped: excessive uncertain components.");
    return;
  }
  std::vector<bool> outside(n, false), glyph(n, false), keep(n, false), erase(n, false);
  std::vector<double> red(n, 0), green(n, 0), blue(n, 0);
  std::vector<int> deepInk(n, 0), minLum(n, 255);
  std::vector<bool> largeTextRow(n, false);
  int inkHistogram[256] = {};
  int inkCount = 0;
  for (int y = 0; y < h; ++y) {
    if (y % 128 == 0)
      check(cancel);
    auto src = original.ptr<cv::Vec3b>(y);
    for (int x = 0; x < w; ++x) {
      int i = labels.at<int>(y, x);
      if (!i)
        continue;
      if (g.at<uchar>(y, x) < 140)
        ++deepInk[i];
      auto c = src[x];
      red[i] += c[0];
      green[i] += c[1];
      blue[i] += c[2];
      minLum[i] = std::min(minLum[i], cvRound(.299 * c[0] + .587 * c[1] + .114 * c[2]));
      if (box.contains(cv::Point(x, y)) && g.at<uchar>(y, x) < 100) {
        int lum = cvRound(.299 * c[0] + .587 * c[1] + .114 * c[2]);
        ++inkHistogram[lum];
        ++inkCount;
      }
    }
  }
  double inkReference = 80;
  int sum = 0;
  if (inkCount >= 100)
    for (int v = 0; v < 256; ++v) {
      sum += inkHistogram[v];
      if (sum >= inkCount / 2) {
        inkReference = v;
        break;
      }
    }
  for (int i = 1; i < n; ++i) {
    double area = std::max(1, stats.at<int>(i, cv::CC_STAT_AREA));
    red[i] /= area;
    green[i] /= area;
    blue[i] /= area;
  }
  // Protection needs ink evidence: a pixel near the page's ink level, or a dense dark core.
  std::vector<bool> inkLike(n, false);
  for (int i = 1; i < n; ++i)
    inkLike[i] = minLum[i] <= inkReference + 40 || deepInk[i] >= .3 * stats.at<int>(i, cv::CC_STAT_AREA);
  cv::Mat printMask = cv::Mat::zeros(g.size(), CV_8U);
  for (int i = 1; i < n; ++i) {
    auto row = stats.ptr<int>(i);
    int x = row[0], y = row[1], bw = row[2], bh = row[3], area = row[4];
    outside[i] = x + bw < box.x || x > box.br().x || y + bh < box.y || y > box.br().y;
    glyph[i] = bh >= .55 * ch && bh <= 1.8 * ch && bw >= .15 * ch && bw <= 1.6 * ch && area >= .06 * ch * ch;
  }
  // Solid, dark, stroke-thick ink counts as print in any orientation only when another
  // such component lines up with it (rotated margin titles); isolated blots do not.
  std::vector<bool> solid(n, false), denseInk(n, false);
  std::vector<int> solidIds;
  for (int i = 1; i < n; ++i) {
    if (!outside[i])
      continue;
    auto s = stats.ptr<int>(i);
    const int bw = s[2], bh = s[3], area = s[4];
    solid[i] = minLum[i] <= inkReference + 20 && deepInk[i] >= .5 * area && area >= .2 * ch * ch
               && std::min(bw, bh) >= .4 * ch && area >= .25 * bw * bh;
    if (solid[i])
      solidIds.push_back(i);
  }
  for (int i : solidIds) {
    auto a = stats.ptr<int>(i);
    const double ax = a[0] + a[2] / 2., ay = a[1] + a[3] / 2.;
    for (int j : solidIds) {
      if (j == i)
        continue;
      auto b = stats.ptr<int>(j);
      const double bx = b[0] + b[2] / 2., by = b[1] + b[3] / 2.;
      const double w = std::max(a[2], b[2]), h = std::max(a[3], b[3]);
      if ((std::abs(ax - bx) < .5 * w && std::abs(ay - by) < 3 * h)
          || (std::abs(ay - by) < .5 * h && std::abs(ax - bx) < 3 * w)) {
        denseInk[i] = true;
        break;
      }
    }
  }
  for (int i = 1; i < n; ++i) {
    if (i % 128 == 0)
      check(cancel);
    if (!outside[i])
      continue;
    auto row = stats.ptr<int>(i);
    int x = row[0], y = row[1], bw = row[2], bh = row[3], area = row[4], neighbours = 0;
    for (int j = 1; j < n; ++j) {
      if (!glyph[j] || !inkLike[j])
        continue;
      auto q = stats.ptr<int>(j);
      if (std::abs(q[1] + q[3] - y - bh) < .3 * ch && std::abs(q[0] + q[2] / 2. - x - bw / 2.) < 5 * ch)
        ++neighbours;
    }
    if (bh > 1.8 * ch && bh < 6 * ch && bw > .1 * bh && bw < 1.5 * bh && area > .12 * bw * bh) {
      int similar = 0;
      for (int j = 1; j < n; ++j) {
        auto q = stats.ptr<int>(j);
        double qh = q[3], qw = q[2];
        if (qh > .65 * bh && qh < 1.35 * bh && qw > .1 * qh && qw < 1.5 * qh && q[4] > .12 * qw * qh
            && std::abs(q[1] + qh - y - bh) < .25 * bh && std::abs(q[0] + qw / 2. - x - bw / 2.) < 4 * bh)
          ++similar;
      }
      largeTextRow[i] = similar >= 2 && inkLike[i];
    }
    bool sourceEdge = false;
    for (size_t edge = 0; edge < o.sourceBoundary.size(); ++edge) {
      auto a = o.sourceBoundary[edge], b = o.sourceBoundary[(edge + 1) % o.sourceBoundary.size()];
      auto ab = b - a;
      float length = ab.dot(ab);
      if (length < 1)
        continue;
      const cv::Point2f samples[] = {{float(x), float(y)},
                                     {float(x + bw), float(y)},
                                     {float(x), float(y + bh)},
                                     {float(x + bw), float(y + bh)},
                                     {float(x + bw / 2.), float(y + bh / 2.)}};
      for (auto point : samples) {
        float t = std::clamp((point - a).dot(ab) / length, 0.f, 1.f);
        if (cv::norm(point - (a + t * ab)) < 1.5 * mm)
          sourceEdge = true;
      }
    }
    bool strip
        = ((o.sourceBoundary.empty() ? y < 2 * mm : sourceEdge) && y + bh < box.y - pad && bh < 3 * mm && bw > ch)
          || (sourceEdge && (x + bw < box.x - pad || x > box.br().x + pad) && bw < 3 * mm && bh > ch);
    bool large = bw > 6 * ch || bh > 5 * ch;
    double luminance = .299 * red[i] + .587 * green[i] + .114 * blue[i];
    bool brown = red[i] > green[i] + 18 && green[i] > blue[i] + 12;
    bool weakBrown = brown && luminance > inkReference + 18;
    bool folio = bh >= .5 * ch && bh <= 2 * ch && bw >= .15 * ch && bw <= 5 * ch && area >= .06 * ch * ch
                 && x + bw >= box.x - 2 * mm && x <= box.br().x + 2 * mm
                 && (std::abs(y - box.y) < 8 * mm || std::abs(y - box.br().y) < 8 * mm) && neighbours <= 4
                 && inkLike[i];
    keep[i] = (large && !strip) || folio || neighbours >= 2 || largeTextRow[i] || denseInk[i];
    bool tiny = area <= .4 * ch * ch && bh <= .75 * ch;
    bool lateral = (x > box.br().x + 4 * mm || x + bw < box.x - 4 * mm) && bw < 4 * ch && bh < 4 * ch;
    bool stain = weakBrown && bw < 2 * ch && bh < 2 * ch && area < ch * ch;
    erase[i] = !keep[i] && (tiny || (strong && (strip || lateral || stain)));
  }
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      int i = labels.at<int>(y, x);
      if (i && (!outside[i] || keep[i]))
        printMask.at<uchar>(y, x) = 255;
    }
  cv::Mat distance;
  cv::distanceTransform(255 - printMask, distance, cv::DIST_L2, cv::DIST_MASK_PRECISE);
  // Protect the entire component when it is close to printing, not just its nearest pixels.
  std::vector<float> separation(n, std::numeric_limits<float>::max());
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      int i = labels.at<int>(y, x);
      if (i)
        separation[i] = std::min(separation[i], distance.at<float>(y, x));
    }
  for (int i = 1; i < n; ++i)
    if (separation[i] < mm)
      keep[i] = true;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      int i = labels.at<int>(y, x);
      if (i && keep[i])
        printMask.at<uchar>(y, x) = 255;
    }
  // Bright cores on warm paper corroborate neighbouring dark hole/shadow fragments.
  cv::Mat lum, local;
  cv::cvtColor(original, lum, cv::COLOR_RGB2GRAY);
  lum.convertTo(lum, CV_32F);
  cv::GaussianBlur(lum, local, {}, mm);
  cv::Mat warm;
  cv::GaussianBlur(original, warm, {}, 2 * mm);
  cv::Mat bright = cv::Mat::zeros(g.size(), CV_8U);
  for (int y = 0; y < h; ++y) {
    if (y % 128 == 0)
      check(cancel);
    auto src = original.ptr<cv::Vec3b>(y);
    for (int x = 0; x < w; ++x) {
      if (x >= box.x - pad && x < box.br().x + pad && y >= box.y - pad && y < box.br().y + pad)
        continue;
      auto p = src[x];
      auto paper = warm.at<cv::Vec3b>(y, x);
      if (paper[0] > paper[1] + 5 && paper[1] > paper[2] + 5 && std::min({p[0], p[1], p[2]}) > 175
          && lum.at<float>(y, x) - local.at<float>(y, x) > 16)
        bright.at<uchar>(y, x) = 255;
    }
  }
  cv::Mat nearHole;
  cv::dilate(bright, nearHole, cv::getStructuringElement(cv::MORPH_ELLIPSE, {2 * int(mm) + 1, 2 * int(mm) + 1}));
  cv::Mat mask = cv::Mat::zeros(g.size(), CV_8U);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      int i = labels.at<int>(y, x);
      if (i && outside[i] && !keep[i] && separation[i] >= mm && (erase[i] || (strong && nearHole.at<uchar>(y, x))))
        mask.at<uchar>(y, x) = 255;
    }
  // Weak paper-coloured contamination can form a connected haze rather than isolated specks.
  // Evaluate it near the transformed physical scan edge, with a separate print guard.
  cv::Mat hazeMask = cv::Mat::zeros(g.size(), CV_8U);
  if (strong && !o.sourceBoundary.empty()) {
    cv::Mat anchors = cv::Mat::zeros(g.size(), CV_8U);
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) {
        int i = labels.at<int>(y, x);
        bool printed = false;
        if (i && outside[i] && keep[i]) {
          auto st = stats.ptr<int>(i);
          double density = double(st[4]) / std::max(1, st[2] * st[3]);
          double lum = .299 * red[i] + .587 * green[i] + .114 * blue[i];
          bool paperLike = red[i] > green[i] + 18 && green[i] > blue[i] + 12 && lum > inkReference + 18;
          printed = largeTextRow[i] || deepInk[i] > .1 * st[4] || lum <= inkReference + 18
                    || (!paperLike && (density > .25 || glyph[i]));
        }
        if ((box.contains(cv::Point(x, y)) && g.at<uchar>(y, x) < 200) || printed)
          anchors.at<uchar>(y, x) = 255;
      }
    cv::Mat clearance;
    cv::distanceTransform(255 - anchors, clearance, cv::DIST_L2, cv::DIST_MASK_PRECISE);
    for (int y = 0; y < h; ++y) {
      if (y % 128 == 0)
        check(cancel);
      auto pixels = original.ptr<cv::Vec3b>(y);
      for (int x = 0; x < w; ++x) {
        if (box.contains(cv::Point(x, y)) || clearance.at<float>(y, x) < 1.5 * mm || g.at<uchar>(y, x) >= 245
            || g.at<uchar>(y, x) < 70)
          continue;
        auto p = pixels[x];
        double luminance = .299 * p[0] + .587 * p[1] + .114 * p[2];
        if (p[0] <= p[1] + 18 || p[1] <= p[2] + 12 || luminance <= inkReference + 18)
          continue;
        cv::Point2f point{float(x), float(y)};
        bool near = false;
        for (size_t e = 0; e < o.sourceBoundary.size(); ++e) {
          auto a = o.sourceBoundary[e], b = o.sourceBoundary[(e + 1) % o.sourceBoundary.size()];
          auto ab = b - a;
          float length = ab.dot(ab);
          if (length < 1)
            continue;
          float t = std::clamp((point - a).dot(ab) / length, 0.f, 1.f);
          if (cv::norm(point - (a + t * ab)) < 8 * mm) {
            near = true;
            break;
          }
        }
        if (near)
          hazeMask.at<uchar>(y, x) = 255;
      }
    }
  }
  cv::dilate(mask, mask, cv::getStructuringElement(cv::MORPH_ELLIPSE, {5, 5}));
  cv::Mat printGuard;
  cv::dilate(printMask, printGuard, cv::getStructuringElement(cv::MORPH_ELLIPSE, {7, 7}));
  mask &= ~printGuard;
  mask |= hazeMask;
  cv::Rect protect = box & cv::Rect(0, 0, w, h);
  if (!protect.empty())
    mask(protect) = 0;
  result.marginMask |= mask;
  result.marginAccepted = true;
}
void validate(const Options& o) {
  auto range = [](float v, float lo, float hi) { return std::isfinite(v) && v >= lo && v <= hi; };
  if (!range(o.hueLightness, 0, 1) || !range(o.autoClipPercent, 0, 9.99f) || !range(o.shadows, 0, 1)
      || !range(o.shadowWidth, 0, 1) || !range(o.shadowRadius, .001f, 300) || !range(o.midtoneContrast, 0, 1)
      || !range(o.colorCorrection, 0, 1) || !range(o.tonalClipPercent, 0, 9.99f) || !range(o.tolerance, 0, 255)
      || !range(o.blurRadius, 0, 10) || !range(o.blurFade, 0, 1) || !range(o.grayscalePaperPercentile, 0, 50)
      || !range(o.grayscaleContrast, 0, 1) || !range(o.marginBandFraction, 0, .2f)
      || !range(o.marginPaddingFraction, 0, .05f) || o.marginKeepArea < 1 || o.marginKeepArea > 500 || o.contract < 0
      || o.contract > 20 || !range(o.interiorTolerance, 0, 80) || !range(o.interiorDensityLimit, 0, .4f))
    throw std::invalid_argument("Invalid restoration options");
}
}  // namespace
Result process(const cv::Mat& rgb,
               const Options& o,
               CheckCancel cancel,
               std::function<void(const char*, double)> observeStage) {
  auto start = std::chrono::steady_clock::now();
  auto mark = [&](const char* name) {
    auto now = std::chrono::steady_clock::now();
    if (observeStage)
      observeStage(name, std::chrono::duration<double, std::milli>(now - start).count());
    start = now;
  };
  validate(o);
  if (rgb.empty() || rgb.type() != CV_8UC3)
    throw std::invalid_argument("Expected nonempty 8-bit RGB image");
  check(cancel);
  Result r;
  r.neutral = true;
  for (int y = 0; y < rgb.rows; ++y) {
    auto* p = rgb.ptr<cv::Vec3b>(y);
    for (int i = 0; i < rgb.cols; ++i)
      if (p[i][0] != p[i][1] || p[i][0] != p[i][2]) {
        r.neutral = false;
        break;
      }
    if (!r.neutral)
      break;
  }
  bool grayActive = o.grayscaleAuto && r.neutral;
  cv::Mat x;
  rgb.convertTo(x, CV_32F, 1. / 255);
  cv::Mat hls;
  cv::cvtColor(x, hls, cv::COLOR_RGB2HLS);
  for (int y = 0; y < x.rows; ++y) {
    if (y % 128 == 0)
      check(cancel);
    auto* p = x.ptr<cv::Vec3f>(y);
    auto* q = hls.ptr<cv::Vec3f>(y);
    for (int i = 0; i < x.cols; ++i) {
      float hue = q[i][0], weight = std::max(clip((hue - 315) / 30), clip((105 - hue) / 30));
      if (hue >= 345 || hue <= 75)
        weight = 1;
      const float maximum = std::max({p[i][0], p[i][1], p[i][2]});
      for (int c = 0; c < 3; ++c)
        p[i][c] += (maximum - p[i][c]) * weight * o.hueLightness;
    }
  }
  hls.release();
  cv::max(x, 0, x);
  cv::min(x, 1, x);
  mark("hue");
  x = grayActive ? grayscaleLevels(x, o, r, cancel) : stretch(x, o.autoClipPercent, cancel);
  mark("auto levels");
  cv::Mat lum, local;
  cv::cvtColor(x, lum, cv::COLOR_RGB2GRAY);
  cv::GaussianBlur(lum, local, {}, o.shadowRadius);
  float power = 1 + (grayActive ? o.grayscaleContrast : o.midtoneContrast);
  for (int y = 0; y < x.rows; ++y) {
    if (y % 128 == 0)
      check(cancel);
    auto* p = x.ptr<cv::Vec3f>(y);
    auto* l = local.ptr<float>(y);
    for (int i = 0; i < x.cols; ++i) {
      const float lift = o.shadows * clip(1 - l[i] / std::max(o.shadowWidth, 1e-6f));
      const bool same = grayActive || (p[i][0] == p[i][1] && p[i][1] == p[i][2]);
      const int channels = same ? 1 : 3;
      for (int c = 0; c < channels; ++c) {
        float v = p[i][c] + lift * (1 - p[i][c]);
        if (v == 0.f || v == 1.f) {
          p[i][c] = v;
          continue;
        }
        float hi = std::pow(v, power), lo = std::pow(1 - v, power);
        p[i][c] = hi / std::max(hi + lo, 1e-8f);
      }
      if (same)
        p[i][1] = p[i][2] = p[i][0];
    }
  }
  cv::cvtColor(x, lum, cv::COLOR_RGB2GRAY);
  for (int y = 0; y < x.rows; ++y) {
    auto* p = x.ptr<cv::Vec3f>(y);
    auto* l = lum.ptr<float>(y);
    for (int i = 0; i < x.cols; ++i)
      for (int c = 0; c < 3; ++c)
        p[i][c] = clip(l[i] + (p[i][c] - l[i]) * (1 + o.colorCorrection));
  }
  mark("shadows and contrast");
  lum.release();
  local.release();
  x = stretch(x, o.tonalClipPercent, cancel);
  mark("tonal levels");
  cv::Vec3f sample;
  const bool reliablePaper = paperConsensus(rgb, x, r.neutral, sample, cancel);
  r.paperMask = cv::Mat::zeros(x.size(), CV_8U);
  r.marginMask = r.paperMask.clone();
  r.interiorMask = r.paperMask.clone();
  cv::Mat adjusted = bytes(x);
  if (o.diagnostics)
    r.overlay = adjusted.clone();
  if (o.paperCleanup) {
    if (reliablePaper && (sample[0] + sample[1] + sample[2]) / 3 >= .5f) {
      r.paperMask = nearColor(x, sample, o.tolerance * (o.interiorCleanup ? 2.f : 1.f) / 255);
      if (o.contract)
        cv::erode(r.paperMask, r.paperMask,
                  cv::getStructuringElement(cv::MORPH_ELLIPSE, {2 * o.contract + 1, 2 * o.contract + 1}), {-1, -1}, 1,
                  cv::BORDER_CONSTANT, {255});
      check(cancel);
      mark("paper selection");
      // Similar selection expands the accepted paper range; the former
      // fixed-brightness interior mask could erase faint strokes.
    } else
      r.warnings.push_back("No reliable paper-color consensus: sample-based cleanup skipped.");
    mark("interior cleanup");
    check(cancel);
    if (o.marginCleanup && o.marginBandFraction > 0) {
      margins(adjusted, o, r, cancel);
      if (o.preserveMarginMarks)
        r.paperMask |= r.marginMask;
      else
        r.marginMask.setTo(0);  // Clear mode classifies final grayscale components instead of erasing bands.
    }
    mark("margin cleanup");
    x.setTo(cv::Scalar(1, 1, 1), r.paperMask);
  }

  adjusted.release();
  check(cancel);
  if (o.blurRadius > 0 && o.blurFade > 0) {
    cv::Mat blurred;
    cv::GaussianBlur(x, blurred, {}, o.blurRadius);
    x = x * (1 - o.blurFade) + blurred * o.blurFade;
  }
  mark("blur");
  cv::Mat hsv;
  cv::cvtColor(x, hsv, cv::COLOR_RGB2HSV);
  r.gray.create(x.size(), CV_8U);
  const float weights[] = {.4f, .6f, .4f, .6f, .2f, .8f, .4f};
  for (int y = 0; y < x.rows; ++y) {
    if (y % 128 == 0)
      check(cancel);
    auto* p = x.ptr<cv::Vec3f>(y);
    auto* h = hsv.ptr<cv::Vec3f>(y);
    auto* out = r.gray.ptr<uchar>(y);
    for (int i = 0; i < x.cols; ++i) {
      float hue = std::clamp(h[i][0], 0.f, 360.f);
      int k = std::min(5, int(hue / 60));
      double mix = weights[k] + double(weights[k + 1] - weights[k]) * (hue / 60 - k);
      float mn = std::min({p[i][0], p[i][1], p[i][2]}), mx = std::max({p[i][0], p[i][1], p[i][2]});
      out[i] = cv::saturate_cast<uchar>((mn + (mx - mn) * mix) * 255);
    }
  }
  mark("grayscale pixels");
  if (o.marginCleanup && o.marginBandFraction > 0 && !o.preserveMarginMarks) {
    cv::Mat finalRgb;
    cv::cvtColor(r.gray, finalRgb, cv::COLOR_GRAY2RGB);
    contextualMargins(finalRgb, rgb, o, r, cancel);
    r.gray.setTo(255, r.marginMask);
  }
  if (!o.diagnostics) {
    r.paperMask.release();
    r.interiorMask.release();
    r.marginMask.release();
  }
  mark("contextual margin cleanup");
  check(cancel);
  return r;
}
}  // namespace edge_reference
