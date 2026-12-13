// SPDX-License-Identifier: GPL-3.0-or-later
#include <QApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <iostream>
#include <opencv2/imgproc.hpp>
#include "ImageLoader.h"
#include "filters/output/restoration/Restoration.h"
namespace edge_reference {
restoration::Result process(const cv::Mat&,
                            const restoration::Options&,
                            restoration::CheckCancel,
                            std::function<void(const char*, double)>);
}
static void compare(const cv::Mat& pixels, restoration::Options options, const char* name) {
  auto before = edge_reference::process(pixels, options, {}, {});
  auto after = restoration::process(pixels, options);
  if (cv::norm(before.gray, after.gray, cv::NORM_INF) != 0
      || cv::norm(before.marginMask, after.marginMask, cv::NORM_INF) != 0)
    throw std::runtime_error(std::string("Cleanup pixel mismatch: ") + name);
}
// Behaviour of the ink-evidence gate and dense-ink protection (cleanup revision 8).
// One synthetic page: a text block inside the trusted box, and marks outside it
// whose fate is read from the margin mask (255 = erased by edge cleanup).
static void behaviour() {
  const float ppm = 300.f / 25.4f;
  const int mm = 12;
  const cv::Scalar paper(214, 190, 160), ink(32, 28, 24), lightMark(138, 134, 128);
  cv::Mat page(900, 640, CV_8UC3, paper);
  for (int y = 140; y <= 690; y += 30)
    for (int x = 110; x <= 520; x += 18)
      cv::rectangle(page, {x, y, 12, 20}, ink, cv::FILLED);
  struct Mark {
    const char* name;
    cv::Rect area;
    bool erased;
  };
  std::vector<Mark> marks;
  auto add = [&](const char* name, cv::Rect r, cv::Scalar colour, bool erased) {
    cv::rectangle(page, r, colour, cv::FILLED);
    marks.push_back({name, r, erased});
  };
  const int below = 720;  // box bottom
  add("dark folio digit 1", {300, below + 6 * mm, 12, 20}, ink, false);
  add("dark folio digit 2", {316, below + 6 * mm, 12, 20}, ink, false);
  add("light grey pair, left", {420, below + 5 * mm - 12, 12, 12}, lightMark, true);
  add("light grey pair, right", {436, below + 5 * mm - 12, 12, 12}, lightMark, true);
  add("ink-coloured pair, left", {200, below + 5 * mm - 12, 12, 12}, ink, false);
  add("ink-coloured pair, right", {216, below + 5 * mm - 12, 12, 12}, ink, false);
  add("hairline rule fragment", {180, below + 3 * mm, 150, 2}, ink, false);
  add("light speck chained to a light mark", {452, below + 5 * mm - 20, 6, 6}, lightMark, true);
  // Rotated margin title near the scan edge: solid, stroke-thick letters stacked vertically.
  for (int k = 0; k < 4; ++k)
    add("rotated title letter", {14, 300 + k * 44, 34, 34}, ink, false);
  add("isolated dark blot in the side margin", {20, 640, 22, 22}, ink, true);
  cv::line(page, {20, 520}, {40, 580}, ink, 2);
  marks.push_back({"short thin dark scratch in the side margin", {19, 519, 23, 63}, true});
  restoration::Options o;
  o.preserveMarginMarks = false;
  o.pixelsPerMm = ppm;
  o.contextContent = {100, 120, 440, below - 120};
  o.sourceBoundary = {{0, 0}, {640, 0}, {640, 900}, {0, 900}};
  const auto result = restoration::process(page, o);
  const bool verbose = qEnvironmentVariableIsSet("STA_EDGE_BEHAVIOUR_VERBOSE");
  for (const auto& m : marks) {
    // Judge only the mark's own pixels, not the paper inside its bounding box.
    cv::Mat own;
    cv::inRange(page(m.area), paper, paper, own);
    cv::bitwise_not(own, own);
    const double erased = cv::mean(result.marginMask(m.area), own)[0] / 255.;
    const bool isErased = erased >= .5;
    if (verbose)
      std::cout << m.name << ": erased fraction " << erased << " gray " << cv::mean(result.gray(m.area))[0]
                << std::endl;
    if (isErased != m.erased)
      throw std::runtime_error(std::string("Edge cleanup behaviour: ") + m.name
                               + (m.erased ? " was kept" : " was erased"));
  }
}
int main(int argc, char** argv) {
  QApplication app(argc, argv);
  try {
    behaviour();
    for (float ppm : {6.f, 300.f / 25.4f, 600.f / 25.4f})
      for (int x : {0, 35, 250, 255, 256, 510}) {
        cv::Mat scan(700, 640, CV_8UC3, cv::Scalar(210, 185, 155));
        for (int y = 100; y < 580; y += 25)
          cv::line(scan, {90, y}, {540, y}, {35, 30, 25}, 2);
        cv::rectangle(scan, {x, 30, 18, 30}, {45, 45, 45}, cv::FILLED);
        cv::rectangle(scan, {x + 3, 35, 10, 17}, {255, 255, 255}, cv::FILLED);
        cv::rectangle(scan, {35, 320, 18, 30}, {45, 45, 45}, cv::FILLED);
        cv::rectangle(scan, {39, 327, 10, 17}, {255, 255, 255}, cv::FILLED);
        restoration::Options o;
        o.preserveMarginMarks = false;
        o.contextContent = {70, 90, 490, 500};
        o.sourceBoundary = {{0, 0}, {640, 0}, {640, 700}, {0, 700}};
        o.pixelsPerMm = ppm;
        compare(scan, o, "holes, tile seams and DPI");
        o.contextContent = {};
        compare(scan, o, "untrusted context fallback");
      }
    for (int i = 1; i < argc; ++i) {
      auto input = ImageLoader::load(QString::fromLocal8Bit(argv[i])).convertToFormat(QImage::Format_RGB888);
      if (input.isNull())
        throw std::runtime_error("Cannot load real page");
      cv::Mat view(input.height(), input.width(), CV_8UC3, input.bits(), input.bytesPerLine());
      restoration::Options o;
      o.preserveMarginMarks = false;
      o.contextContent = {input.width() / 10, input.height() / 12, input.width() * 8 / 10, input.height() * 10 / 12};
      o.sourceBoundary = {
          {0, 0}, {float(input.width()), 0}, {float(input.width()), float(input.height())}, {0, float(input.height())}};
      compare(view, o, argv[i]);
      std::cout << "MATCH " << argv[i] << std::endl;
    }
    std::cout << "Reference-equivalent edge pixels and masks passed (36 synthetic cases, revision-8 behaviour cases, "
                 "plus real inputs)."
              << std::endl;
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << std::endl;
    return 1;
  }
}
