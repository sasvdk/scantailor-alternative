#include <QMenu>
#include <QScrollArea>
#include <QSettings>
#include <QToolButton>
#include "Grayscale.h"
#include "PaperTexture.h"
#include "PerformanceDiagnostics.h"
#include "filters/output/render/FillEditingCache.h"
#include "filters/output/render/GrayscaleTonePreview.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include <tiffio.h>
#include <QAbstractButton>
#include <QApplication>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QDomDocument>
#include <QElapsedTimer>
#include <QFile>
#include <QFontDatabase>
#include <QGraphicsItem>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPathStroker>
#include <QRadioButton>
#include <QShortcut>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <array>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <opencv2/imgproc.hpp>
#include <random>
#include <stdexcept>
#include "BasicSplineVisualizer.h"
#include "ColorSchemeManager.h"
#include "DarkColorScheme.h"
#include "Dpm.h"
#include "FillZoneMerge.h"
#include "FilterData.h"
#include "FilterUiInterface.h"
#include "GrayImage.h"
#include "ImageInfo.h"
#include "ImageLoader.h"
#include "IncompleteThumbnail.h"
#include "NullTaskStatus.h"
#include "OutputFileNameGenerator.h"
#include "PageSelectionProvider.h"
#include "PageSequence.h"
#include "ProjectPages.h"
#include "ProjectReader.h"
#include "ProjectWriter.h"
#include "TextureFill.h"
#include "ThumbnailCollector.h"
#include "ThumbnailPixmapCache.h"
#include "TiffFileOpen.h"
#include "TiffReader.h"
#include "TiffWriter.h"
#include "Zone.h"
#include "ZoneOutline.h"
#include "ZoneSet.h"
#include "filters/output/ApplyColorsDialog.h"
#include "filters/output/CacheDrivenTask.h"
#include "filters/output/FillZoneComparator.h"
#include "filters/output/FillZonePropFactory.h"
#include "filters/output/Filter.h"
#include "filters/output/OptionsWidget.h"
#include "filters/output/Settings.h"
#include "filters/output/Task.h"
#include "filters/output/editing/FillZoneEditor.h"
#include "filters/output/editing/FillZoneEditorTestAccess.h"
#include "filters/output/editing/ImageView.h"
#include "filters/output/editing/TabbedImageView.h"
#include "filters/output/editing/TextureSourceInteractionTestAccess.h"
#include "filters/output/render/OutputGenerator.h"
#include "filters/output/restoration/QuiltKernels.h"
#ifdef Q_OS_WIN
#include <windows.h>
#endif
#include "LegacyTextureSamplingChecks.h"
static void require(bool value, const char* why) {
  if (!value)
    throw std::runtime_error(why);
}
static QPolygonF polygon(double x, double y, double w, double h) {
  return {QPointF(x, y), QPointF(x + w, y), QPointF(x + w, y + h), QPointF(x, y + h)};
}
static QImage fixture() {
  QImage image(420, 540, QImage::Format_RGB32);
  std::mt19937 random(5);
  for (int y = 0; y < image.height(); ++y)
    for (int x = 0; x < image.width(); ++x) {
      int v = int(random() % 15) - 7;
      image.setPixel(x, y, qRgb(220 + v, 190 + v, 148 + v));
    }
  image.setDotsPerMeterX(11811);
  image.setDotsPerMeterY(11811);
  QPainter p(&image);
  p.setPen(QColor(20, 15, 10));
  p.drawText(150, 120, "Printed text must survive");
  p.drawText(150, 160, "Select blank paper as the source");
  p.setPen(Qt::NoPen);
  p.setBrush(Qt::white);
  p.drawRect(310, 340, 70, 140);
  return image;
}
// --- Quilt kernels against the straightforward versions they replaced -----------------------------------

namespace quilt_reference {
// The patch blend as it was: alpha for every pixel, at<> access.
void blendPatch(cv::Mat& quilt,
                int x,
                int y,
                int w,
                int h,
                const cv::Mat& sample,
                int sx,
                int sy,
                int patch,
                int overlap,
                int flip,
                const std::vector<int>& left,
                const std::vector<int>& top) {
  auto patchAt = [&](int u, int v) {
    return sample.at<cv::Vec4b>(sy + ((flip & 2) ? patch - 1 - v : v), sx + ((flip & 1) ? patch - 1 - u : u));
  };
  for (int v = 0; v < h; ++v)
    for (int u = 0; u < w; ++u) {
      float alpha = 1.f;
      if (x && u < overlap)
        alpha = std::min(alpha, std::clamp((u - left[v] + 2.f) / 4.f, 0.f, 1.f));
      if (y && v < overlap)
        alpha = std::min(alpha, std::clamp((v - top[u] + 2.f) / 4.f, 0.f, 1.f));
      auto& dst = quilt.at<cv::Vec4b>(y + v, x + u);
      const auto src = patchAt(u, v);
      for (int c = 0; c < 3; ++c)
        dst[c] = cv::saturate_cast<uchar>(dst[c] * (1 - alpha) + src[c] * alpha);
      dst[3] = 255;
    }
}

// The tone correction as it was: every quilt pixel.
void applyTone(cv::Mat& quilt, const cv::Mat& correction) {
  for (int y = 0; y < quilt.rows; ++y)
    for (int x = 0; x < quilt.cols; ++x) {
      float gx = float(x) * correction.cols / quilt.cols, gy = float(y) * correction.rows / quilt.rows;
      int ix = std::min(int(gx), correction.cols - 1), iy = std::min(int(gy), correction.rows - 1),
          jx = std::min(ix + 1, correction.cols - 1), jy = std::min(iy + 1, correction.rows - 1);
      float fx = gx - ix, fy = gy - iy;
      auto delta = (correction.at<cv::Vec3f>(iy, ix) * (1 - fx) + correction.at<cv::Vec3f>(iy, jx) * fx) * (1 - fy)
                   + (correction.at<cv::Vec3f>(jy, ix) * (1 - fx) + correction.at<cv::Vec3f>(jy, jx) * fx) * fy;
      auto& pixel = quilt.at<cv::Vec4b>(y, x);
      for (int c = 0; c < 3; ++c)
        pixel[c] = cv::saturate_cast<uchar>(pixel[c] + delta[c]);
    }
}

// The composite as it was.
void composite(QImage& canvas,
               const QRect& bounds,
               const cv::Mat& covered,
               const cv::Mat& distance,
               const cv::Mat& quilt,
               int feather) {
  for (int y = 0; y < bounds.height(); ++y) {
    auto* row = reinterpret_cast<QRgb*>(canvas.scanLine(y + bounds.y()));
    for (int x = 0; x < bounds.width(); ++x) {
      const float d = distance.at<float>(y, x);
      const bool inside = covered.at<uchar>(y, x) != 0;
      if (!inside && (!feather || d >= feather))
        continue;
      const auto v = quilt.at<cv::Vec4b>(y, x);
      const QRgb old = row[x + bounds.x()];
      float a = 1.f;
      if (!inside) {
        float t = std::clamp(1.f - d / feather, 0.f, 1.f);
        a = t * t * (3.f - 2.f * t);
      }
      row[x + bounds.x()] = qRgb(qRound(qRed(old) * (1 - a) + v[2] * a), qRound(qGreen(old) * (1 - a) + v[1] * a),
                                 qRound(qBlue(old) * (1 - a) + v[0] * a));
    }
  }
}
}  // namespace quilt_reference

static cv::Mat randomPixels(int rows, int cols, std::mt19937& random) {
  cv::Mat pixels(rows, cols, CV_8UC4);
  for (int y = 0; y < rows; ++y)
    for (int x = 0; x < cols; ++x)
      pixels.at<cv::Vec4b>(y, x) = cv::Vec4b(random() % 256, random() % 256, random() % 256, 255);
  return pixels;
}

static bool sameBytes(const cv::Mat& a, const cv::Mat& b) {
  return a.size() == b.size() && a.type() == b.type() && cv::norm(a, b, cv::NORM_INF) == 0;
}

// Places patches over a whole quilt in raster order, like the synthesis does, with the seam cuts and
// the patch choices drawn from the seed, once with the old blend and once with the new one.
static void checkQuiltBlend(int seed, int patch, int quiltWidth, int quiltHeight) {
  std::mt19937 random(seed);
  const int overlap = std::max(2, patch / 4);
  const int step = patch - overlap;
  const cv::Mat sample = randomPixels(patch * 2 + 5, patch * 2 + 3, random);
  cv::Mat expected(quiltHeight, quiltWidth, CV_8UC4, cv::Scalar(255, 255, 255, 255)), actual = expected.clone();
  for (int y = 0; y < quiltHeight; y += step)
    for (int x = 0; x < quiltWidth; x += step) {
      const int h = std::min(patch, quiltHeight - y), w = std::min(patch, quiltWidth - x);
      const int sx = int(random() % unsigned(sample.cols - patch + 1)),
                sy = int(random() % unsigned(sample.rows - patch + 1));
      const int flip = int(random() % 4);
      std::vector<int> left(h, -1), top(w, -1);
      for (int& cut : left)
        cut = int(random() % unsigned(overlap + 3)) - 1;
      for (int& cut : top)
        cut = int(random() % unsigned(overlap + 3)) - 1;
      quilt_reference::blendPatch(expected, x, y, w, h, sample, sx, sy, patch, overlap, flip, left, top);
      output::blendQuiltPatch(actual, x, y, w, h, sample, sx, sy, patch, overlap, flip, left, top);
    }
  require(sameBytes(expected, actual), "quilt patch blend differs from the per-pixel blend");
}

static cv::Mat zoneMask(const QSize& size, int shape) {
  QImage mask(size, QImage::Format_Grayscale8);
  mask.fill(0);
  QPainter painter(&mask);
  painter.setBrush(Qt::white);
  painter.setPen(Qt::NoPen);
  const QRectF all(0, 0, size.width(), size.height());
  if (shape == 0) {
    // A frame: the whole page except an inner rectangle.
    QPainterPath path;
    path.addRect(all);
    path.addRect(all.adjusted(size.width() / 6., size.height() / 6., -size.width() / 6., -size.height() / 6.));
    painter.drawPath(path);
  } else if (shape == 1) {
    painter.drawPolygon(QPolygonF({QPointF(0, 0), QPointF(size.width() / 3., 0), QPointF(0, size.height() / 3.)}));
  } else {
    painter.drawRect(QRectF(size.width() / 2., size.height() / 2., 5, 5));
  }
  painter.end();
  cv::Mat view(mask.height(), mask.width(), CV_8UC1, mask.bits(), mask.bytesPerLine());
  return view.clone();
}

// The tone correction and the composite on frame, corner and small zones, with and without a feather band.
static void
checkQuiltToneAndComposite(int seed, int width, int height, int shape, int feather, int fieldCols, int fieldRows) {
  std::mt19937 random(seed);
  const cv::Mat covered = zoneMask(QSize(width, height), shape);
  cv::Mat inverse, distance;
  cv::bitwise_not(covered, inverse);
  cv::distanceTransform(inverse, distance, cv::DIST_L2, 5);
  cv::Mat correction(fieldRows, fieldCols, CV_32FC3);
  for (int y = 0; y < fieldRows; ++y)
    for (int x = 0; x < fieldCols; ++x)
      correction.at<cv::Vec3f>(y, x) = cv::Vec3f(float(random() % 19300) / 100 - 96, float(random() % 19300) / 100 - 96,
                                                 float(random() % 19300) / 100 - 96);
  const cv::Mat quilt = randomPixels(height, width, random);
  const QRect bounds(7, 3, width, height);
  QImage page(width + 20, height + 11, QImage::Format_RGB32);
  for (int y = 0; y < page.height(); ++y)
    for (int x = 0; x < page.width(); ++x)
      page.setPixel(x, y, qRgb(int(random() % 256), int(random() % 256), int(random() % 256)));
  QImage expected = page.copy();
  QImage actual = page.copy();
  // The page canvas often shares its pixels with the image it came from; the row threads must not detach it.
  const QImage sharer = actual;
  cv::Mat expectedQuilt = quilt.clone(), actualQuilt = quilt.clone();
  quilt_reference::applyTone(expectedQuilt, correction);
  quilt_reference::composite(expected, bounds, covered, distance, expectedQuilt, feather);
  output::applyQuiltTone(actualQuilt, correction, covered, distance, feather, {});
  output::compositeQuilt(actual, bounds, covered, distance, actualQuilt, feather, {});
  require(expected == actual, "quilt tone correction and composite differ from the whole-quilt versions");
}

static void checkQuiltKernels() {
  for (int seed = 1; seed <= 4; ++seed)
    for (const int patch : {8, 13, 16, 64})
      for (const QSize size : {QSize(1, 1), QSize(3, 90), QSize(90, 3), QSize(31, 33), QSize(65, 64), QSize(200, 170)})
        checkQuiltBlend(seed, patch, size.width(), size.height());
  for (int seed = 1; seed <= 3; ++seed)
    for (const int shape : {0, 1, 2})
      for (const int feather : {0, 1, 6, 25})
        for (const QSize size : {QSize(1, 1), QSize(40, 37), QSize(257, 130)})
          for (const QSize field : {QSize(1, 1), QSize(7, 5), QSize(33, 20)})
            checkQuiltToneAndComposite(seed, size.width(), size.height(), shape, feather, field.width(),
                                       field.height());
  // Cancellation is checked between row blocks and reaches the caller.
  std::mt19937 random(1);
  cv::Mat quilt = randomPixels(300, 10, random);
  const cv::Mat covered = zoneMask(QSize(10, 300), 0);
  cv::Mat inverse, distance;
  cv::bitwise_not(covered, inverse);
  cv::distanceTransform(inverse, distance, cv::DIST_L2, 5);
  bool cancelled = false;
  try {
    output::applyQuiltTone(quilt, cv::Mat(2, 2, CV_32FC3, cv::Scalar::all(1)), covered, distance, 3,
                           [] { throw std::runtime_error("cancelled"); });
  } catch (const std::runtime_error&) {
    cancelled = true;
  }
  require(cancelled, "quilt tone correction ignores cancellation");
}

namespace output {
using EditorAccess = FillZoneEditor::TestAccess;

class TextureFillChecks {
  static void waitPreview(FillZoneEditor& editor) {
    QElapsedTimer timer;
    timer.start();
    while (EditorAccess::previewCompleted(editor) != EditorAccess::previewRevision(editor) && timer.elapsed() < 15000) {
      QApplication::processEvents();
      QThread::msleep(1);
    }
    require(EditorAccess::previewCompleted(editor) == EditorAccess::previewRevision(editor),
            "Asynchronous preview did not finish");
  }

  // Saving a zone makes the page be processed, and a new editor is built for it. The zone drawn just before
  // must still be undone by Backspace there (the record lives in the settings, not in the editor).
  static void checkUndoAfterRebuild(QApplication& app,
                                    const QPointF& dragFrom,
                                    const QPointF& dragTo,
                                    const QImage& input,
                                    const QTransform& toImage,
                                    const PageId& page,
                                    const std::shared_ptr<Settings>& settings) {
    const QTransform toOriginal = toImage.inverted();
    auto buildEditor = [&](const PageId& id) {
      auto editor = std::make_unique<FillZoneEditor>(
          input, ImageViewBase::createDownscaledImage(input), [=](QPointF p) { return toImage.map(p); },
          [=](QPointF p) { return toOriginal.map(p); }, id, settings);
      editor->resize(680, 820);
      editor->show();
      app.processEvents();
      waitPreview(*editor);
      return editor;
    };
    auto zoneCount
        = [](FillZoneEditor& editor) { return int(std::distance(editor.zones().begin(), editor.zones().end())); };
    auto savedCount = [&] {
      const auto saved = settings->fillZonesForPage(page);
      return int(std::distance(saved.begin(), saved.end()));
    };
    auto pressBackspace = [](FillZoneEditor& editor) {
      // A fresh event counts as accepted, and the dispatchers skip those; Qt delivers keys as ignored.
      QKeyEvent press(QEvent::KeyPress, Qt::Key_Backspace, Qt::NoModifier);
      press.ignore();
      QApplication::sendEvent(editor.viewport(), &press);
    };
    // As the user does it: Shift-drag a rectangle in an editor that shows what is saved.
    auto drawZone = [&] {
      auto drawer = buildEditor(page);
      const QPointF from = drawer->imageToWidget().map(dragFrom);
      const QPointF to = drawer->imageToWidget().map(dragTo);
      const auto modifiers = Qt::ShiftModifier;
      QMouseEvent hover(QEvent::MouseMove, from, from, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
      QApplication::sendEvent(drawer->viewport(), &hover);
      QMouseEvent press(QEvent::MouseButtonPress, from, from, Qt::LeftButton, Qt::LeftButton, modifiers);
      QApplication::sendEvent(drawer->viewport(), &press);
      QMouseEvent move(QEvent::MouseMove, to, to, Qt::NoButton, Qt::LeftButton, modifiers);
      QApplication::sendEvent(drawer->viewport(), &move);
      QMouseEvent release(QEvent::MouseButtonRelease, to, to, Qt::LeftButton, Qt::NoButton, modifiers);
      QApplication::sendEvent(drawer->viewport(), &release);
    };
    const int before = savedCount();
    const ZoneSet original = settings->fillZonesForPage(page);
    drawZone();
    require(savedCount() == before + 1, "Rebuild check: the drawn zone was not saved");
    {
      auto rebuilt = buildEditor(page);
      require(zoneCount(*rebuilt) == before + 1, "Rebuild check: the rebuilt editor lost the zone");
      pressBackspace(*rebuilt);
      require(zoneCount(*rebuilt) == before && savedCount() == before,
              "Backspace did not remove the zone just drawn after the editor was rebuilt");
      pressBackspace(*rebuilt);
      require(zoneCount(*rebuilt) == before, "A second Backspace after a rebuild removed an older zone");
    }
    drawZone();
    require(savedCount() == before + 1, "Rebuild check: the second zone was not saved");
    {
      // Another page: nothing to undo, and the saved zones of this page stay.
      auto otherPage = buildEditor(PageId(ImageId("other-page-for-undo.png")));
      pressBackspace(*otherPage);
      require(savedCount() == before + 1, "Backspace on another page removed a zone");
    }
    {
      // Same page, but the zones changed meanwhile: the drawn zone is no longer there to match.
      const auto saved = settings->fillZonesForPage(page);
      ZoneSet moved;
      for (const auto& zone : saved)
        moved.add(Zone(SerializableSpline(zone.spline().toPolygon().translated(7, 7)), zone.properties()));
      settings->setFillZones(page, moved);
      auto changed = buildEditor(page);
      pressBackspace(*changed);
      require(zoneCount(*changed) == before + 1 && savedCount() == before + 1,
              "Backspace removed a zone that is not the one just drawn");
      settings->setFillZones(page, original);
    }
    // Any other user action ends the chance to undo the zone.
    drawZone();
    {
      auto rebuilt = buildEditor(page);
      // The number key of an empty preset slot: a user action that changes nothing.
      settings->setNamedFill(4, Settings::NamedFill());
      for (auto* shortcut : rebuilt->findChildren<QShortcut*>())
        if (shortcut->key() == QKeySequence(Qt::Key_5))
          emit shortcut->activated();
      pressBackspace(*rebuilt);
      require(zoneCount(*rebuilt) == before + 1, "Backspace removed the zone after another action in a rebuilt editor");
    }
    settings->setFillZones(page, original);
    settings->clearRecentFillZone();
  }

 public:
  static void run(QApplication& app, const QString& artifacts) {
    checkQuiltKernels();
    {
      auto image = fixture();
      QPainter paint(&image);
      paint.fillRect(QRect(200, 290, 4, 4), QColor(120, 90, 65));
      paint.end();
      auto settings = std::make_shared<Settings>();
      PageId page(ImageId("isolated-spot.png"));
      Params params;
      auto color = params.colorParams();
      color.setColorMode(PAPER_GRAYSCALE);
      params.setColorParams(color);
      settings->setParams(page, params);
      FillZoneEditor editor(
          image, ImageViewBase::createDownscaledImage(image), [](QPointF p) { return p; }, [](QPointF p) { return p; },
          page, settings);
      editor.resize(680, 820);
      editor.show();
      app.processEvents();
      auto click = [&](QPointF p) {
        auto pos = editor.imageToWidget().map(p);
        QMouseEvent press(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier);
        QApplication::sendEvent(editor.viewport(), &press);
        QMouseEvent release(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::ControlModifier);
        QApplication::sendEvent(editor.viewport(), &release);
      };
      click(QPointF(202, 292));
      require(std::distance(editor.zones().begin(), editor.zones().end()) == 1,
              "Ctrl-click did not create exactly one spot zone");
      require(editor.zones().begin()->spline()->toPolygon().containsPoint(QPointF(202, 292), Qt::WindingFill),
              "Ctrl-click zone missed mark");
      click(QPointF(40, 200));
      require(std::distance(editor.zones().begin(), editor.zones().end()) == 1,
              "Ctrl-click on blank paper created a polygon/zone");
    }

    if (qEnvironmentVariableIsSet("STA_SAMPLING_PROBE")) {
      QJsonArray rows;
      for (const auto& path : qEnvironmentVariable("STA_SAMPLING_PROBE").split(';', Qt::SkipEmptyParts)) {
        const auto image = ImageLoader::load(path);
        require(!image.isNull(), "Cannot load sampling benchmark input");
        QPainterPath outer, inner;
        outer.addRect(QRectF(image.rect()));
        inner.addRect(QRectF(image.width() * .1, image.height() * .08, image.width() * .8, image.height() * .84));
        auto target = outer.subtracted(inner).toFillPolygon();
        QJsonObject row{{"input", path}, {"width", image.width()}, {"height", image.height()}};
        QElapsedTimer timer;
        try {
          timer.start();
          auto donor = legacyMarginTextureSource(image, target, {}, image.dotsPerMeterX() / 1000.);
          row["old_ms"] = timer.nsecsElapsed() / 1e6;
          row["old_donor_pixels"] = donor.boundingRect().width() * donor.boundingRect().height();
        } catch (const std::exception& e) {
          row["old_error"] = QString::fromUtf8(e.what());
        }
        try {
          timer.start();
          auto donors = findMarginTextureSources(image, target);
          row["new_ms"] = timer.nsecsElapsed() / 1e6;
          double area = 0;
          QImage overlay = image.scaled(1000, 1400, Qt::KeepAspectRatio, Qt::SmoothTransformation);
          QTransform map;
          map.scale(double(overlay.width()) / image.width(), double(overlay.height()) / image.height());
          {
            QPainter p(&overlay);
            p.setPen(QPen(Qt::cyan, 2));
            p.setBrush(Qt::NoBrush);
            for (auto d : donors) {
              auto r = d.boundingRect();
              area += r.width() * r.height();
              p.drawPolygon(map.map(d));
            }
          }
          row["new_donor_pixels"] = area;
          row["regions"] = int(donors.size());
          if (!artifacts.isEmpty()) {
            QDir().mkpath(artifacts);
            overlay.save(artifacts + "/donors-" + QString::number(rows.size()) + ".png");
          }
        } catch (const std::exception& e) {
          row["new_error"] = QString::fromUtf8(e.what());
        }
        rows.append(row);
      }
      QFile report(qEnvironmentVariable("STA_SAMPLING_REPORT"));
      require(report.open(QIODevice::WriteOnly), "Cannot save sampling benchmark");
      report.write(QJsonDocument(rows).toJson());
      return;
    }

    {
      QImage first(420, 540, QImage::Format_RGB32);
      first.fill(Qt::red);
      QImage second(first.size(), first.format());
      second.fill(Qt::blue);
      ImageView view(first, ImageViewBase::createDownscaledImage(first));
      view.resize(600, 700);
      view.show();
      app.processEvents();
      view.setZoomLevel(1.75);
      view.setWidgetFocalPoint(view.getWidgetFocalPoint() + QPointF(13, -17));
      app.processEvents();
      const auto transform = view.imageToWidget();
      const auto focal = view.getWidgetFocalPoint();
      const auto zoom = view.zoomLevel();
      // Allow the old HQ worker to complete without delivering its queued GUI
      // result, then replace the source while that result can still be pending.
      QThread::msleep(40);
      require(view.replaceImage(second, ImageViewBase::createDownscaledImage(second)),
              "Same-size image replacement failed");
      require(view.imageToWidget() == transform && view.getWidgetFocalPoint() == focal && view.zoomLevel() == zoom,
              "Replacing preview reset zoom, pan or geometry");
      const auto sample = view.sampleImageAtWidgetRect(QRect(view.viewport()->rect().center(), QSize(3, 3)));
      require(!sample.isNull() && sample.pixelColor(0, 0) == QColor(Qt::blue),
              "Source sampling retained old preview pixels");
      require(!view.replaceImage(first.scaled(300, 400), first.scaled(60, 80)),
              "Image replacement accepted changed geometry");
      require(!view.replaceImage(QImage(), QImage()), "Image replacement accepted an empty source");
      require(view.imageToWidget() == transform && view.zoomLevel() == zoom,
              "Rejected image replacement changed the view");
      // Observe first and subsequent paints: neither the old HQ pixmap nor an
      // old in-flight result may cover the new blue preview with red pixels.
      QElapsedTimer timer;
      timer.start();
      do {
        app.processEvents();
        const auto shown = view.viewport()->grab().toImage();
        require(shown.pixelColor(shown.rect().center()) == QColor(Qt::blue),
                "Stale HQ pixels replaced the new preview");
        QThread::msleep(2);
      } while (timer.elapsed() < 350);
    }
    {
      NullTaskStatus status;
      QImage base = imageproc::toGrayscale(fixture().scaled(530, 390));
      ZoneSet zones;
      PropertySet props;
      props.locateOrCreate<FillColorProperty>()->setColor(Qt::white);
      QPainterPath outer, inner;
      outer.addRect(QRectF(2.3, 3.7, 521.2, 380.6));
      inner.addRect(QRectF(25.5, 26.7, 470.8, 328.3));
      auto frame = outer.subtracted(inner).toFillPolygon();
      zones.add(Zone(SerializableSpline(frame), props));
      std::mt19937 random(55);
      for (int i = 0; i < 16; ++i) {
        QPolygonF poly;
        for (int j = 0; j < 5; ++j)
          poly << QPointF(int(random() % 560) - 15 + .3, int(random() % 420) - 15 + .7);
        zones.add(Zone(SerializableSpline(poly), props));
      }
      auto legacy = [&](const QImage& image) {
        auto canvas = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        for (const auto& zone : zones) {
          QPainter p(&canvas);
          p.setRenderHint(QPainter::Antialiasing);
          p.setPen(Qt::NoPen);
          p.setBrush(zone.properties().locateOrDefault<FillColorProperty>()->color());
          p.drawPolygon(zone.spline().toPolygon(), Qt::WindingFill);
        }
        return imageproc::toGrayscale(canvas);
      };
      auto reference = legacy(base);
      auto result = OutputGenerator::applySolidFillZones(base, zones, QTransform(), status);
      require(result == reference, "Grayscale tile fills changed antialiasing, overlap or hole pixels");
      if (qEnvironmentVariableIsSet("STA_FILL55_REPORT")) {
        base = base.scaled(4200, 5400);
        zones = ZoneSet();
        QPainterPath outside, inside;
        outside.addRect(QRectF(0.2, 0.3, 4198, 5398));
        inside.addRect(QRectF(180.5, 200.7, 3840, 5000));
        zones.add(Zone(SerializableSpline(outside.subtracted(inside).toFillPolygon()), props));
        QElapsedTimer t;
        t.start();
        reference = legacy(base);
        double oldMs = t.nsecsElapsed() / 1e6;
        t.restart();
        result = OutputGenerator::applySolidFillZones(base, zones, QTransform(), status);
        double newMs = t.nsecsElapsed() / 1e6;
        require(reference == result, "Large margin frame fill differs");
        QJsonObject report{{"frame_legacy_ms", oldMs}, {"frame_tiles_ms", newMs}, {"pixels_equal", true}};
        zones = ZoneSet();
        zones.add(Zone(SerializableSpline(polygon(40.3, 80.7, 60.2, 90.1)), props));
        t.restart();
        reference = legacy(base);
        report["small_legacy_ms"] = t.nsecsElapsed() / 1e6;
        t.restart();
        result = OutputGenerator::applySolidFillZones(base, zones, QTransform(), status);
        report["small_tiles_ms"] = t.nsecsElapsed() / 1e6;
        require(reference == result, "Small fill differs");
        QFile file(qEnvironmentVariable("STA_FILL55_REPORT"));
        require(file.open(QIODevice::WriteOnly), "Cannot write fill benchmark");
        file.write(QJsonDocument(report).toJson());
      }
    }

    {
      QTemporaryDir dir;
      ThumbnailPixmapCache thumbnails(dir.path(), QSize(128, 128), 10, 10);
      ImageId id(dir.filePath("not-exported.tif"));
      QImage thumb(128, 100, QImage::Format_RGB32);
      thumb.fill(Qt::red);
      thumbnails.publishEditingThumbnail(id, thumb);
      QPixmap pix;
      require(thumbnails.loadNow(id, pix) == ThumbnailPixmapCache::LOADED && pix.toImage().pixelColor(1, 1) == Qt::red,
              "Memory thumbnail not immediately available");
      require(QDir(dir.path()).entryList({"*.png"}, QDir::Files).empty(), "Editing thumbnail wrote PNG synchronously");
      thumb.fill(Qt::blue);
      thumbnails.publishEditingThumbnail(id, thumb);
      require(thumbnails.loadNow(id, pix) == ThumbnailPixmapCache::LOADED && pix.toImage().pixelColor(1, 1) == Qt::blue,
              "Latest thumbnail did not replace previous");
      QElapsedTimer timer;
      timer.start();
      while (QDir(dir.path()).entryList({"*.png"}, QDir::Files).empty() && timer.elapsed() < 4000) {
        app.processEvents();
        QThread::msleep(2);
      }
      auto pngs = QDir(dir.path()).entryList({"*.png"}, QDir::Files);
      require(pngs.size() == 1 && QImage(dir.filePath(pngs.first())).pixelColor(1, 1) == Qt::blue,
              "Deferred PNG did not contain latest edit");
      thumb.fill(Qt::red);
      thumbnails.publishEditingThumbnail(id, thumb);
      thumb.fill(Qt::blue);
      thumbnails.recreateThumbnail(id, thumb);
      timer.restart();
      while (timer.elapsed() < 900) {
        app.processEvents();
        QThread::msleep(2);
      }
      require(QImage(dir.filePath(pngs.first())).pixelColor(1, 1) == Qt::blue,
              "Deferred edit overwrote newer export thumbnail");
    }
    {
      auto settings = std::make_shared<Settings>();
      PageId page(ImageId("incremental-preview.png"));
      Params params;
      auto color = params.colorParams();
      color.setColorMode(COLOR_GRAYSCALE);
      params.setColorParams(color);
      settings->setParams(page, params);
      auto image = fixture();
      {
        QPainter p(&image);
        p.fillRect(QRect(0, 510, 35, 30), Qt::white);
      }
      FillZoneEditor editor(
          image, ImageViewBase::createDownscaledImage(image), [](QPointF p) { return p; }, [](QPointF p) { return p; },
          page, settings);
      auto add = [&](QPolygonF target) {
        PropertySet props;
        auto prop = props.locateOrCreate<FillColorProperty>();
        prop->setTextureSource(polygon(20, 30, 50, 60));
        prop->setTextureFeatherMM(.5);
        auto spline = std::make_shared<EditableSpline>(SerializableSpline(target));
        editor.zones().addZone(spline, props);
        return spline;
      };
      auto first = add(polygon(160, 220, 30, 35));
      auto second = add(polygon(300, 240, 30, 35));
      EditorAccess::rebuildTexturePreview(editor);
      waitPreview(editor);
      auto reference = [&] {
        auto result = image.copy();
        for (const auto& zone : editor.zones()) {
          auto prop = zone.properties()->locateOrDefault<FillColorProperty>();
          applyTextureFill(result, image, zone.spline()->toPolygon(), prop->textureSource(), prop->textureSeed(), {},
                           prop->textureFeatherMM());
        }
        return result.convertToFormat(QImage::Format_RGB32);
      };
      auto check = [&] {
        waitPreview(editor);
        require(EditorAccess::texturePreview(editor) == reference(), "Incremental preview differs from full replay");
      };
      editor.zones().propertiesFor(first)->locateOrCreate<FillColorProperty>()->regenerateTexture();
      EditorAccess::rebuildTexturePreview(editor);
      check();
      require(EditorAccess::lastPreviewArea(editor).width() * EditorAccess::lastPreviewArea(editor).height()
                  < image.width() * image.height() / 4,
              "Small edit rebuilt entire page");
      auto overlap = add(polygon(180, 230, 35, 40));
      EditorAccess::rebuildTexturePreview(editor);
      check();
      editor.zones().propertiesFor(first)->locateOrCreate<FillColorProperty>()->setTextureFeatherMM(1.5);
      EditorAccess::rebuildTexturePreview(editor);
      check();
      editor.zones().removeZone(first);
      EditorAccess::rebuildTexturePreview(editor);
      check();
      editor.zones().removeZone(overlap);
      EditorAccess::rebuildTexturePreview(editor);
      check();
      editor.zones().propertiesFor(second)->locateOrCreate<FillColorProperty>()->setTextureSource(
          polygon(80, 30, 50, 60));
      EditorAccess::rebuildTexturePreview(editor);
      check();
      EditorAccess::rebuildTexturePreview(editor);
      check();
      require(EditorAccess::lastPreviewArea(editor).isEmpty(), "Unchanged preview repainted page");
      auto corner = add(polygon(15, 515, 15, 10));
      EditorAccess::rebuildTexturePreview(editor);
      check();
      editor.zones().removeZone(corner);
      EditorAccess::rebuildTexturePreview(editor);
      check();
    }
    if (qEnvironmentVariableIsSet("STA_PREVIEW_BENCHMARK_JSON")) {
      auto image = fixture().scaled(4200, 5400);
      image.setDotsPerMeterX(23622);
      image.setDotsPerMeterY(23622);
      auto settings = std::make_shared<Settings>();
      PageId page(ImageId("600dpi-preview.png"));
      Params params;
      auto color = params.colorParams();
      color.setColorMode(COLOR_GRAYSCALE);
      params.setColorParams(color);
      settings->setParams(page, params);
      FillZoneEditor editor(
          image, ImageViewBase::createDownscaledImage(image), [](QPointF p) { return p; }, [](QPointF p) { return p; },
          page, settings);
      editor.resize(700, 900);
      editor.show();
      app.processEvents();
      std::vector<EditableSpline::Ptr> splines;
      for (int i = 0; i < 10; ++i) {
        PropertySet props;
        auto prop = props.locateOrCreate<FillColorProperty>();
        prop->setTextureSource(polygon(200, 300, 120, 120));
        prop->setTextureFeatherMM(.5);
        auto spline = std::make_shared<EditableSpline>(
            SerializableSpline(polygon(700 + (i % 3) * 800, 800 + (i / 3) * 900, 120, 120)));
        editor.zones().addZone(spline, props);
        splines.push_back(spline);
      }
      auto full = [&] {
        auto result = image.copy();
        for (const auto& zone : editor.zones()) {
          auto prop = zone.properties()->locateOrDefault<FillColorProperty>();
          applyTextureFill(result, image, zone.spline()->toPolygon(), prop->textureSource(), prop->textureSeed(), {},
                           prop->textureFeatherMM());
        }
        return result;
      };
      QElapsedTimer timer;
      timer.start();
      auto exported = full();
      double oldMs = timer.nsecsElapsed() / 1e6;
      EditorAccess::rebuildTexturePreview(editor);
      waitPreview(editor);
      QSize reduced = EditorAccess::texturePreview(editor).size();
      require(reduced.width() < image.width(), "Fit preview did not reduce resolution");
      auto sampleProp = editor.zones().propertiesFor(splines.front())->locateOrCreate<FillColorProperty>();
      sampleProp->setTextureSource(polygon(200, 300, 8, 8));
      require(EditorAccess::interactivePreviewSize(editor) == image.size(),
              "Reduced preview invalidated a small donor");
      sampleProp->setTextureSource(polygon(200, 300, 120, 120));
      editor.zones().propertiesFor(splines.front())->locateOrCreate<FillColorProperty>()->regenerateTexture();
      timer.restart();
      EditorAccess::rebuildTexturePreview(editor);
      waitPreview(editor);
      double reducedMs = timer.nsecsElapsed() / 1e6;
      auto area = EditorAccess::lastPreviewArea(editor);
      editor.setZoomLevel(20);
      EditorAccess::rebuildTexturePreview(editor);
      waitPreview(editor);
      require(EditorAccess::texturePreview(editor).size() == image.size(),
              "Close inspection did not restore full resolution");
      require(EditorAccess::texturePreview(editor) == full(), "Full resolution preview differs from export");
      editor.zones().propertiesFor(splines.front())->locateOrCreate<FillColorProperty>()->regenerateTexture();
      timer.restart();
      EditorAccess::rebuildTexturePreview(editor);
      waitPreview(editor);
      double fullIncremental = timer.nsecsElapsed() / 1e6;
      require(EditorAccess::texturePreview(editor) == full(),
              "Full resolution incremental preview differs from export");
      QJsonObject report{{"legacy_full_page_all_10_zones_ms", oldMs},
                         {"reduced_incremental_one_zone_ms", reducedMs},
                         {"full_resolution_incremental_one_zone_ms", fullIncremental},
                         {"full_width", image.width()},
                         {"full_height", image.height()},
                         {"interactive_width", reduced.width()},
                         {"interactive_height", reduced.height()},
                         {"dirty_pixels", area.width() * area.height()},
                         {"full_resolution_matches_export", true},
                         {"note",
                          "Synthetic 600 DPI page; native offscreen editor; includes queued delivery for new path. "
                          "Single timing sample, not whole-project benchmark."}};
      QFile file(qEnvironmentVariable("STA_PREVIEW_BENCHMARK_JSON"));
      require(file.open(QIODevice::WriteOnly), "Cannot write preview benchmark");
      file.write(QJsonDocument(report).toJson());
    }

    {
      auto settings = std::make_shared<Settings>();
      PageId page{ImageId("named-fixture.png")};
      QImage image(400, 600, QImage::Format_RGB32);
      image.fill(Qt::black);
      FillZoneEditor editor(
          image, ImageViewBase::createDownscaledImage(image), [](QPointF p) { return p; }, [](QPointF p) { return p; },
          page, settings);
      PropertySet properties;
      properties.locateOrCreate<FillColorProperty>()->setColor(Qt::white);
      auto add = [&](QPolygonF p) {
        editor.zones().addZone(std::make_shared<EditableSpline>(SerializableSpline(p)), properties);
      };
      add(polygon(10, 10, 50, 50));
      add(polygon(50, 10, 50, 50));
      add(polygon(90, 10, 50, 50));
      add(polygon(250, 250, 30, 30));
      auto selected = *editor.zones().begin();
      auto* next = EditorAccess::joinConnected(editor, selected, editor.interactionState());
      delete next;
      require(std::distance(editor.zones().begin(), editor.zones().end()) == 2,
              "Transitive union lost isolated zone or missed overlap");
      bool united = false;
      for (const auto& z : editor.zones())
        if (z.spline()->toPolygon().boundingRect() == QRectF(10, 10, 130, 50))
          united = true;
      require(united, "Union geometry incorrect");
      Settings::NamedFill preset;
      preset.name = "Top margin";
      preset.zones.add(Zone(SerializableSpline(polygon(0, 0, 1, .1)), properties));
      settings->setNamedFill(0, preset);
      EditorAccess::applyNamedFill(editor, 0);
      auto count = std::distance(editor.zones().begin(), editor.zones().end());
      EditorAccess::applyNamedFill(editor, 0);
      require(std::distance(editor.zones().begin(), editor.zones().end()) == count,
              "Preset accumulated duplicate zones");
      bool positioned = false;
      for (const auto& z : editor.zones())
        if (z.spline()->toPolygon().boundingRect() == QRectF(0, 0, 400, 60))
          positioned = true;
      require(positioned, "Preset output-page placement wrong");
      QDomDocument doc;
      auto xml = preset.zones.toXml(doc, "named-fill");
      ZoneSet loaded(xml, FillZonePropFactory());
      require(FillZoneComparator::equal(loaded, preset.zones), "Preset geometry/properties XML lost");
      require(editor.findChildren<QShortcut*>().size() >= 5, "Missing numbered preset shortcuts");
      {
        FillZoneEditor psdEditor(
            image, ImageViewBase::createDownscaledImage(image), [](QPointF p) { return p; },
            [](QPointF p) { return p; }, PageId(ImageId("source.psd")), settings);
        require(!psdEditor.context().mergeSourceCommand, "Import-only PSD offered a destructive source merge");
      }
      settings->setProjectPages(PageSequence());
      require(settings->namedFill(0).name == "Top margin", "Page refresh cleared named fills");
      {
        auto ringSettings = std::make_shared<Settings>();
        FillZoneEditor ringEditor(
            image, ImageViewBase::createDownscaledImage(image), [](QPointF p) { return p; },
            [](QPointF p) { return p; }, page, ringSettings);
        QPolygonF ring;
        ring << QPointF(0, 0) << QPointF(400, 0) << QPointF(400, 600) << QPointF(0, 600) << QPointF(0, 0)
             << QPointF(40, 40) << QPointF(40, 560) << QPointF(360, 560) << QPointF(360, 40) << QPointF(40, 40)
             << QPointF(0, 0);
        ringEditor.zones().addZone(std::make_shared<EditableSpline>(SerializableSpline(ring)), properties);
        ringEditor.zones().addZone(std::make_shared<EditableSpline>(SerializableSpline(polygon(70, 20, 20, 60))),
                                   properties);
        auto* interaction
            = EditorAccess::joinConnected(ringEditor, *ringEditor.zones().begin(), ringEditor.interactionState());
        delete interaction;
        require(std::distance(ringEditor.zones().begin(), ringEditor.zones().end()) == 1, "Ring repair not joined");
        auto joined = ringEditor.zones().begin()->spline()->toPolygon();
        require(!joined.containsPoint(QPointF(200, 300), Qt::WindingFill), "Joining margin ring filled page contents");
        require(joined.containsPoint(QPointF(80, 60), Qt::WindingFill)
                    && joined.containsPoint(QPointF(10, 300), Qt::WindingFill),
                "Join lost repair or margin");
      }
      {
        auto firstSettings = std::make_shared<Settings>();
        ZoneSet saved;
        saved.add(Zone(SerializableSpline(polygon(0, 0, 100, 100)), properties));
        firstSettings->setFillZones(page, saved);
        FillZoneEditor first(
            image, ImageViewBase::createDownscaledImage(image), [](QPointF p) { return p; },
            [](QPointF p) { return p; }, page, firstSettings, image);
        QImage frame = image.copy();
        {
          QPainter painter(&frame);
          EditorAccess::onPaint(first, painter, first.interactionState());
        }
        require(frame.pixelColor(50, 50) == QColor(Qt::white),
                "First fill-zone frame exposed an unfilled black repair");
      }
      QWidget barParent;
      auto* bar = editor.createNamedFillBar(&barParent);
      require(bar->minimumHeight() == bar->maximumHeight(), "Named fill toolbar can change height during layout");
      const int barHeight = bar->height();
      EditorAccess::refreshNamedFillBar(editor);
      require(bar->height() == barHeight, "Named fill toolbar changes height on refresh");
      barParent.resize(900, 120);
      bar->resize(880, barHeight);
      barParent.show();
      bar->show();
      app.processEvents();
      settings->setNamedFill(1, preset);
      EditorAccess::refreshNamedFillBar(editor);
      app.processEvents();
      require(bar->height() == barHeight, "Adding visible preset changes toolbar height");
      settings->setNamedFill(1, Settings::NamedFill());
      EditorAccess::refreshNamedFillBar(editor);
      app.processEvents();
      require(bar->height() == barHeight, "Deleting visible preset changes toolbar height");
      auto* presetButton = bar->findChild<QToolButton*>("namedFillSlot1");
      require(presetButton && presetButton->text().contains("Top margin"), "Named fill bar missing saved slot");
      require(presetButton->menu()->actions().size() == 6, "Named fill management actions missing");
      require(presetButton->minimumWidth() >= presetButton->fontMetrics().horizontalAdvance(presetButton->text()) + 24,
              "Named fill label lacks menu-arrow space");

      require(bar->findChild<QToolButton*>("addNamedFill"), "Named fill Add unavailable with empty slots");
      PageId secondPage{ImageId("second-page.png")};
      FillZoneEditor second(
          image, ImageViewBase::createDownscaledImage(image), [](QPointF p) { return p; }, [](QPointF p) { return p; },
          secondPage, settings);
      require(second.zones().begin() == second.zones().end(), "Second page unexpectedly has zones");
      auto menu = second.context().pageMenuItems();
      require(menu.size() == 1 && menu.front().label().contains("Top margin"), "Empty-page menu missing named preset");
      auto* applied = menu.front().callback()(second.interactionState());
      delete applied;
      require(!settings->fillZonesForPage(secondPage).empty(), "Named preset did not apply to another page");
      QTimer::singleShot(0, [] {
        if (auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
          dialog->button(QMessageBox::Yes)->click();
      });
      EditorAccess::deleteAllFillZones(second);
      require(settings->fillZonesForPage(secondPage).empty() && !second.context().pageMenuItems().empty(),
              "Delete-all removed named presets");
      EditorAccess::applyNamedFill(second, 0);
      require(!settings->fillZonesForPage(secondPage).empty(), "Preset unavailable after delete-all");
      for (auto* shortcut : second.findChildren<QShortcut*>())
        if (shortcut->key() == QKeySequence("1"))
          require(shortcut->context() == Qt::WindowShortcut, "Preset depends on image keyboard focus");
      settings->clear();
      require(settings->namedFill(0).zones.empty(), "Preset leaked to another project");
      std::vector<EditableSpline::Ptr> old;
      for (const auto& z : editor.zones())
        old.push_back(z.spline());
      for (auto z : old)
        editor.zones().removeZone(z);
      add(polygon(10, 10, 180, 25));
      add(polygon(10, 10, 25, 180));
      add(polygon(165, 10, 25, 180));
      add(polygon(10, 165, 180, 25));
      next = EditorAccess::joinConnected(editor, *editor.zones().begin(), editor.interactionState());
      delete next;
      require(std::distance(editor.zones().begin(), editor.zones().end()) == 1, "Ring union was not joined");
      auto joined = editor.zones().begin()->spline()->toPolygon();
      require(!joined.containsPoint(QPointF(100, 100), Qt::WindingFill)
                  && joined.containsPoint(QPointF(20, 100), Qt::WindingFill),
              "Union painted over an unfilled hole");
      QImage outline(220, 220, QImage::Format_RGB32);
      outline.fill(Qt::white);
      {
        QPainter painter(&outline);
        BasicSplineVisualizer visualizer;
        visualizer.drawSpline(painter, QTransform(), editor.zones().begin()->spline());
      }
      auto boundary = zoneAreaPath(joined);
      QPainterPathStroker stroke;
      stroke.setWidth(4);
      auto nearBoundary = stroke.createStroke(boundary);
      int bridges = 0;
      for (int i = 0; i + 1 < joined.size(); ++i)
        if (zoneBridgeEdge(joined, joined[i], joined[i + 1])) {
          ++bridges;
          for (double t = .1; t < .95; t += .1) {
            auto p = joined[i] * (1 - t) + joined[i + 1] * t;
            if (!nearBoundary.contains(p))
              require(outline.pixelColor(qRound(p.x()), qRound(p.y())) == Qt::white,
                      "Internal bridge rendered as a stray line");
          }
        }
      require(bridges > 0, "Ring fixture did not exercise bridge outlines");
    }
    {
      class Provider : public PageSelectionProvider {
       public:
        PageSequence pages, visible;
        bool filtered = false;
        std::set<PageId> selected;
        PageSequence allPages() const override { return filtered ? visible : pages; }
        PageSequence projectPages() const override { return pages; }
        std::set<PageId> selectedPages() const override { return selected; }
        std::vector<PageRange> selectedRanges() const override { return {}; }
      };
      auto provider = std::make_shared<Provider>();
      PageSelectionAccessor accessor(provider);
      PageId a{ImageId("bulk-a.png")}, b{ImageId("bulk-b.png")}, c{ImageId("bulk-c.png")};
      for (const auto& page : {a, b, c}) {
        PageInfo info;
        info.setId(page);
        provider->pages.append(info);
      }
      provider->selected = {a, c};
      auto settings = std::make_shared<Settings>();
      auto image = fixture();
      PropertySet white;
      white.locateOrCreate<FillColorProperty>()->setColor(Qt::white);
      Settings::NamedFill preset;
      preset.name = "Top";
      preset.zones.add(Zone(SerializableSpline(polygon(0, 0, 1, .08)), white));
      settings->setNamedFill(0, preset);
      preset = settings->namedFill(0);
      require(!preset.id.isEmpty(), "New preset has no durable identity");
      auto colorParams = settings->getParams(a);
      auto colorMode = colorParams.colorParams();
      colorMode.setColorMode(COLOR_GRAYSCALE);
      colorParams.setColorParams(colorMode);
      settings->setParams(a, colorParams);
      FillZoneEditor editor(
          image, ImageViewBase::createDownscaledImage(image), [](QPointF p) { return p; }, [](QPointF p) { return p; },
          a, settings);
      editor.setPageSelectionAccessor(accessor);
      {
        QWidget parent;
        auto* bar = editor.createNamedFillBar(&parent);
        auto* operations = bar->findChild<QToolButton*>("addNamedFill");
        require(operations && operations->text() == "Fill zone operations" && operations->menu(),
                "Fill operations menu absent");
        require(operations->menu()->actions().front()->text() == "Add", "Add is not first operation");
        ZoneSet sample;
        sample.add(Zone(SerializableSpline(polygon(10, 10, 20, 20)), white));
        for (const auto& page : {a, b, c})
          settings->setFillZones(page, sample);
        EditorAccess::restoreSavedZones(editor);
        provider->filtered = true;
        PageInfo only;
        only.setId(a);
        provider->visible.append(only);
        QTimer::singleShot(0, [] {
          if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
            box->button(QMessageBox::Cancel)->click();
        });
        EditorAccess::deleteAllProjectFillZones(editor);
        require(!settings->fillZonesForPage(b).empty(), "Cancel deleted remote zones");
        QTimer::singleShot(0, [] {
          if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
            box->button(QMessageBox::Yes)->click();
        });
        EditorAccess::deleteAllProjectFillZones(editor);
        for (const auto& page : {a, b, c})
          require(settings->fillZonesForPage(page).empty(), "Project deletion missed hidden/current page");
        require(!settings->namedFill(0).zones.empty(), "Deleting page zones deleted saved preset");
        PropertySet texture;
        auto tp = texture.locateOrCreate<FillColorProperty>();
        tp->setTextureSource(polygon(20, 30, 25, 25));
        tp->setOutputRelative(true);
        tp->setAutomaticTextureSource(true);
        tp->setNamedFillId(preset.id);
        ZoneSet textured;
        textured.add(Zone(SerializableSpline(polygon(.5, .5, .1, .1)), texture));
        for (const auto& page : {a, b, c})
          settings->setFillZones(page, textured);
        EditorAccess::restoreSavedZones(editor);
        QMetaObject::invokeMethod(operations->menu(), "aboutToShow", Qt::DirectConnection);
        require(operations->menu()->findChild<QAction*>("convertTexturedFills")->isVisible(),
                "Color conversion command hidden with textures");
        const auto operationShots = qEnvironmentVariable("STA_FILL_OPS_SNAPSHOTS");
        if (!operationShots.isEmpty()) {
          QDir().mkpath(operationShots);
          parent.resize(900, bar->height());
          bar->resize(900, bar->height());
          parent.show();
          operations->menu()->popup(QPoint(100, 100));
          app.processEvents();
          bar->grab().save(operationShots + "/toolbar.png");
          operations->menu()->grab().save(operationShots + "/color-operations.png");
          operations->menu()->hide();
        }
        EditorAccess::showTextureConversionScope(editor);
        auto* conversion = editor.findChild<ApplyColorsDialog*>();
        conversion->reject();
        delete conversion;
        require(settings->hasTexturedFillZones(a), "Cancel converted current fills");
        EditorAccess::showTextureConversionScope(editor);
        conversion = editor.findChild<ApplyColorsDialog*>();
        conversion->findChild<QRadioButton*>("allPagesRB")->setChecked(true);
        QMetaObject::invokeMethod(conversion, "onSubmit", Qt::DirectConnection);
        delete conversion;
        for (const auto& page : {a, b, c}) {
          require(!settings->hasTexturedFillZones(page), "All-pages conversion missed filtered page");
          auto fills = settings->fillZonesForPage(page);
          auto converted = fills.begin()->properties().locateOrDefault<FillColorProperty>();
          require(converted->color() == Qt::white && converted->outputRelative()
                      && converted->namedFillId() == preset.id
                      && fills.begin()->spline().toPolygon() == textured.begin()->spline().toPolygon(),
                  "Conversion changed geometry/identity/anchoring");
          settings->setFillZones(page, ZoneSet());
        }
        QMetaObject::invokeMethod(operations->menu(), "aboutToShow", Qt::DirectConnection);
        require(!operations->menu()->findChild<QAction*>("convertTexturedFills")->isVisible(),
                "Conversion command shown without textures");
        auto grayParams = colorParams;
        auto grayMode = grayParams.colorParams();
        grayMode.setColorMode(PAPER_GRAYSCALE);
        grayParams.setColorParams(grayMode);
        settings->setParams(b, grayParams);
        settings->setFillZones(c, textured);
        FillZoneEditor grayEditor(
            image, ImageViewBase::createDownscaledImage(image), [](QPointF p) { return p; },
            [](QPointF p) { return p; }, b, settings);
        grayEditor.setPageSelectionAccessor(accessor);
        QWidget grayParent;
        auto* grayBar = grayEditor.createNamedFillBar(&grayParent);
        require(!grayBar->findChild<QAction*>("convertTexturedFills"), "Conversion command exists in grayscale mode");
        EditorAccess::namedBar(grayEditor) = nullptr;
        if (!operationShots.isEmpty()) {
          grayParent.resize(900, grayBar->height());
          grayBar->resize(900, grayBar->height());
          grayParent.show();
          auto* menu = grayBar->findChild<QToolButton*>("addNamedFill")->menu();
          menu->popup(QPoint(100, 100));
          app.processEvents();
          menu->grab().save(operationShots + "/grayscale-operations.png");
          menu->hide();
        }
        settings->setFillZones(c, ZoneSet());
        EditorAccess::restoreSavedZones(editor);
        provider->filtered = false;
        EditorAccess::namedBar(editor) = nullptr;
      }
      const auto screenshots = qEnvironmentVariable("STA_NAMED_FILL_SCREENSHOTS");
      if (!screenshots.isEmpty()) {
        QDir().mkpath(screenshots);
        QWidget parent;
        auto* bar = editor.createNamedFillBar(&parent);
        parent.resize(650, bar->height());
        bar->resize(650, bar->height());
        parent.show();
        app.processEvents();
        bar->grab().save(screenshots + "/toolbar.png");
        auto* menu = bar->findChild<QToolButton*>("namedFillSlot1")->menu();
        menu->popup(QPoint(100, 100));
        app.processEvents();
        menu->grab().save(screenshots + "/menu.png");
        menu->hide();
        EditorAccess::showNamedFillScope(editor, 0, true);
        auto* dialog = editor.findChild<ApplyColorsDialog*>();
        app.processEvents();
        dialog->grab().save(screenshots + "/remove-dialog.png");
        dialog->reject();
        delete dialog;
        EditorAccess::namedBar(editor) = nullptr;
      }
      // The default scope must perform the operation on OK, rather than treating
      // the current page as already applied. Cancel must do nothing.
      EditorAccess::showNamedFillScope(editor, 0, false);
      auto* scope = editor.findChild<ApplyColorsDialog*>();
      require(scope, "Named Apply requester absent");
      require(!scope->findChild<QRadioButton*>("thisPageRB")->text().contains("already"),
              "Named Apply says already applied");
      scope->reject();
      delete scope;
      app.processEvents();
      require(settings->fillZonesForPage(a).empty(), "Cancel applied a named fill");
      EditorAccess::showNamedFillScope(editor, 0, false);
      scope = editor.findChild<ApplyColorsDialog*>();
      require(scope, "Apply requester not reusable");
      QMetaObject::invokeMethod(scope, "onSubmit", Qt::DirectConnection);
      delete scope;
      require(!settings->fillZonesForPage(a).empty(), "This-page scope failed to apply");
      EditorAccess::showNamedFillScope(editor, 0, false);
      scope = editor.findChild<ApplyColorsDialog*>();
      scope->findChild<QRadioButton*>("selectedPagesRB")->setChecked(true);
      QMetaObject::invokeMethod(scope, "onSubmit", Qt::DirectConnection);
      delete scope;
      require(settings->fillZonesForPage(b).empty() && !settings->fillZonesForPage(c).empty(),
              "Selected-page scope leaked to another page");
      EditorAccess::showNamedFillScope(editor, 0, false);
      scope = editor.findChild<ApplyColorsDialog*>();
      scope->findChild<QRadioButton*>("thisPageAndFollowersRB")->setChecked(true);
      QMetaObject::invokeMethod(scope, "onSubmit", Qt::DirectConnection);
      delete scope;
      require(!settings->fillZonesForPage(b).empty(), "Following-page scope omitted a follower");
      auto saved = settings->fillZonesForPage(b);
      auto prop = saved.begin()->properties().locateOrDefault<FillColorProperty>();
      require(prop->namedFillId() == preset.id && prop->outputRelative(),
              "Bulk instance lost identity or output anchoring");
      QDomDocument doc;
      ZoneSet restored(saved.toXml(doc, "fill-zones"), FillZonePropFactory());
      require(restored.begin()->properties().locateOrDefault<FillColorProperty>()->namedFillId() == preset.id
                  && FillZoneComparator::equal(saved, restored),
              "Instance XML round-trip failed");
      QTransform shifted;
      shifted.translate(91, 73);
      shifted.scale(.5, .5);
      require(fillZonePolygon(
                  *saved.begin(), [shifted](QPointF p) { return shifted.map(p); }, QSize(840, 1080))
                      .boundingRect()
                  == QRectF(0, 0, 840, 86.4),
              "Bulk target follows scan transform rather than output canvas");
      EditorAccess::applyNamedFillToPages(editor, 0, {a, b, c}, false);
      auto duplicateCheck = settings->fillZonesForPage(b);
      require(std::distance(duplicateCheck.begin(), duplicateCheck.end()) == 1, "Bulk Apply duplicated an instance");
      preset.name = "Renamed";
      settings->setNamedFill(0, preset);
      auto replacement = preset;
      replacement.zones = ZoneSet();
      replacement.zones.add(Zone(SerializableSpline(polygon(0, .9, 1, .1)), white));
      settings->setNamedFill(0, replacement);
      EditorAccess::applyNamedFillToPages(editor, 0, {b}, true);
      require(settings->fillZonesForPage(b).empty() && !settings->fillZonesForPage(c).empty(),
              "Removal after rename/replace failed or ignored scope");
      settings->setNamedFill(0, Settings::NamedFill());
      settings->setNamedFill(0, {"Reused slot", preset.zones});
      require(settings->namedFill(0).id != preset.id, "Reusing a deleted slot reused the old identity");
      EditorAccess::applyNamedFillToPages(editor, 0, {c}, true);
      require(!settings->fillZonesForPage(c).empty(), "Slot reuse removed an unrelated old instance");
      settings->setNamedFill(0, preset);
      EditorAccess::showNamedFillScope(editor, 0, true);
      scope = editor.findChild<ApplyColorsDialog*>();
      scope->findChild<QRadioButton*>("allPagesRB")->setChecked(true);
      QMetaObject::invokeMethod(scope, "onSubmit", Qt::DirectConnection);
      delete scope;
      require(settings->fillZonesForPage(a).empty() && settings->fillZonesForPage(c).empty()
                  && !settings->namedFill(0).zones.empty(),
              "All-page removal deleted the preset or left tracked instances");
      // Legacy exact matching uses each page's real mapping and does not remove a
      // different-color manual repair, an edited shape, or an unrelated preset.
      ZoneSet legacy;
      legacy.add(Zone(SerializableSpline(polygon(0, 0, 420, 43.2)), white));
      legacy.add(Zone(SerializableSpline(polygon(0, 0, 420, 44.2)), white));
      PropertySet black;
      black.locateOrCreate<FillColorProperty>()->setColor(Qt::black);
      legacy.add(Zone(SerializableSpline(polygon(0, 0, 420, 43.2)), black));
      settings->setFillZones(b, legacy);
      EditorAccess::applyNamedFillToPages(editor, 0, {b}, true);
      require(!settings->legacyNamedFillRemovals(b).empty(), "Legacy removal was not queued for unopened page");
      settings->resolveLegacyNamedFillRemovals(b, [](QPointF p) { return p; }, image.size());
      auto retained = settings->fillZonesForPage(b);
      require(std::distance(retained.begin(), retained.end()) == 2,
              "Legacy removal erased an edited or different-color repair");
      require(settings->legacyNamedFillRemovals(b).empty(), "Legacy removal was not consumed");
      // Round-trip the real project writer/reader, including a removal request
      // for an unopened legacy page and persistent normalized fill properties.
      {
        QTemporaryDir dir;
        auto projectFilter = std::make_shared<Filter>(accessor);
        auto store = projectFilter->settings();
        store->setParams(b, Params());
        store->setNamedFill(0, preset);
        store->setFillZones(b, saved);
        store->queueLegacyNamedFillRemoval(b, preset);
        auto pages = std::make_shared<ProjectPages>(
            std::vector<ImageInfo>{ImageInfo(b.imageId(), ImageMetadata(image.size(), Dpi(300, 300)), 1, false, false)},
            Qt::LeftToRight);
        OutputFileNameGenerator names(std::make_shared<FileNameDisambiguator>(), dir.path(), Qt::LeftToRight);
        const auto path = dir.filePath("named.ScanTailor");
        ProjectWriter writer(pages, SelectedPage(), names);
        require(writer.write(path, {projectFilter}), "Project save failed");
        QFile file(path);
        require(file.open(QIODevice::ReadOnly), "Saved project not readable");
        QDomDocument document;
        require(bool(document.setContent(&file)), "Saved project XML invalid");
        ProjectReader reader(document, path);
        require(reader.success(), "Project reader rejected named-fill project");
        auto loaded = std::make_shared<Filter>(accessor);
        reader.readFilterSettings({loaded});
        auto loadedPage = reader.pages()->toPageSequence(PAGE_VIEW).pageAt(size_t(0)).id();
        require(loaded->settings()->namedFill(0).id == preset.id, "Project save/reopen changed preset identity");
        auto instances = loaded->settings()->fillZonesForPage(loadedPage);
        require(!instances.empty()
                    && instances.begin()->properties().locateOrDefault<FillColorProperty>()->outputRelative()
                    && instances.begin()->properties().locateOrDefault<FillColorProperty>()->namedFillId() == preset.id,
                "Project save/reopen lost applied instance metadata");
        require(loaded->settings()->legacyNamedFillRemovals(loadedPage).size() == 1,
                "Project save/reopen lost pending legacy removal");
      }
      // Texture presets must sample independently on the destination page.
      auto texture = preset;
      texture.id.clear();
      auto properties = white;
      auto textureProp = properties.locateOrCreate<FillColorProperty>();
      textureProp->setTextureSource(polygon(10, 10, 20, 20));
      textureProp->setTextureFeatherMM(0);
      texture.zones = ZoneSet();
      texture.zones.add(Zone(SerializableSpline(polygon(.05, .82, .15, .12)), properties));
      settings->setNamedFill(1, texture);
      Params color;
      auto cp = color.colorParams();
      cp.setColorMode(COLOR_GRAYSCALE);
      color.setColorParams(cp);
      settings->setParams(b, color);
      EditorAccess::applyNamedFillToPages(editor, 1, {b}, false);
      auto bulk = settings->fillZonesForPage(b);
      bool automatic = false;
      for (const auto& zone : bulk)
        if (zone.properties().locateOrDefault<FillColorProperty>()->automaticTextureSource())
          automatic = true;
      require(automatic, "Bulk texture reused source-page donor");
      QImage other = image;
      other.fill(QColor(165, 120, 75));
      FillZoneEditor destination(
          other, ImageViewBase::createDownscaledImage(other), [](QPointF p) { return p; }, [](QPointF p) { return p; },
          b, settings);
      waitPreview(destination);
      bool textureFound = false;
      for (const auto& zone : destination.zones())
        if (zone.properties()->locateOrDefault<FillColorProperty>()->textureEnabled()) {
          textureFound = true;
          auto donor = zone.properties()->locateOrDefault<FillColorProperty>()->textureSource();
          validateTextureSource(other.size(), zone.spline()->toPolygon(), donor);
          require(!zone.properties()->locateOrDefault<FillColorProperty>()->automaticTextureSource(),
                  "Editor did not resolve automatic donor");
        }
      require(textureFound, "Bulk texture missing in destination editor");
      require(EditorAccess::texturePreview(destination).pixelColor(40, 470) == QColor(165, 120, 75),
              "Destination texture came from another page");
      // Export and the editor must independently resolve the same automatic
      // destination donor. Compare actual full generator pixels.
      auto exportedParams = settings->getParams(b);
      exportedParams.setOutputDpi(Dpi(300, 300));
      auto exportColor = exportedParams.colorParams();
      auto common = exportColor.colorCommonOptions();
      common.setNormalizeIllumination(false);
      common.setFillOffcut(false);
      common.setFillMargins(false);
      exportColor.setColorCommonOptions(common);
      exportedParams.setColorParams(exportColor);
      settings->setParams(b, exportedParams);
      ZoneSet textureOnly;
      for (const auto& zone : bulk)
        if (zone.properties().locateOrDefault<FillColorProperty>()->textureEnabled())
          textureOnly.add(zone);
      FilterData data(other);
      auto xf = data.xform();
      xf.postScaleToDpi(Dpi(300, 300));
      OutputGenerator generator(xf, QPolygonF(QRectF(other.rect())));
      ZoneSet pictures;
      dewarping::DistortionModel model;
      NullTaskStatus exportStatus;
      auto exported = generator
                          .process(exportStatus, data, pictures, textureOnly, model, exportedParams.depthPerception(),
                                   nullptr, nullptr, nullptr, b, settings)
                          ->toImage();
      ZoneSet explicitZones;
      for (const auto& zone : destination.zones())
        if (zone.properties()->locateOrDefault<FillColorProperty>()->textureEnabled())
          explicitZones.add(Zone(SerializableSpline(*zone.spline()), *zone.properties()));
      auto expected = generator
                          .process(exportStatus, data, pictures, explicitZones, model, exportedParams.depthPerception(),
                                   nullptr, nullptr, nullptr, b, settings)
                          ->toImage();
      require(exported == expected, "Automatic bulk texture export differs from destination editor");
      NullTaskStatus status;
      QImage gray = imageproc::toGrayscale(image);
      auto painted = OutputGenerator::applySolidFillZones(gray, saved, shifted, status);
      require(
          painted.pixelColor(30, 15) == QColor(Qt::white) && painted.pixelColor(30, 100) == gray.pixelColor(30, 100),
          "Normalized fill replay misplaced the target");
    }
    const auto realSource = qEnvironmentVariable("STA_TEXTURE_REAL_SOURCE"),
               realProject = qEnvironmentVariable("STA_TEXTURE_REAL_PROJECT");
    if (!realSource.isEmpty() && !realProject.isEmpty()) {
      QImage original(realSource);
      require(!original.isNull(), "Real source cannot load");
      original.setDotsPerMeterX(11811);
      original.setDotsPerMeterY(11811);
      QImage result = original;
      QFile file(realProject);
      require(file.open(QIODevice::ReadOnly), "Real project cannot load");
      QDomDocument project;
      require(bool(project.setContent(&file)), "Real project XML invalid");
      auto zones = project.elementsByTagName("fill-zones").at(0).toElement();
      for (auto z = zones.firstChildElement("zone"); !z.isNull(); z = z.nextSiblingElement("zone")) {
        auto prop = z.firstChildElement("properties").firstChildElement("property");
        FillColorProperty saved(prop);
        if (saved.textureEnabled())
          applyTextureFill(result, original, SerializableSpline(z.firstChildElement("spline")).toPolygon(),
                           saved.textureSource(), saved.textureSeed(), {}, saved.textureFeatherMM(), 300.0 / 25.4);
      }
      QImage autoRepair = original;
      auto defect = polygon(10, 1320, 80, 250);
      auto donor = findMarginTextureSource(original, defect, {});
      applyTextureFill(autoRepair, original, defect, donor, 1, {}, 2, 300.0 / 25.4);
      autoRepair.save(artifacts + "/page011-automatic.png");
      QDir().mkpath(artifacts);
      result.save(artifacts + "/page011-blended.png");
      original.save(artifacts + "/page011-original.png");
    }
    {
      ColorCommonOptions settings;
      require(!settings.fillOffcutFromPaper(), "Old offcut defaults changed");
      settings.setFillOffcutFromPaper(true);
      QDomDocument xml;
      auto node = settings.toXml(xml, "common");
      ColorCommonOptions loaded(node);
      require(loaded.fillOffcutFromPaper() && loaded == settings, "Offcut texture XML lost setting");
      loaded.setFillOffcutFromPaper(false);
      require(loaded != settings, "Offcut texture did not invalidate cache");
      node.removeAttribute("fillOffcutFromPaper");
      require(!ColorCommonOptions(node).fillOffcutFromPaper(), "Old project enables texture offcuts");
    }
    {
      QImage donor = fixture(), image = donor, mask(donor.size(), QImage::Format_Grayscale8);
      mask.fill(255);
      {
        QPainter p(&mask);
        p.fillRect(QRect(20, 20, 380, 500), Qt::black);
      }
      for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
          if (mask.constScanLine(y)[x])
            image.setPixel(x, y, qRgb(255, 255, 255));
      require(fillOffcutsFromPaper(image, donor, mask, {}, 300.0 / 25.4), "Offcut ring donor search failed");
      require(qRed(image.pixel(0, 200)) < 245 && qRed(image.pixel(419, 539)) < 245, "Offcut edge remains solid white");
      require(image.pixel(200, 250) == donor.pixel(200, 250), "Offcut ring overwrote retained page interior");
      QImage dark = donor;
      dark.fill(Qt::black);
      auto unchanged = image;
      require(!fillOffcutsFromPaper(image, dark, mask, {}, 300.0 / 25.4) && image == unchanged,
              "No-donor fallback modified solid fill");
    }
    {
      QTemporaryDir dir;
      const auto path = dir.filePath("concurrent.tif");
      QImage source(2500, 3500, QImage::Format_RGB32);
      source.fill(QColor(180, 140, 100));
      require(TiffWriter::writeImage(path, source), "Concurrent fixture write failed");
      auto simultaneous = [&](bool processing) {
        ImageLoader::clearCache();
        const auto reads = ImageLoader::physicalReadCount(), waits = ImageLoader::sharedReadWaitCount();
        std::promise<void> start;
        auto gate = start.get_future().share();
        std::atomic<int> ready{0};
        std::array<std::future<QImage>, 8> requests;
        for (auto& request : requests)
          request = std::async(std::launch::async, [&] {
            ++ready;
            gate.wait();
            return processing ? ImageLoader::loadForProcessing(ImageId(path), Dpi(300, 300)) : ImageLoader::load(path);
          });
        while (ready.load() != 8)
          QThread::yieldCurrentThread();
        start.set_value();
        QImage first;
        for (auto& request : requests) {
          require(request.wait_for(std::chrono::seconds(15)) == std::future_status::ready, "Shared read deadlocked");
          auto result = request.get();
          require(!result.isNull() && result.pixelColor(0, 0) == QColor(180, 140, 100), "Shared read pixels wrong");
          if (first.isNull())
            first = result;
          else
            require(first.constBits() == result.constBits(), "Concurrent requests did not share pixels");
        }
        require(ImageLoader::physicalReadCount() - reads == 1,
                "Concurrent readers decoded the same file more than once");
        require(ImageLoader::sharedReadWaitCount() > waits, "Concurrent fixture did not exercise an in-flight request");
      };
      simultaneous(false);
      simultaneous(true);
      ImageLoader::invalidate(path);
      source.fill(Qt::blue);
      require(TiffWriter::writeImage(path, source), "Concurrent fixture rewrite failed");
      require(ImageLoader::load(path).pixelColor(0, 0) == Qt::blue, "Completed flight hid rewritten file");
      const auto missing = dir.filePath("missing.png");
      require(ImageLoader::load(missing).isNull(), "Missing image unexpectedly loaded");
      require(source.save(missing), "Retry fixture save failed");
      require(!ImageLoader::load(missing).isNull(), "Failed flight prevented retry");
    }
    {
      QTemporaryDir dir;
      auto path = dir.filePath("cache.bmp");
      QImage image(32, 32, QImage::Format_RGB32);
      image.fill(Qt::red);
      require(image.save(path), "Cache fixture cannot save");
      ImageLoader::clearCache();
      auto first = ImageLoader::load(path), second = ImageLoader::load(path);
      require(first.constBits() == second.constBits(), "Decoded cache did not reuse image");
      second.setPixel(0, 0, qRgb(0, 0, 0));
      require(ImageLoader::load(path).pixelColor(0, 0) == Qt::red, "Caller mutation changed cached image");
      image.fill(Qt::blue);
      image.save(path);
      QFile file(path);
      file.open(QIODevice::ReadWrite);
      file.setFileTime(QDateTime::currentDateTimeUtc().addSecs(5), QFileDevice::FileModificationTime);
      file.close();
      require(ImageLoader::load(path).pixelColor(0, 0) == Qt::blue, "Same-size changed file returned stale image");
      auto held = ImageLoader::load(path);
      ImageLoader::invalidate(path);
      require(ImageLoader::load(path).constBits() != held.constBits(), "Explicit invalidation failed");
      QFile::remove(path);
      require(ImageLoader::load(path).isNull(), "Deleted file returned cached image");
    }
    {
      QTemporaryDir dir;
      auto path = dir.filePath("same-stamp.tif");
      QImage first(80, 80, QImage::Format_RGB32);
      first.fill(Qt::red);
      require(TiffWriter::writeImage(path, first), "TIFF invalidation fixture failed");
      auto old = ImageLoader::load(path);
      auto stamp = QFileInfo(path).lastModified();
      first.fill(Qt::blue);
      require(TiffWriter::writeImage(path, first), "TIFF rewrite failed");
      QFile file(path);
      file.open(QIODevice::ReadWrite);
      file.setFileTime(stamp, QFileDevice::FileModificationTime);
      file.close();
      require(ImageLoader::load(path).pixelColor(0, 0) == Qt::blue, "TIFF rewrite returned stale decoded image");
    }
    {
      QImage source(120, 160, QImage::Format_RGB32);
      source.fill(Qt::red);
      source.setDotsPerMeterX(11811);
      source.setDotsPerMeterY(11811);
      auto first = ImageViewBase::createDownscaledImage(source), again = ImageViewBase::createDownscaledImage(source);
      require(first.constBits() == again.constBits(), "Preview cache did not reuse scaled image");
      source.fill(Qt::blue);
      auto changed = ImageViewBase::createDownscaledImage(source);
      require(changed.pixelColor(20, 20) == Qt::blue, "Preview cache returned stale pixels after edit");
      source.setDotsPerMeterX(23622);
      source.setDotsPerMeterY(23622);
      require(ImageViewBase::createDownscaledImage(source).size() != changed.size(),
              "Preview cache ignored DPI changes");
    }
    {
      // A texture fill that fails in the Fill Zones tab shows the editor so the zones can be fixed, but no
      // output is written, so the page counts as failed.
      class Provider : public PageSelectionProvider {
       public:
        PageSequence allPages() const override { return {}; }
        std::set<PageId> selectedPages() const override { return {}; }
        std::vector<PageRange> selectedRanges() const override { return {}; }
      };
      class Ui : public FilterUiInterface {
       public:
        std::unique_ptr<QWidget> image;
        void setOptionsWidget(FilterOptionsWidget*, Ownership) override {}
        void setImageWidget(QWidget* w, Ownership, DebugImages*, bool) override { image.reset(w); }
        void invalidateThumbnail(const PageId&) override {}
        void invalidateAllThumbnails() override {}
        std::shared_ptr<AbstractCommand<void>> relinkingDialogRequester() override { return {}; }
      };
      QTemporaryDir dir;
      const auto input = fixture();
      const auto path = dir.filePath("page.png");
      require(input.save(path), "Recovery view fixture save failed");
      const PageId page{ImageId(path)};
      auto filter = std::make_shared<Filter>(PageSelectionAccessor(std::make_shared<Provider>()));
      auto settings = filter->settings();
      Params params;
      params.setOutputDpi(Dpi(300, 300));
      ColorParams color;
      color.setColorMode(COLOR_GRAYSCALE);
      params.setColorParams(color);
      settings->setParams(page, params);
      PropertySet prop;
      prop.locateOrCreate<FillColorProperty>()->setTextureSource(polygon(20, 30, 100, 130));
      // A feather width that is not a number is refused when the fill is drawn.
      prop.locateOrCreate<FillColorProperty>()->setTextureFeatherMM(std::nan(""));
      ZoneSet fills;
      fills.add(Zone(SerializableSpline(polygon(300, 320, 90, 180)), prop));
      settings->setFillZones(page, fills);
      auto thumbs = std::make_shared<ThumbnailPixmapCache>(dir.filePath("thumbs"), QSize(100, 100), 10, 10);
      OutputFileNameGenerator names(std::make_shared<FileNameDisambiguator>(), dir.path(), Qt::LeftToRight);
      NullTaskStatus status;
      filter->optionsWidget()->preUpdateUI(page);
      filter->optionsWidget()->tabChanged(TAB_FILL_ZONES);
      Task task(filter, settings, thumbs, page, names, TAB_FILL_ZONES, false, false);
      const auto result = task.process(status, FilterData(input), QPolygonF(QRectF(input.rect())));
      require(result && result->failed(), "A failed texture fill in the Fill Zones tab did not report a failed page");
      require(result->filter() == filter, "The recovery view is not the Output stage's");
      require(!QFileInfo::exists(names.filePathFor(page)), "The recovery path wrote an output file");
      Ui ui;
      result->updateUI(&ui);
      require(ui.image && !ui.image->findChildren<FillZoneEditor*>().empty(),
              "The recovery view does not show the Fill Zones editor");
    }
    {
      class Provider : public PageSelectionProvider {
       public:
        PageSequence allPages() const override { return {}; }
        std::set<PageId> selectedPages() const override { return {}; }
        std::vector<PageRange> selectedRanges() const override { return {}; }
      };
      class Ui : public FilterUiInterface {
       public:
        std::unique_ptr<QWidget> image;
        void setOptionsWidget(FilterOptionsWidget*, Ownership) override {}
        void setImageWidget(QWidget* w, Ownership, DebugImages*, bool) override { image.reset(w); }
        void invalidateThumbnail(const PageId&) override {}
        void invalidateAllThumbnails() override {}
        std::shared_ptr<AbstractCommand<void>> relinkingDialogRequester() override { return {}; }
      };
      QTemporaryDir dir;
      auto input = fixture();
      const auto benchmarkImage = qEnvironmentVariable("STA_PERF_IMAGE");
      if (!benchmarkImage.isEmpty())
        input = ImageLoader::load(benchmarkImage);
      require(!input.isNull(), "Benchmark image cannot load");
      auto path = dir.filePath("page.png");
      require(input.save(path), "Task fixture save failed");
      PageId page{ImageId(path)};
      auto filter = std::make_shared<Filter>(PageSelectionAccessor(std::make_shared<Provider>()));
      auto settings = filter->settings();
      Params params;
      params.setOutputDpi(Dpi(300, 300));
      params.setBlackOnWhite(true);
      ColorParams color;
      color.setColorMode(COLOR_GRAYSCALE);
      auto common = color.colorCommonOptions();
      common.setFillMargins(false);
      common.setFillOffcut(false);
      common.setNormalizeIllumination(false);
      color.setColorCommonOptions(common);
      params.setColorParams(color);
      settings->setParams(page, params);
      PropertySet prop;
      prop.locateOrCreate<FillColorProperty>()->setTextureSource(polygon(20, 30, 100, 130));
      ZoneSet fills;
      fills.add(Zone(SerializableSpline(polygon(300, 320, 90, 180)), prop));
      settings->setFillZones(page, fills);
      auto thumbs = std::make_shared<ThumbnailPixmapCache>(dir.filePath("thumbs"), QSize(100, 100), 10, 10);
      OutputFileNameGenerator names(std::make_shared<FileNameDisambiguator>(), dir.path(), Qt::LeftToRight);
      Ui ui;
      NullTaskStatus status;
      QJsonObject performance;
      auto render = [&](ImageViewTab tab) {
        QElapsedTimer timer;
        timer.start();
        filter->optionsWidget()->preUpdateUI(page);
        filter->optionsWidget()->tabChanged(tab);
        Task task(filter, settings, thumbs, page, names, tab, false, false);
        auto result = task.process(status, FilterData(input), QPolygonF(QRectF(input.rect())));
        double backgroundMs = timer.nsecsElapsed() / 1e6;
        timer.restart();
        result->updateUI(&ui);
        double uiMs = timer.nsecsElapsed() / 1e6;
        performance[QString("task_tab_%1_ms").arg(int(tab))] = backgroundMs;
        performance[QString("ui_tab_%1_ms").arg(int(tab))] = uiMs;
        return dynamic_cast<TabbedImageView*>(ui.image.get());
      };
      auto* output = render(TAB_OUTPUT);
      require(output && output->findChildren<FillZoneEditor*>().empty(),
              "Output browsing eagerly constructed fill editor");
      auto stored = ImageLoader::load(names.filePathFor(page));
      require(!stored.isNull(), "Output task did not write TIFF");
      auto modified = QFileInfo(names.filePathFor(page)).lastModified();
      {
        QDir caches(dir.filePath("cache/fill-edit"));
        auto files = caches.entryList({"*.tif"}, QDir::Files);
        require(files.size() == 1, "Initial output did not retain clean fill base");
        auto cache = caches.filePath(files.first());
        require(validateFillEditingCache(cache, stored.size()), "New editing base has no valid stamp");
        require(!validateFillEditingCache(cache, QSize(1, 1)), "Cache validation ignored dimensions");
        QFile record(cache + ".json");
        require(record.remove(), "Cannot remove fixture stamp");
        require(!validateFillEditingCache(cache, stored.size()), "Missing stamp accepted");
        stampFillEditingCache(cache, stored.size());
        require(validateFillEditingCache(cache, stored.size()), "Stamp migration failed");
      }
      output = render(TAB_OUTPUT);
      require(output && QFileInfo(names.filePathFor(page)).lastModified() == modified,
              "Cached Output visit rewrote TIFF");
      int reloads = 0;
      auto connection = QObject::connect(filter->optionsWidget(), &OptionsWidget::reloadRequested,
                                         filter->optionsWidget(), [&] { ++reloads; });
      auto* previousView = output->lastReadyImageView();
      require(previousView != nullptr, "No ready image view for zoom state");
      previousView->setZoomLevel(2);
      output->setCurrentTab(TAB_FILL_ZONES);
      require(reloads > 0 && filter->optionsWidget()->lastTab() == TAB_FILL_ZONES
                  && output->lastReadyImageView()->zoomLevel() == 2,
              "Lazy tab request lost reload or zoom state");
      QObject::disconnect(connection);
      auto* fill = render(TAB_FILL_ZONES);
      require(fill && !fill->findChildren<FillZoneEditor*>().empty(), "Deferred fill editor missing");
      require(ImageLoader::load(names.filePathFor(page)) == stored, "Deferred fill preparation changed saved output");

      performance["fill_first_task_plus_ui_ms"]
          = performance["task_tab_2_ms"].toDouble() + performance["ui_tab_2_ms"].toDouble();
      QDir fillCache(dir.filePath("cache/fill-edit"));
      auto entries = fillCache.entryList({"*.tif"}, QDir::Files);
      require(entries.size() == 1, "Editing base cache missing");
      const QString cachedPath = fillCache.filePath(entries.first());
      auto cacheStamp = QFileInfo(cachedPath).lastModified();
      auto* initialEditor = fill->findChild<FillZoneEditor*>();
      const auto editingBase = initialEditor->baseImage();
      require(EditorAccess::texturePreview(*initialEditor) == stored,
              "Fill editor did not reuse finished output preview");
      QElapsedTimer fillTimer;
      fillTimer.start();
      auto* revisited = render(TAB_FILL_ZONES);
      performance["fill_cached_task_plus_ui_ms"] = fillTimer.nsecsElapsed() / 1e6;
      require(QFileInfo(cachedPath).lastModified() == cacheStamp, "Unchanged Fill visit rewrote cache");
      require(revisited->findChild<FillZoneEditor*>()->baseImage() == editingBase,
              "Cached editing image changed pixels");
      ImageLoader::clearCache();
      fillTimer.restart();
      render(TAB_FILL_ZONES);
      performance["fill_disk_task_plus_ui_ms"] = fillTimer.nsecsElapsed() / 1e6;
      require(QFileInfo(cachedPath).lastModified() == cacheStamp, "Disk cache missed after decoded cache clear");
      {
        QFile broken(cachedPath);
        require(broken.open(QIODevice::WriteOnly), "Cannot corrupt test cache");
        broken.write("not a TIFF");
      }
      ImageLoader::clearCache();
      require(render(TAB_FILL_ZONES) != nullptr, "Damaged editing cache did not rebuild");
      ImageLoader::clearCache();
      require(!ImageLoader::load(cachedPath).isNull(), "Damaged cache not repaired");
      auto oldParams = settings->getParams(page);
      auto different = oldParams;
      different.setOutputDpi(Dpi(150, 150));
      settings->setParams(page, different);
      render(TAB_FILL_ZONES);
      auto changedEntries = fillCache.entryList({"*.tif"}, QDir::Files);
      require(changedEntries.size() == 1 && changedEntries.first() != entries.first(),
              "Changed DPI reused stale editing cache");
      require(ImageLoader::load(fillCache.filePath(changedEntries.first())).size() != editingBase.size(),
              "DPI cache still has old dimensions");
      settings->setParams(page, oldParams);
      render(TAB_FILL_ZONES);

      auto grayscale = settings->getParams(page);
      auto grayscaleColor = grayscale.colorParams();
      grayscaleColor.setColorMode(PAPER_GRAYSCALE);
      auto grayCommon = grayscaleColor.colorCommonOptions();
      PaperRestorationOptions grayOptions;
      grayOptions.enabled = true;
      grayCommon.setPaperRestoration(grayOptions);
      grayscaleColor.setColorCommonOptions(grayCommon);
      grayscale.setColorParams(grayscaleColor);
      settings->setParams(page, grayscale);
      settings->setFillZones(page, ZoneSet());
      // Batch output must prepare the no-fill editing base before browsing.
      for (const auto& f : fillCache.entryList({"*.tif"}, QDir::Files))
        QFile::remove(fillCache.filePath(f));
      fillCache.setPath(dir.filePath("cache/paper-base"));
      Task grayBatch(filter, settings, thumbs, page, names, TAB_OUTPUT, true, false);
      grayBatch.process(status, FilterData(input), QPolygonF(QRectF(input.rect())));
      require(fillCache.entryList({"*.tif"}, QDir::Files).size() == 1,
              "Batch grayscale output did not prepare fill editing cache");
      auto* grayTabs = render(TAB_FILL_ZONES);
      auto* grayEditor = grayTabs->findChild<FillZoneEditor*>();
      int repairReloads = 0;
      auto repairConnection
          = QObject::connect(grayEditor, &FillZoneEditor::reloadRequested, grayEditor, [&] { ++repairReloads; });
      auto repairSpline = std::make_shared<EditableSpline>(SerializableSpline(polygon(15, 20, 35, 40)));
      PropertySet whiteRepair;
      whiteRepair.locateOrCreate<FillColorProperty>()->setColor(Qt::white);
      const auto preEditOutput = ImageLoader::load(names.filePathFor(page));
      QElapsedTimer repairTimer;
      repairTimer.start();
      grayEditor->zones().addZone(repairSpline, whiteRepair);
      grayEditor->zones().commit();
      performance["grayscale_solid_commit_ms"] = repairTimer.nsecsElapsed() / 1e6;
      require(ImageLoader::load(names.filePathFor(page)) == preEditOutput,
              "Solid fill commit blocked on an output rewrite");

      waitPreview(*grayEditor);
      require(repairReloads == 0, "Solid grayscale fill commit forced a full reload");
      QObject::disconnect(repairConnection);
      require(settings->hasFillThumbnailPreview(page), "Solid edit did not retain processed thumbnail preview");
      {
        class Collector : public ThumbnailCollector {
         public:
          std::shared_ptr<ThumbnailPixmapCache> cache;
          std::unique_ptr<QGraphicsItem> item;
          void processThumbnail(std::unique_ptr<QGraphicsItem> i) override { item = std::move(i); }
          std::shared_ptr<ThumbnailPixmapCache> thumbnailCache() override { return cache; }
          QSizeF maxLogicalThumbSize() const override { return QSizeF(100, 100); }
        } collector;
        collector.cache = thumbs;
        CacheDrivenTask cached(settings, names);
        PageInfo info(page, ImageMetadata(input.size(), Dpi(300, 300)), 1, false, false);
        cached.process(info, &collector, FilterData(input).xform(), QPolygonF(QRectF(input.rect())));
        require(collector.item && !dynamic_cast<IncompleteThumbnail*>(collector.item.get()),
                "Solid edit thumbnail reverted to source/question mark");
        OutputReadinessCollector exportCheck;
        cached.process(info, &exportCheck, FilterData(input).xform(), QPolygonF(QRectF(input.rect())));
        require(exportCheck.reachedOutput && !exportCheck.current,
                "Export preflight skipped a pending fill because its thumbnail was current");
      }

      auto beforeRevisitStamp = QFileInfo(names.filePathFor(page)).lastModified();
      auto* pending = render(TAB_FILL_ZONES);
      require(pending && QFileInfo(names.filePathFor(page)).lastModified() == beforeRevisitStamp,
              "Fill revisit rewrote pending output TIFF");
      require(ImageLoader::load(names.filePathFor(page)) == preEditOutput, "Fill revisit exported deferred repairs");

      repairTimer.restart();
      render(TAB_OUTPUT);
      performance["grayscale_solid_output_task_ms"] = repairTimer.nsecsElapsed() / 1e6;
      {
        CacheDrivenTask cached(settings, names);
        PageInfo info(page, ImageMetadata(input.size(), Dpi(300, 300)), 1, false, false);
        OutputReadinessCollector ready;
        cached.process(info, &ready, FilterData(input).xform(), QPolygonF(QRectF(input.rect())));
        require(ready.reachedOutput && ready.current, "Current output failed metadata preflight");
      }
      // Verify the optimized output against the full normal generator, not merely
      // against another call to the cached fill painter.
      auto fullGrayReference = [&] {
        FilterData data(input);
        auto xf = data.xform();
        xf.postScaleToDpi(settings->getParams(page).outputDpi());
        OutputGenerator full(xf, QPolygonF(QRectF(input.rect())));
        ZoneSet pictures;
        dewarping::DistortionModel model;
        const auto current = settings->getParams(page);
        return full
            .process(status, data, pictures, settings->fillZonesForPage(page), model, current.depthPerception(),
                     nullptr, nullptr, nullptr, page, settings)
            ->toImage();
      };
      repairTimer.restart();
      auto reference = fullGrayReference();
      performance["grayscale_full_generator_ms"] = repairTimer.nsecsElapsed() / 1e6;
      require(ImageLoader::load(names.filePathFor(page)) == reference,
              "Fast grayscale repair differs from full generation");
      {
        auto* tabs = render(TAB_OUTPUT);
        auto* preview = tabs->findChild<GrayscaleTonePreview*>();
        require(preview, "Output did not retain a live tone preview");
        auto* options = filter->optionsWidget();
        auto* spin = options->findChild<QSpinBox*>("grayscaleTone");
        int reloads = 0, deliveries = 0;
        QImage visible;
        auto reload = QObject::connect(options, &OptionsWidget::reloadRequested, options, [&] { ++reloads; });
        QObject::connect(preview, &GrayscaleTonePreview::ready, preview,
                         [&](const QImage& image, const QImage&, const QImage&, int, int) {
                           visible = image;
                           ++deliveries;
                         });
        const auto exported = ImageLoader::load(names.filePathFor(page));
        const auto stamp = QFileInfo(names.filePathFor(page)).lastModified();
        auto* view = tabs->findChild<ImageView*>();
        require(view, "Output image view missing");
        view->setZoomLevel(2);
        const auto transform = view->imageToWidget();
        spin->setValue(1);
        spin->setValue(-1);
        spin->setValue(2);
        QElapsedTimer timer;
        timer.start();
        while (visible.isNull() && timer.elapsed() < 5000) {
          app.processEvents();
          QThread::msleep(1);
        }
        require(deliveries == 1 && reloads == 0, "Tone edit reloaded or delivered superseded work");
        require(visible == fullGrayReference(), "Live tone preview differs from full render");
        require(view->imageToWidget() == transform, "Tone preview moved or rescaled the page");
        require(ImageLoader::load(names.filePathFor(page)) == exported
                    && QFileInfo(names.filePathFor(page)).lastModified() == stamp,
                "Live preview rewrote exported TIFF");
        require(settings->hasToneThumbnailPreview(page), "Tone thumbnail was not marked fresh");
        class ToneCollector : public ThumbnailCollector {
         public:
          std::shared_ptr<ThumbnailPixmapCache> cache;
          std::unique_ptr<QGraphicsItem> item;
          void processThumbnail(std::unique_ptr<QGraphicsItem> i) override { item = std::move(i); }
          std::shared_ptr<ThumbnailPixmapCache> thumbnailCache() override { return cache; }
          QSizeF maxLogicalThumbSize() const override { return QSizeF(100, 100); }
        } collector;
        collector.cache = thumbs;
        CacheDrivenTask cached(settings, names);
        PageInfo info(page, ImageMetadata(input.size(), Dpi(300, 300)), 1, false, false);
        cached.process(info, &collector, FilterData(input).xform(), QPolygonF(QRectF(input.rect())));
        require(collector.item && !dynamic_cast<IncompleteThumbnail*>(collector.item.get()),
                "Tone thumbnail reverted to question mark");
        OutputReadinessCollector ready;
        cached.process(info, &ready, FilterData(input).xform(), QPolygonF(QRectF(input.rect())));
        require(ready.reachedOutput && !ready.current, "Fresh tone thumbnail hid a dirty TIFF from export preflight");
        QObject::disconnect(reload);
        spin->setValue(0);
        timer.restart();
        while (deliveries < 2 && timer.elapsed() < 5000) {
          app.processEvents();
          QThread::msleep(1);
        }
        require(deliveries == 2, "Tone reset did not finish");
        require(visible == exported, "Tone reset accumulated previous edits");
      }

      render(TAB_FILL_ZONES);
      auto processedStamp = QFileInfo(names.filePathFor(page)).lastModified();
      const auto repairCacheFiles = fillCache.entryList({"*.tif"}, QDir::Files);
      require(repairCacheFiles.size() == 1, "Grayscale repair editing cache missing");
      const auto repairCachePath = fillCache.filePath(repairCacheFiles.first());
      const auto repairCacheStamp = QFileInfo(repairCachePath).lastModified();
      {
        auto before = settings->getParams(page);
        QImage paper(input.size(), QImage::Format_RGB32);
        paper.fill(QColor(210, 180, 140));
        auto paperPath = dir.filePath("paper.png");
        require(paper.save(paperPath), "Cannot save paper fixture");
        auto withPaper = before;
        auto colors = withPaper.colorParams();
        auto common = colors.colorCommonOptions();
        auto texture = common.paperTexture();
        texture.enabled = true;
        texture.first = paperPath;
        texture.opacity = 89;
        common.setPaperTexture(texture);
        colors.setColorCommonOptions(common);
        withPaper.setColorParams(colors);
        settings->setParams(page, withPaper);
        render(TAB_OUTPUT);
        require(QFileInfo(repairCachePath).lastModified() == repairCacheStamp,
                "Enabling background replaced grayscale base");
        require(ImageLoader::load(names.filePathFor(page)) == blendPaperTexture(reference, paper, 89),
                "Cached background differs from fresh composition");
        auto* paperTabs = render(TAB_FILL_ZONES);
        require(paperTabs->findChild<FillZoneEditor*>()->baseImage()
                    == blendPaperTexture(ImageLoader::load(repairCachePath), paper, 89),
                "Background editing base differs from cached clean composition");
        texture.opacity = 70;
        common.setPaperTexture(texture);
        colors.setColorCommonOptions(common);
        withPaper.setColorParams(colors);
        settings->setParams(page, withPaper);
        render(TAB_OUTPUT);
        require(QFileInfo(repairCachePath).lastModified() == repairCacheStamp,
                "Opacity change replaced grayscale base");
        require(ImageLoader::load(names.filePathFor(page)) == blendPaperTexture(reference, paper, 70),
                "Opacity change produced wrong pixels");
        settings->setParams(page, before);
        render(TAB_OUTPUT);
        processedStamp = QFileInfo(names.filePathFor(page)).lastModified();
      }

      {
        auto secondPath = dir.filePath("second.png");
        require(input.save(secondPath), "Second page fixture failed");
        PageId second{ImageId(secondPath)};
        settings->setParams(second, grayscale);
        filter->optionsWidget()->preUpdateUI(second);
        Task secondTask(filter, settings, thumbs, second, names, TAB_FILL_ZONES, false, false);
        secondTask.process(status, FilterData(input), QPolygonF(QRectF(input.rect())))->updateUI(&ui);
      }
      render(TAB_FILL_ZONES);
      require(QFileInfo(names.filePathFor(page)).lastModified() == processedStamp,
              "Returning after grayscale edit rewrote output");
      require(QFileInfo(repairCachePath).lastModified() == repairCacheStamp,
              "Returning after grayscale edit rebuilt editing cache");
      // Moving / deleting repairs must reveal the cached original pixels.
      ZoneSet moved;
      PropertySet grayRepair;
      grayRepair.locateOrCreate<FillColorProperty>()->setColor(QColor(180, 180, 180));
      moved.add(Zone(SerializableSpline(polygon(80, 100, 65, 75)), grayRepair));
      moved.add(Zone(SerializableSpline(polygon(95, 125, 25, 20)), whiteRepair));
      settings->setFillZones(page, moved);
      render(TAB_OUTPUT);
      require(ImageLoader::load(names.filePathFor(page)) == fullGrayReference(),
              "Moved/overlapping solid repairs retain stale pixels");
      settings->setFillZones(page, ZoneSet());
      render(TAB_OUTPUT);
      require(ImageLoader::load(names.filePathFor(page)) == fullGrayReference(),
              "Deleting repairs left filled pixels behind");
      // A changed conversion must never reuse the old no-fill base.
      auto changedGray = settings->getParams(page);
      auto changedColor = changedGray.colorParams();
      auto changedCommon = changedColor.colorCommonOptions();
      auto changedPaper = changedCommon.paperRestoration();
      changedPaper.whitePoint = 225;
      changedCommon.setPaperRestoration(changedPaper);
      changedColor.setColorCommonOptions(changedCommon);
      changedGray.setColorParams(changedColor);
      settings->setParams(page, changedGray);
      render(TAB_FILL_ZONES);
      require(ImageLoader::load(names.filePathFor(page)) == fullGrayReference(),
              "White point reused stale grayscale base");
      settings->setParams(page, oldParams);
      settings->setFillZones(page, fills);
      render(TAB_OUTPUT);
      require(render(TAB_DEWARPING) != nullptr && render(TAB_PICTURE_ZONES) != nullptr
                  && render(TAB_DESPECKLING) != nullptr,
              "Deferred tab failed");
      if (!benchmarkImage.isEmpty()) {
        ImageLoader::clearCache();
        QElapsedTimer timer;
        timer.start();
        auto decoded = ImageLoader::load(benchmarkImage);
        performance["source_first_decode_ms"] = timer.nsecsElapsed() / 1e6;
        timer.restart();
        for (int i = 0; i < 20; ++i) {
          auto reused = ImageLoader::load(benchmarkImage);
          require(reused.constBits() == decoded.constBits(), "Warm cache did not reuse image");
        }
        performance["source_cached_read_ms"] = timer.nsecsElapsed() / 1e6 / 20;
        timer.restart();
        auto prepared = ImageLoader::loadForProcessing(ImageId(benchmarkImage), Dpi(300, 300));
        FilterData firstPrepared(prepared);
        performance["prepared_first_ms"] = timer.nsecsElapsed() / 1e6;
        timer.restart();
        for (int i = 0; i < 20; ++i) {
          auto reused = ImageLoader::loadForProcessing(ImageId(benchmarkImage), Dpi(300, 300));
          FilterData data(reused);
          require(data.grayImage() == firstPrepared.grayImage(), "Prepared benchmark changed pixels");
        }
        performance["prepared_cached_ms"] = timer.nsecsElapsed() / 1e6 / 20;
        timer.restart();
        for (int i = 0; i < 20; ++i) {
          auto converted = decoded.convertToFormat(QImage::Format_RGB32);
          const Dpm dpm(Dpi(300, 300));
          if (converted.dotsPerMeterX() != dpm.horizontal())
            converted.setDotsPerMeterX(dpm.horizontal());
          if (converted.dotsPerMeterY() != dpm.vertical())
            converted.setDotsPerMeterY(dpm.vertical());
          imageproc::GrayImage gray(converted);
          require(!gray.isNull(), "Uncached preparation failed");
        }
        performance["uncached_preparation_ms"] = timer.nsecsElapsed() / 1e6 / 20;
        std::vector<double> total;
        for (int i = 0; i < 5; ++i) {
          timer.restart();
          require(render(TAB_OUTPUT) != nullptr, "Cached output revisit failed");
          total.push_back(timer.nsecsElapsed() / 1e6);
        }
        std::sort(total.begin(), total.end());
        performance["cached_task_plus_ui_median_ms"] = total[2];
        performance["width"] = input.width();
        performance["height"] = input.height();
        performance["note"]
            = "Offscreen native Output Task and UI; excludes upstream stages, screen presentation, and source "
              "decoding. Not a complete application navigation benchmark.";
        QFile report(qEnvironmentVariable("STA_OUTPUT_BENCHMARK_JSON"));
        require(report.open(QIODevice::WriteOnly), "Cannot write benchmark report");
        report.write(QJsonDocument(performance).toJson());
        std::cout << "BENCHMARK " << QJsonDocument(performance).toJson(QJsonDocument::Compact).constData() << "\n";
      }
    }
    // Prepared-source caching must preserve the processing pixels and project DPI.
    {
      QTemporaryDir dir;
      const auto path = dir.filePath("prepared.png");
      auto source = fixture();
      require(source.save(path), "Prepared fixture save failed");
      ImageId id(path);
      auto raw = ImageLoader::load(id);
      auto expected = raw.convertToFormat(QImage::Format_RGB32);
      const Dpm dpm(Dpi(600, 600));
      expected.setDotsPerMeterX(dpm.horizontal());
      expected.setDotsPerMeterY(dpm.vertical());
      auto prepared = ImageLoader::loadForProcessing(id, Dpi(600, 600));
      auto reused = ImageLoader::loadForProcessing(id, Dpi(600, 600));
      require(prepared == expected && prepared.constBits() == reused.constBits(),
              "Prepared pixels/DPI or reuse changed");
      FilterData first(prepared), second(reused);
      require(first.grayImage() == imageproc::GrayImage(prepared), "Cached grayscale changed pixels");
      require(first.grayImage().toQImage().constBits() == second.grayImage().toQImage().constBits(),
              "Grayscale not reused");
      auto otherDpi = ImageLoader::loadForProcessing(id, Dpi(300, 300));
      require(otherDpi.dotsPerMeterX() != prepared.dotsPerMeterX(), "Project DPI reused incorrectly");
      auto edited = prepared;
      edited.fill(Qt::blue);
      FilterData changed(edited);
      require(changed.grayImage() != first.grayImage(), "Grayscale reused after pixel edit");
      auto isolated = first.grayImage();
      isolated.fill(0);
      require(FilterData(prepared).grayImage() == first.grayImage(), "Caller mutated cached grayscale");
      source.fill(Qt::red);
      require(source.save(path), "Prepared rewrite failed");
      ImageLoader::invalidate(path);
      require(ImageLoader::loadForProcessing(id, Dpi(600, 600)).pixelColor(0, 0) == Qt::red,
              "Prepared cache survived source invalidation");
      ImageLoader::clearCache();
      const auto outputPath = dir.filePath("next-output.png");
      require(source.save(outputPath), "Prefetch output fixture failed");
      const auto finishedBefore = ImageLoader::prefetchFinishedCount();
      const auto skippedBefore = ImageLoader::prefetchSkippedCount();
      ImageLoader::prefetch(id, Dpi(600, 600), outputPath);
      QElapsedTimer wait;
      wait.start();
      while (wait.elapsed() < 3000) {
        if (ImageLoader::prefetchFinishedCount() > finishedBefore
            || ImageLoader::prefetchSkippedCount() > skippedBefore)
          break;
        QThread::msleep(5);
      }
      const bool prefetchFinished = ImageLoader::prefetchFinishedCount() > finishedBefore;
      require(prefetchFinished || ImageLoader::prefetchSkippedCount() > skippedBefore,
              "Prefetch did not complete or skip for memory pressure");
      if (prefetchFinished) {
        auto nextPrepared = ImageLoader::loadForProcessing(id, Dpi(600, 600));
        require(nextPrepared.pixelColor(0, 0) == Qt::red, "Prefetch returned wrong source");
        // A decoded-cache hit reads nothing from disk, so the physical read counter stays put.
        const auto readsBefore = ImageLoader::physicalReadCount();
        require(ImageLoader::load(outputPath).pixelColor(0, 0) == Qt::red, "Prefetch returned wrong output");
        require(ImageLoader::physicalReadCount() == readsBefore, "Prefetch did not warm output cache");
      }
      ImageLoader::cancelPrefetch();
      ImageLoader::clearCache();
      QFile::remove(path);
      require(ImageLoader::loadForProcessing(id, Dpi(600, 600)).isNull(), "Prepared cache survived deleted source");
    }

    // Analytic feather fixture: a lighter donor over darker existing paper.
    QImage tone(220, 240, QImage::Format_RGB32);
    tone.fill(QColor(100, 90, 80));
    {
      QPainter p(&tone);
      p.fillRect(QRect(20, 20, 50, 50), QColor(200, 180, 150));
    }
    auto region = polygon(120, 100, 40, 80), donor = polygon(20, 20, 50, 50);
    QImage hard = tone, soft = tone;
    applyTextureFill(hard, tone, region, donor, 1, {}, 0, 10);
    applyTextureFill(soft, tone, region, donor, 1, {}, 2, 10);
    require(qRed(soft.pixel(140, 140)) == 200, "Feather left original damage inside the core");
    require(soft.pixel(95, 140) == tone.pixel(95, 140), "Feather changed pixels beyond its band");
    require(qRed(soft.pixel(110, 140)) > 120 && qRed(soft.pixel(110, 140)) < 180, "Feather band is not blended");
    int previousTone = 100;
    for (int x = 100; x < 120; ++x) {
      int value = qRed(soft.pixel(x, 140));
      require(value >= previousTone, "Feather transition is not monotonic");
      previousTone = value;
    }
    QImage high = tone;
    applyTextureFill(high, tone, region, donor, 1, {}, 2, 20);
    require(qRed(high.pixel(90, 140)) > 100, "Feather did not scale with output resolution");
    require(hard.pixel(110, 140) == tone.pixel(110, 140), "Zero feather unexpectedly extends the zone");
    QImage input = fixture();
    const auto target = polygon(300, 320, 90, 180), sample = polygon(20, 30, 100, 130);
    QImage first = input;
    applyTextureFill(first, input, target, sample, 1);
    QImage again = input;
    applyTextureFill(again, input, target, sample, 1);
    require(first == again, "Texture is nondeterministic");
    QImage repeated = first;
    applyTextureFill(repeated, first, target, sample, 1);
    require(repeated == first, "Repeated preview/export changed the texture boundary");
    int callbacks = 0;
    bool stopped = false;
    try {
      auto b = input;
      applyTextureFill(b, input, target, sample, 1, [&] {
        if (++callbacks == 3)
          throw std::runtime_error("cancelled during synthesis");
      });
    } catch (const std::runtime_error&) {
      stopped = true;
    }
    require(stopped && callbacks == 3, "Cancellation during quilting ignored");
    QImage other = input;
    applyTextureFill(other, input, target, sample, 2);
    require(first != other, "Regenerate does not change the texture");
    int changed = 0;
    for (int y = 0; y < input.height(); ++y)
      for (int x = 0; x < input.width(); ++x) {
        bool inside = target.containsPoint(QPointF(x + .5, y + .5), Qt::WindingFill);
        if (!inside)
          require(first.pixel(x, y) == input.pixel(x, y), "Pixels outside fill zone changed");
        else
          changed += first.pixel(x, y) != input.pixel(x, y);
      }
    require(changed > 10000, "Fill did not replace the damaged area");
    require(qRed(first.pixel(345, 400)) < 240, "White damage remains in fill interior");
    auto self = input;
    applyTextureFill(self, input, sample, sample, 1);
    require(!self.isNull(), "Immutable donor underneath target rejected");
    bool invalid = false;
    invalid = false;
    try {
      auto b = input;
      applyTextureFill(b, input, target, polygon(-10, 20, 50, 50), 1);
    } catch (const std::runtime_error&) {
      invalid = true;
    }
    require(invalid, "Outside sample accepted");
    invalid = false;
    try {
      auto b = input;
      applyTextureFill(b, input, target, sample, 1, [] { throw std::runtime_error("cancelled"); });
    } catch (const std::runtime_error&) {
      invalid = true;
    }
    require(invalid, "Cancellation callback ignored");
    imageproc::GrayImage gray(input);
    QImage grayFill = gray;
    applyTextureFill(grayFill, gray, target, sample, 1);
    require(grayFill.format() == QImage::Format_Indexed8 && grayFill.allGray(), "Grayscale format changed");
    FillColorProperty property;
    property.setTextureSource(sample);
    property.setTextureFeatherMM(3.5);
    property.regenerateTexture();
    QDomDocument doc;
    PropertySet props;
    *props.locateOrCreate<FillColorProperty>() = property;
    auto xml = props.toXml(doc, "properties");
    FillZonePropFactory factory;
    PropertySet loaded(xml, factory);
    require(FillZoneComparator::equal(props, loaded), "Project texture properties lost on XML roundtrip");
    require(loaded.locateOrDefault<FillColorProperty>()->textureFeatherMM() == 3.5,
            "Feather width lost on XML roundtrip");
    loaded.locateOrCreate<FillColorProperty>()->setTextureFeatherMM(4.5);
    require(!FillZoneComparator::equal(props, loaded), "Feather changes do not invalidate output");
    loaded = props;
    ZoneSet feathered;
    feathered.add(Zone(SerializableSpline(target), props));
    require(!textureFillCacheSignature(feathered).isEmpty() && textureFillCacheSignature(ZoneSet()).isEmpty(),
            "Texture algorithm migration changes unrelated caches");
    auto changedSource = sample;
    changedSource[0] += QPointF(1, 1);
    loaded.locateOrCreate<FillColorProperty>()->setTextureSource(changedSource);
    require(!FillZoneComparator::equal(props, loaded), "Source changes do not invalidate cache");
    loaded = props;
    loaded.locateOrCreate<FillColorProperty>()->regenerateTexture();
    require(!FillZoneComparator::equal(props, loaded), "Seed changes do not invalidate cache");
    loaded = props;
    loaded.locateOrCreate<FillColorProperty>()->setColor(Qt::red);
    require(!loaded.locateOrDefault<FillColorProperty>()->textureEnabled(), "Pick color does not restore solid fill");
    {
      auto donors = findMarginTextureSources(input, polygon(0, 0, 420, 540));
      require(!donors.empty() && donors.size() <= 6, "Invalid automatic pool size");
      double area = 0;
      for (const auto& donor : donors)
        area += donor.boundingRect().width() * donor.boundingRect().height();
      auto smallDonors = findMarginTextureSources(input, polygon(0, 0, 12, 12));
      double smallArea = 0;
      for (auto d : smallDonors)
        smallArea += d.boundingRect().width() * d.boundingRect().height();
      require(area > smallArea * 1.5, "Large repairs did not receive more donor variety");
      QImage narrow(800, 1000, QImage::Format_RGB32);
      narrow.fill(QColor(210, 180, 140));
      {
        QPainter p(&narrow);
        p.fillRect(QRect(70, 0, 730, 1000), Qt::black);
      }
      {
        // Offcut is flat and even paper-coloured, which a search for even paper would like best.
        // With the missing-paper mask it must never be sampled, not even partly.
        QImage page(800, 1000, QImage::Format_RGB32);
        std::mt19937 grain(3);
        for (int y = 0; y < page.height(); ++y)
          for (int x = 0; x < page.width(); ++x) {
            int v = int(grain() % 13) - 6;
            page.setPixel(x, y, qRgb(210 + v, 180 + v, 140 + v));
          }
        QImage missing(page.size(), QImage::Format_Grayscale8);
        missing.fill(0);
        {
          QPainter p(&page);
          p.fillRect(QRect(0, 0, 90, 1000), QColor(210, 180, 140));
          p.fillRect(QRect(200, 100, 400, 800), Qt::black);
        }
        {
          QPainter p(&missing);
          p.fillRect(QRect(0, 0, 90, 1000), Qt::white);
        }
        auto donors = findMarginTextureSources(page, polygon(0, 0, 800, 1000), 10, {}, missing);
        require(!donors.empty(), "No paper found beside offcut");
        for (const auto& donor : donors)
          require(donor.boundingRect().left() >= 90, "Automatic texture sampled the offcut");
      }
      {
        // Tanned margins around lighter paper (Frontier Stories page-023): a margin zone must get
        // margin-coloured samples, not the big blank area in the middle of the page.
        QImage tanned(800, 1000, QImage::Format_RGB32);
        std::mt19937 grain(41);
        for (int y = 0; y < tanned.height(); ++y)
          for (int x = 0; x < tanned.width(); ++x) {
            const int v = int(grain() % 9) - 4;
            const bool inner = x >= 150 && x < 650 && y >= 150 && y < 850;
            tanned.setPixel(x, y, inner ? qRgb(242 + v, 200 + v, 165 + v) : qRgb(225 + v, 160 + v, 120 + v));
          }
        {
          QPainter p(&tanned);
          p.setPen(QColor(40, 30, 25));
          for (int y = 170; y < 420; y += 14)
            p.drawLine(170, y, 630, y);
        }
        auto margin = findMarginTextureSources(tanned, polygon(0, 0, 140, 1000), 10);
        require(!margin.empty(), "No sample for a tanned margin");
        for (const auto& donor : margin) {
          const auto r = donor.boundingRect().toAlignedRect().intersected(tanned.rect());
          double green = 0;
          int n = 0;
          for (int y = r.top(); y <= r.bottom(); y += 2)
            for (int x = r.left(); x <= r.right(); x += 2) {
              green += qGreen(tanned.pixel(x, y));
              ++n;
            }
          require(std::abs(green / n - 160) <= 8,
                  "Automatic sample for a tanned margin came from the lighter middle of the page");
        }
      }
      auto strips = findMarginTextureSources(narrow, polygon(0, 0, 800, 1000), 10);
      require(strips.front().boundingRect().height() > strips.front().boundingRect().width() * 2,
              "Narrow clean margin was not used as a rectangular donor");
      QImage islands(800, 1000, QImage::Format_RGB32);
      islands.fill(Qt::black);
      {
        QPainter p(&islands);
        for (int y = 0; y < 5; ++y)
          for (int x = 0; x < 4; ++x)
            p.fillRect(QRect(20 + x * 190, 20 + y * 190, 100, 100), QColor(210, 180, 140));
      }
      auto pool = findMarginTextureSources(islands, polygon(0, 0, 800, 1000), 10);
      require(pool.size() > 1, "Fragmented clean paper did not produce multiple donors");
      require(pool == findMarginTextureSources(islands, polygon(0, 0, 800, 1000), 10),
              "Automatic pool search is not deterministic");
      // Thin native print is diluted by reduction, but cannot enter a verified sample.
      QImage fine(2400, 3000, QImage::Format_RGB32);
      fine.fill(QColor(210, 180, 140));
      {
        QPainter p(&fine);
        p.setPen(QColor(150, 120, 80));
        for (int y = 0; y < 2100; y += 25)
          p.drawLine(0, y, 2399, y);
      }
      auto verified = findMarginTextureSources(fine, polygon(0, 0, 2400, 3000), 20);
      for (auto donor : verified) {
        auto r = donor.boundingRect().toAlignedRect().intersected(fine.rect());
        for (int y = r.top(); y <= r.bottom(); ++y)
          for (int x = r.left(); x <= r.right(); ++x)
            require(fine.pixelColor(x, y) == QColor(210, 180, 140), "Native print leaked into an automatic donor");
      }
      int checks = 0;
      bool cancelled = false;
      try {
        findMarginTextureSources(fine, target, 20, [&] {
          if (++checks == 8)
            throw std::runtime_error("cancelled");
        });
      } catch (const std::runtime_error&) {
        cancelled = true;
      }
      require(cancelled && checks == 8, "Sampling ignored cooperative cancellation");
      PropertySet multi;
      multi.locateOrCreate<FillColorProperty>()->setTextureSources({sample, polygon(150, 220, 70, 80)});
      multi.locateOrCreate<FillColorProperty>()->setTextureFeatherMM(0);
      PropertySet restored(multi.toXml(doc, "properties"), factory);
      require(FillZoneComparator::equal(multi, restored), "Source pool lost in project XML");
      restored.locateOrCreate<FillColorProperty>()->setTextureSources({sample, polygon(150, 220, 72, 80)});
      require(!FillZoneComparator::equal(multi, restored), "Pool edits do not invalidate cached output");
      auto extras = multi.locateOrDefault<FillColorProperty>()->extraTextureSources();
      QImage a = input, b = input;
      applyTextureFill(a, input, target, sample, 9, {}, 0, 0, QImage(), QImage(), false, extras);
      applyTextureFill(b, input, target, sample, 9, {}, 0, 0, QImage(), QImage(), false, extras);
      require(a == b, "Multi-source synthesis is not deterministic");
      QImage preview = input;
      applyTextureFillPreview(preview, input, target, sample, 9, {}, 0, 0, QImage(), QImage(), extras);
      require(preview == a, "Pool preview and export differ");
      ZoneSet poolZones;
      poolZones.add(Zone(SerializableSpline(target), multi));
      auto merged = renderFillZonesToSource(input, poolZones);
      QImage expected = input;
      applyTextureFill(expected, input, target, sample, 1, {}, 0, 0, QImage(), QImage(), false, extras);
      require(merged == expected, "Source merge ignored donor pool");
      if (qEnvironmentVariableIsSet("STA_SAMPLING_REPORT")) {
        QJsonObject report{{"large_donor_pixels", area},
                           {"small_donor_pixels", smallArea},
                           {"narrow_donor_width", strips.front().boundingRect().width()},
                           {"narrow_donor_height", strips.front().boundingRect().height()},
                           {"island_pool_regions", int(pool.size())},
                           {"full_resolution_validation", true},
                           {"deterministic", true},
                           {"preview_export_equal", true}};
        QFile file(qEnvironmentVariable("STA_SAMPLING_REPORT"));
        require(file.open(QIODevice::WriteOnly), "Cannot write sampling report");
        file.write(QJsonDocument(report).toJson());
      }
    }
    {
      // Equal grain on very different donor tones must not become a patchwork.
      QImage paper(600, 400, QImage::Format_RGB32);
      paper.fill(QColor(200, 165, 125));
      for (int y = 20; y < 140; ++y)
        for (int x = 20; x < 140; ++x) {
          int grain = (x / 4 + y / 4) % 2 ? 5 : -5;
          paper.setPixel(x, y, qRgb(180 + grain, 145 + grain, 105 + grain));
          paper.setPixel(x + 160, y, qRgb(220 + grain, 185 + grain, 145 + grain));
        }
      auto donor = polygon(20, 20, 120, 120), repair = polygon(330, 40, 240, 320);
      std::vector<QPolygonF> extra{polygon(180, 20, 120, 120)};
      auto output = paper;
      applyTextureFill(output, paper, repair, donor, 8, {}, 0, 300. / 25.4, QImage(), QImage(), false, extra, true);
      double total = 0, squared = 0;
      int count = 0;
      for (int y = 45; y < 355; ++y)
        for (int x = 335; x < 565; ++x) {
          int v = qRed(output.pixel(x, y));
          total += v;
          squared += v * v;
          ++count;
          require(std::abs(v - 180) <= 6, "Donor colour differences survived grain normalization");
        }
      const double variance = squared / count - total / count * total / count;
      require(variance > 5, "Grain normalization blurred away paper grain");
      auto preview = paper;
      applyTextureFillPreview(preview, paper, repair, donor, 8, {}, 0, 300. / 25.4, QImage(), QImage(), extra, true);
      require(preview == output, "Normalized preview/export differ");
      {
        // Full texture from donors of different tones keeps the first donor's tone (and so the
        // page tone after matching); before, a darker extra donor darkened the whole repair.
        auto full = paper;
        applyTextureFill(full, paper, repair, donor, 8, {}, 0, 300. / 25.4, QImage(), QImage(), false, extra, false);
        double sum = 0, sq = 0;
        int n = 0;
        for (int y = 45; y < 355; ++y)
          for (int x = 335; x < 565; ++x) {
            int v = qRed(full.pixel(x, y));
            sum += v;
            sq += v * v;
            ++n;
          }
        require(std::abs(sum / n - 180) <= 2, "Full texture took its tone from an extra donor");
        require(sq / n - (sum / n) * (sum / n) > 5, "Full texture lost the donor grain");
      }
      {
        // A torn corner shows the white scanner lid, with a light rim of torn fibres. On tinted
        // paper neither may lighten the repair: the corner must get the tone of the paper around it.
        QImage torn(600, 400, QImage::Format_RGB32);
        std::mt19937 grain(9);
        for (int y = 0; y < torn.height(); ++y)
          for (int x = 0; x < torn.width(); ++x) {
            int v = int(grain() % 11) - 5;
            torn.setPixel(x, y, qRgb(212 + v, 158 + v, 128 + v));
          }
        {
          QPainter p(&torn);
          p.setPen(Qt::NoPen);
          p.setBrush(QColor(236, 214, 200));
          p.drawPolygon(QPolygonF{QPointF(440, 0), QPointF(600, 0), QPointF(600, 160)});
          p.setBrush(Qt::white);
          p.drawPolygon(QPolygonF{QPointF(470, 0), QPointF(600, 0), QPointF(600, 130)});
        }
        auto repaired = torn;
        applyTextureFill(repaired, torn, polygon(380, 0, 220, 220), polygon(20, 200, 150, 150), 3, {}, 2, 300. / 25.4,
                         QImage(), QImage(), false, {}, false);
        double green = 0;
        int n = 0;
        for (int y = 5; y < 60; ++y)
          for (int x = 540; x < 595; ++x) {
            green += qGreen(repaired.pixel(x, y));
            ++n;
          }
        require(std::abs(green / n - 158) <= 6, "Missing paper made the texture repair too light");
      }
      {
        // A zone over a tanned page edge takes the tone of the paper around it, not of the tanned
        // edge it covers (Frontier Stories page-027). A grey picture beside a zone passes the
        // brightness test but is not paper, so it must not grey the repair (Big-Book page-017).
        QImage page(600, 500, QImage::Format_RGB32);
        std::mt19937 grain(31);
        for (int y = 0; y < page.height(); ++y)
          for (int x = 0; x < page.width(); ++x) {
            const int v = int(grain() % 11) - 5;
            if (x < 40)
              page.setPixel(x, y, qRgb(200 + v, 130 + v, 95 + v));
            else if (x >= 330 && x < 430)
              page.setPixel(x, y, qRgb(180 + v, 160 + v, 150 + v));
            else
              page.setPixel(x, y, qRgb(212 + v, 158 + v, 128 + v));
          }
        auto edge = page;
        applyTextureFill(edge, page, polygon(0, 0, 90, 500), polygon(120, 150, 150, 150), 4, {}, 2, 300. / 25.4);
        double green = 0;
        int n = 0;
        for (int y = 150; y < 350; ++y)
          for (int x = 5; x < 30; ++x) {
            green += qGreen(edge.pixel(x, y));
            ++n;
          }
        require(std::abs(green / n - 158) <= 6, "Texture repair copied the tanned page edge it covers");
        auto beside = page;
        applyTextureFill(beside, page, polygon(430, 60, 120, 380), polygon(120, 150, 150, 150), 4, {}, 2, 300. / 25.4);
        double red = 0;
        n = 0;
        for (int y = 150; y < 350; ++y)
          for (int x = 435; x < 470; ++x) {
            red += qRed(beside.pixel(x, y));
            ++n;
          }
        require(std::abs(red / n - 212) <= 6, "Grey picture beside the zone greyed the texture repair");
      }
      {
        // A small repair over a speck, with a sample from darker, tanned paper elsewhere (inherited
        // from an earlier zone): it takes the tone of the paper around it, with no darker disc
        // or grey patch (Frontier Stories page-023).
        QImage page(600, 500, QImage::Format_RGB32);
        std::mt19937 grain(53);
        for (int y = 0; y < page.height(); ++y)
          for (int x = 0; x < page.width(); ++x) {
            const int v = int(grain() % 9) - 4;
            page.setPixel(x, y, y < 80 ? qRgb(220 + v, 149 + v, 106 + v) : qRgb(250 + v, 204 + v, 168 + v));
          }
        {
          QPainter p(&page);
          p.setPen(Qt::NoPen);
          p.setBrush(QColor(60, 40, 30));
          p.drawEllipse(QRectF(355, 295, 12, 9));
        }
        for (const double featherMM : {2., .5}) {
          auto repaired = page;
          applyTextureFill(repaired, page, polygon(350, 286, 23, 28), polygon(400, 20, 94, 42), 2, {}, featherMM,
                           300. / 25.4);
          auto meanGreen = [&](QRect r) {
            double g = 0;
            int n = 0;
            for (int y = r.top(); y <= r.bottom(); ++y)
              for (int x = r.left(); x <= r.right(); ++x) {
                g += qGreen(repaired.pixel(x, y));
                ++n;
              }
            return g / n;
          };
          require(std::abs(meanGreen(QRect(352, 288, 19, 24)) - 204) <= 8,
                  "Small repair kept the tone of a sample from other paper");
          require(std::abs(meanGreen(QRect(330, 266, 63, 68)) - 204) <= 5, "Small repair left a darker disc around it");
        }
      }
      {
        // A sample with show-through (grey rows of ghost text) and a stray printed mark must give
        // plain paper: no dark marks, no rows, but still grain.
        // Paper grain with some mottling (a few levels over ~1 mm), as on real pulp.
        QImage plain(620, 420, QImage::Format_RGB32);
        std::mt19937 grain(21);
        for (int y = 0; y < plain.height(); ++y)
          for (int x = 0; x < plain.width(); ++x) {
            int v = int(grain() % 11) - 5 + int(3 * std::sin(x * .45) * std::cos(y * .4));
            plain.setPixel(x, y, qRgb(212 + v, 158 + v, 128 + v));
          }
        QImage page = plain;
        for (int y = 20; y < 220; ++y)
          if ((y - 20) % 30 < 8)
            for (int x = 20; x < 320; ++x)
              if ((x / 7) % 3) {
                QColor c = page.pixelColor(x, y);
                page.setPixel(x, y, qRgb(c.red() * 3 / 4 + 40, c.green() * 3 / 4 + 38, c.blue() * 3 / 4 + 38));
              }
        {
          QPainter p(&page);
          p.setPen(Qt::NoPen);
          p.setBrush(QColor(40, 35, 30));
          p.drawEllipse(QRectF(290, 190, 14, 18));
        }
        struct Stats {
          double mean, var, rowSd, darkest;
        };
        auto fillStats = [&](const QImage& from) {
          auto repaired = from;
          applyTextureFill(repaired, from, polygon(360, 20, 240, 380), polygon(20, 20, 300, 200), 5, {}, 0, 300. / 25.4,
                           QImage(), QImage(), false, {}, false);
          double total = 0, squared = 0, darkest = 255;
          int count = 0;
          std::vector<double> rows;
          for (int y = 30; y < 390; ++y) {
            double row = 0;
            for (int x = 370; x < 590; ++x) {
              double l = qGray(repaired.pixel(x, y));
              row += l;
              total += l;
              squared += l * l;
              darkest = std::min(darkest, l);
              ++count;
            }
            rows.push_back(row / 220);
          }
          const double mean = total / count;
          double rowVar = 0;
          for (double r : rows)
            rowVar += (r - mean) * (r - mean);
          rowVar /= rows.size();
          return Stats{mean, squared / count - mean * mean - rowVar, std::sqrt(rowVar), darkest};
        };
        const auto reference = fillStats(plain), cleaned = fillStats(page);
        require(cleaned.darkest > cleaned.mean - 40, "A printed mark in the sample was copied into the texture");
        require(cleaned.rowSd < 0.6, "Show-through rows in the sample were copied as bands");
        require(cleaned.var > .75 * reference.var, "Cleaning the sample removed the paper grain");
      }
      PropertySet normalized;
      auto prop = normalized.locateOrCreate<FillColorProperty>();
      prop->setTextureSources({donor, extra.front()});
      prop->setTextureGrainOnly(true);
      prop->setTextureFeatherMM(0);
      PropertySet restored(normalized.toXml(doc, "properties"), factory);
      require(FillZoneComparator::equal(normalized, restored)
                  && restored.locateOrDefault<FillColorProperty>()->textureGrainOnly(),
              "Grain version lost on project roundtrip");
      restored.locateOrCreate<FillColorProperty>()->setTextureGrainOnly(false);
      require(!FillZoneComparator::equal(normalized, restored), "Grain version did not invalidate output");
      auto saved = normalized.locateOrCreate<FillColorProperty>();
      saved->setTextureSource(donor);
      require(!saved->textureGrainOnly() && saved->extraTextureSources().empty(),
              "Manual donor selection retained automatic normalization");
      ZoneSet merged;
      merged.add(Zone(SerializableSpline(repair), normalized));
      normalized.locateOrCreate<FillColorProperty>()->setTextureSources({donor, extra.front()});
      normalized.locateOrCreate<FillColorProperty>()->setTextureGrainOnly(true);
      merged = ZoneSet();
      merged.add(Zone(SerializableSpline(repair), normalized));
      auto reference = paper;
      applyTextureFill(reference, paper, repair, donor, 1, {}, 0, 0, QImage(), QImage(), false, extra, true);
      require(renderFillZonesToSource(paper, merged) == reference, "Merged automatic texture ignored normalization");
    }
    auto settings = std::make_shared<Settings>();
    PageId page(ImageId("texture-fill-fixture.tif"));
    Params params;
    params.setOutputDpi(Dpi(300, 300));
    params.setBlackOnWhite(true);
    ColorParams colors;
    colors.setColorMode(COLOR_GRAYSCALE);
    auto common = colors.colorCommonOptions();
    common.setFillMargins(false);
    common.setFillOffcut(false);
    common.setNormalizeIllumination(false);
    colors.setColorCommonOptions(common);
    params.setColorParams(colors);
    settings->setParams(page, params);
    settings->setBlackOnWhite(page, true);
    ZoneSet fills;
    fills.add(Zone(SerializableSpline(target), props));
    settings->setFillZones(page, fills);
    auto generate = [&](bool dewarp, int dpi, QImage* captured = nullptr) {
      FilterData data(input);
      Params saved = params;
      saved.setOutputDpi(Dpi(dpi, dpi));
      settings->setParams(page, saved);
      ImageTransformation xform(data.xform());
      xform.postScaleToDpi(Dpi(dpi, dpi));
      OutputGenerator generator(xform, xform.transform().map(QPolygonF(QRectF(input.rect()))));
      ZoneSet pictures;
      dewarping::DistortionModel distortion;
      NullTaskStatus status;
      if (dewarp) {
        distortion.setTopCurve(dewarping::Curve(std::vector<QPointF>{{0, 0}, {420, 0}}));
        distortion.setBottomCurve(dewarping::Curve(std::vector<QPointF>{{0, 540}, {420, 540}}));
        settings->setDewarpingOptions(page, DewarpingOptions(MANUAL, false));
      }
      return generator
          .process(status, data, pictures, fills, distortion, saved.depthPerception(), nullptr, nullptr, nullptr, page,
                   settings, captured)
          ->toImage();
    };
    {
      auto originalParams = params;
      auto opts = params.colorParams();
      auto common = opts.colorCommonOptions();
      common.setFillOffcut(true);
      common.setFillOffcutFromPaper(true);
      opts.setColorCommonOptions(common);
      params.setColorParams(opts);
      settings->setParams(page, params);
      auto offcut
          = [&](bool enabled, bool dewarp, int dpi = 300, bool includeFills = false, QImage* captured = nullptr) {
              auto saved = params;
              saved.setOutputDpi(Dpi(dpi, dpi));
              auto colors = saved.colorParams();
              auto common = colors.colorCommonOptions();
              common.setFillOffcutFromPaper(enabled);
              colors.setColorCommonOptions(common);
              saved.setColorParams(colors);
              if (dewarp)
                saved.setDewarpingOptions(DewarpingOptions(MANUAL, false));
              settings->setParams(page, saved);
              FilterData data(input);
              ImageTransformation x(data.xform());
              x.setPreCropArea(QPolygonF{QPointF(0, 40), QPointF(420, 0), QPointF(420, 540), QPointF(0, 540)});
              x.postScaleToDpi(Dpi(dpi, dpi));
              OutputGenerator output(x, QPolygonF(QRectF(input.rect())));
              ZoneSet pictures, empty;
              dewarping::DistortionModel model;
              if (dewarp) {
                model.setTopCurve(dewarping::Curve(std::vector<QPointF>{{0, 0}, {420, 0}}));
                model.setBottomCurve(dewarping::Curve(std::vector<QPointF>{{0, 540}, {420, 540}}));
              }
              NullTaskStatus status;
              return output
                  .process(status, data, pictures, includeFills ? fills : empty, model, saved.depthPerception(),
                           nullptr, nullptr, nullptr, page, settings, captured)
                  ->toImage();
            };
      auto solid = offcut(false, false), textured = offcut(true, false);
      require(textured != solid, "Native offcut setting did not change output");
      require(textured.pixel(200, 250) == solid.pixel(200, 250), "Native offcut changed retained interior");
      auto dewarpedOffcut = offcut(true, true);
      require(!dewarpedOffcut.isNull() && dewarpedOffcut != offcut(false, true), "Dewarped offcut failed");
      auto high = offcut(true, false, 600);
      require(high.width() == textured.width() * 2, "Offcut output DPI scale failed");
      // Export must equal applying a fill to the already textured offcut stage.
      auto intermediate = offcut(true, false);
      auto exported = offcut(true, false, 300, true);
      for (bool warped : {false, true})
        for (int dpi : {300, 600}) {
          QImage captured;
          auto result = offcut(true, warped, dpi, true, &captured);
          auto separate = offcut(true, warped, dpi, false);
          require(!captured.isNull() && captured == separate, "Retained editing base differs from separate render");
          require(result == offcut(true, warped, dpi, true), "Capturing editing base changed exported pixels");
        }
      auto expected = intermediate;
      applyTextureFill(expected, intermediate, target, sample, property.textureSeed(), {}, property.textureFeatherMM(),
                       300.0 / 25.4);
      require(exported.convertToFormat(QImage::Format_RGB32) == expected.convertToFormat(QImage::Format_RGB32),
              "Export changed offcut stage when a fill was added");
      settings->setFillZones(page, fills);
      FillZoneEditor stagedEditor(
          intermediate, ImageViewBase::createDownscaledImage(intermediate), [](QPointF p) { return p; },
          [](QPointF p) { return p; }, page, settings);
      int completedPreviews = 0;
      QImage lastThumbnail;
      QObject::connect(&stagedEditor, &FillZoneEditor::solidThumbnailPreview, &stagedEditor, [&](const QImage& image) {
        lastThumbnail = image;
        ++completedPreviews;
      });
      for (int i = 0; i < 8; ++i)
        EditorAccess::rebuildTexturePreview(stagedEditor);
      require(EditorAccess::previewCompleted(stagedEditor) != EditorAccess::previewRevision(stagedEditor),
              "Texture preview blocked the calling thread");
      bool heartbeat = false;
      QTimer::singleShot(0, [&] { heartbeat = true; });
      waitPreview(stagedEditor);
      require(heartbeat, "UI event loop stalled during preview");
      require(completedPreviews == 1, "Superseded texture previews updated the thumbnail");
      require(lastThumbnail
                  == EditorAccess::texturePreview(stagedEditor)
                         .scaled(QSize(256, 256), Qt::KeepAspectRatio, Qt::SmoothTransformation),
              "Thumbnail differs from completed texture preview");
      {
        auto departing = std::make_unique<FillZoneEditor>(
            intermediate, ImageViewBase::createDownscaledImage(intermediate), [](QPointF p) { return p; },
            [](QPointF p) { return p; }, page, settings);
        EditorAccess::rebuildTexturePreview(*departing);
        departing.reset();
      }

      require(EditorAccess::texturePreview(stagedEditor).convertToFormat(QImage::Format_RGB32)
                  == expected.convertToFormat(QImage::Format_RGB32),
              "Fill preview differs from intermediate-stage export");
      {
        auto savedFills = fills;
        QPainterPath frame, inside;
        frame.addRect(QRectF(0, 0, 420, 540));
        inside.addRect(QRectF(40, 50, 340, 440));
        frame = frame.subtracted(inside);
        QPolygonF framePolygon{QPointF(0, 0),    QPointF(420, 0), QPointF(420, 540), QPointF(0, 540),
                               QPointF(0, 0),    QPointF(40, 50), QPointF(40, 490),  QPointF(380, 490),
                               QPointF(380, 50), QPointF(40, 50), QPointF(0, 0)};
        PropertySet frameProps = props;
        auto prop = frameProps.locateOrCreate<FillColorProperty>();
        auto donor = polygon(70, 200, 45, 45);
        prop->setTextureSource(donor);
        fills = ZoneSet();
        fills.add(Zone(SerializableSpline(framePolygon), frameProps));
        auto frameOutput = offcut(true, false, 300, true);
        auto frameExpected = intermediate;
        applyTextureFill(frameExpected, intermediate, framePolygon, donor, prop->textureSeed(), {},
                         prop->textureFeatherMM(), 300.0 / 25.4);
        require(
            frameOutput.convertToFormat(QImage::Format_RGB32) == frameExpected.convertToFormat(QImage::Format_RGB32),
            "Full margin frame changed its preceding offcut repair");
        settings->setFillZones(page, fills);
        FillZoneEditor frameEditor(
            intermediate, ImageViewBase::createDownscaledImage(intermediate), [](QPointF p) { return p; },
            [](QPointF p) { return p; }, page, settings);
        EditorAccess::rebuildTexturePreview(frameEditor);
        waitPreview(frameEditor);
        require(EditorAccess::texturePreview(frameEditor).convertToFormat(QImage::Format_RGB32)
                    == frameExpected.convertToFormat(QImage::Format_RGB32),
                "Full frame preview differs from export");
        fills = savedFills;
        settings->setFillZones(page, fills);
      }
      params = originalParams;
      settings->setParams(page, params);
    }
    QImage native = generate(false, 300);
    {
      auto textured = fills;
      PropertySet solid;
      solid.locateOrCreate<FillColorProperty>()->setColor(QColor(10, 20, 30));
      fills = ZoneSet();
      fills.add(Zone(SerializableSpline(target), solid));
      auto legacy = generate(false, 300);
      require(legacy.pixelColor(345, 400) == QColor(10, 20, 30), "Legacy solid fill changed");
      require(legacy.pixel(180, 200) == input.pixel(180, 200), "Legacy solid fill changed exterior");
      fills = textured;
    }
    require(!native.isNull() && qRed(native.pixel(345, 400)) < 245, "Native output did not apply texture fill");
    auto higher = generate(false, 600);
    require(higher.width() == native.width() * 2, "DPI mapping failed");
    auto dewarped = generate(true, 300);
    require(dewarped.size() == native.size() && qRed(dewarped.pixel(345, 400)) < 245, "Dewarped texture fill failed");
    {
      auto saved = fills;
      PropertySet pooled = props;
      pooled.locateOrCreate<FillColorProperty>()->setTextureSources({sample, polygon(150, 220, 70, 80)});
      pooled.locateOrCreate<FillColorProperty>()->setTextureFeatherMM(0);
      fills = ZoneSet();
      fills.add(Zone(SerializableSpline(target), pooled));
      for (bool warp : {false, true})
        for (int dpi : {300, 600}) {
          QImage base;
          auto actual = generate(warp, dpi, &base);
          auto expected = base;
          QTransform map;
          map.scale(dpi / 300., dpi / 300.);
          auto mapped = map.map(sample);
          std::vector<QPolygonF> extra{map.map(polygon(150, 220, 70, 80))};
          applyTextureFill(expected, base, map.map(target), mapped, property.textureSeed(), {}, 0, dpi / 25.4, QImage(),
                           QImage(), false, extra);
          if (!warp)
            require(actual.convertToFormat(QImage::Format_RGB32) == expected.convertToFormat(QImage::Format_RGB32),
                    "Flat pool mapping differs from captured-base synthesis");
          else
            require(actual == generate(warp, dpi), "Dewarped pool output is not deterministic");
          require(!actual.isNull() && actual.width() == input.width() * dpi / 300,
                  "Donor pool DPI/dewarp output failed");
        }
      fills = saved;
    }
    // Switching to a binary mode must produce an explicit error, not silently lose the texture.
    {
      FilterData data(input);
      Params binary = params;
      auto bw = binary.colorParams();
      bw.setColorMode(BLACK_AND_WHITE);
      binary.setColorParams(bw);
      settings->setParams(page, binary);
      OutputGenerator generator(data.xform(), QPolygonF(QRectF(input.rect())));
      ZoneSet pictures;
      dewarping::DistortionModel model;
      NullTaskStatus status;
      bool blocked = false;
      try {
        generator.process(status, data, pictures, fills, model, binary.depthPerception(), nullptr, nullptr, nullptr,
                          page, settings);
      } catch (const std::runtime_error&) {
        blocked = true;
      }
      require(blocked, "Unsupported mode silently discarded texture fill");
    }
    QTemporaryDir temp;
    auto path = temp.filePath("native.tif");
    require(TiffWriter::writeImage(path, native), "Cannot write native TIFF");
    TIFF* tif = openTiffFileForReading(path);
    require(tif != nullptr, "Cannot inspect native TIFF");
    uint16_t bits = 0, samples = 0;
    TIFFGetFieldDefaulted(tif, TIFFTAG_BITSPERSAMPLE, &bits);
    TIFFGetFieldDefaulted(tif, TIFFTAG_SAMPLESPERPIXEL, &samples);
    TIFFClose(tif);
    require(bits == 8 && samples == 3, "Texture fill is not RGB24 TIFF");
    // The actual selection interaction stores the four sample corners in original coordinates.
    settings->setParams(page, params);
    settings->setFillZones(page, ZoneSet());
    QTransform toImage = QTransform::fromScale(2, 2), toOriginal = toImage.inverted();
    FillZoneEditor editor(
        input, ImageViewBase::createDownscaledImage(input), [=](QPointF p) { return toImage.map(p); },
        [=](QPointF p) { return toOriginal.map(p); }, page, settings);
    editor.resize(680, 820);
    editor.show();
    app.processEvents();
    editor.zones().addZone(std::make_shared<EditableSpline>(SerializableSpline(target)));
    auto zone = *editor.zones().begin();
    auto* interaction = static_cast<TextureSourceInteraction*>(
        EditorAccess::selectTextureSource(editor, zone, editor.interactionState()));
    EditorAccess::makeFirstFollower(editor, *interaction);
    auto a = editor.imageToWidget().map(QPointF(20, 30)), b = editor.imageToWidget().map(QPointF(120, 160));
    // The public dispatchers skip an accepted event; Qt delivers mouse events as ignored.
    QMouseEvent press(QEvent::MouseButtonPress, a, a, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    press.ignore();
    interaction->mousePressEvent(&press, editor.interactionState());
    QMouseEvent move(QEvent::MouseMove, b, b, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    move.ignore();
    interaction->mouseMoveEvent(&move, editor.interactionState());
    QMouseEvent release(QEvent::MouseButtonRelease, b, b, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    release.ignore();
    interaction->mouseReleaseEvent(&release, editor.interactionState());
    auto stored = settings->fillZonesForPage(page);
    require(stored.begin()->properties().locateOrDefault<FillColorProperty>()->textureEnabled(),
            "UI did not commit texture mode");
    auto saved = stored.begin()->properties().locateOrDefault<FillColorProperty>()->textureSource();
    require(QLineF(saved[0], QPointF(10, 15)).length() < .01 && QLineF(saved[2], QPointF(60, 80)).length() < .01,
            "Selection was not mapped to original coordinates");
    require(editor.zones().defaultProperties().locateOrDefault<FillColorProperty>()->textureEnabled(),
            "New zones do not inherit texture mode");
    require(editor.zones().defaultProperties().locateOrDefault<FillColorProperty>()->textureSource() == saved,
            "New zones do not inherit selected source");
    auto previous = *zone.properties();
    EditorAccess::selectTextureSource(editor, zone, editor.interactionState());
    EditorAccess::makeFirstFollower(editor, *interaction);
    TextureSourceInteraction::TestAccess::finish(*interaction);
    require(FillZoneComparator::equal(previous, *zone.properties()), "Cancel changed zone properties");
    QTimer::singleShot(0, [] {
      auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
      if (dialog) {
        dialog->setDoubleValue(4.0);
        dialog->accept();
      }
    });
    delete EditorAccess::configureTextureFeather(editor, zone, editor.interactionState());
    require(zone.properties()->locateOrDefault<FillColorProperty>()->textureFeatherMM() == 4.0,
            "Feather dialog did not save value");
    waitPreview(editor);
    QImage preview = EditorAccess::texturePreview(editor);
    EditorAccess::rebuildTexturePreview(editor);
    waitPreview(editor);
    require(preview == EditorAccess::texturePreview(editor), "Repeated feather preview accumulated old repairs");
    auto extra = std::make_shared<EditableSpline>(SerializableSpline(polygon(160, 350, 40, 60)));
    editor.zones().addZone(extra);
    auto inherited = editor.zones().propertiesFor(extra)->locateOrCreate<FillColorProperty>();
    require(inherited->textureEnabled() && inherited->textureSource() == saved && inherited->textureFeatherMM() == 4.0,
            "Created fill zone did not reuse donor and feather");
    inherited->setTextureSource(polygon(2, 2, 30, 30));
    require(zone.properties()->locateOrDefault<FillColorProperty>()->textureSource() == saved,
            "Changing inherited donor altered another zone");
    editor.zones().removeZone(extra);
    FillZoneEditor rectEditor(
        input, ImageViewBase::createDownscaledImage(input), [=](QPointF p) { return toImage.map(p); },
        [=](QPointF p) { return toOriginal.map(p); }, page, settings);
    rectEditor.resize(680, 820);
    rectEditor.show();
    app.processEvents();
    // A saved rectangular/lasso preference must not replace plain-click polygons.
    rectEditor.context().setZoneCreationMode(ZoneCreationMode::RECTANGULAR);
    require(rectEditor.context().getZoneCreationMode() == ZoneCreationMode::POLYGONAL,
            "Saved rectangle preference changed fill clicks");
    auto clickPolygon = [&](QPointF imagePoint) {
      QPointF pos = rectEditor.imageToWidget().map(imagePoint);
      QCursor::setPos(rectEditor.viewport()->mapToGlobal(pos.toPoint()));
      QMouseEvent move(QEvent::MouseMove, pos, pos, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
      QApplication::sendEvent(rectEditor.viewport(), &move);
      QMouseEvent press(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(rectEditor.viewport(), &press);
      QMouseEvent release(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
      QApplication::sendEvent(rectEditor.viewport(), &release);
    };
    int polygonBefore = int(std::distance(rectEditor.zones().begin(), rectEditor.zones().end()));
    clickPolygon(QPointF(260, 390));
    clickPolygon(QPointF(315, 390));
    require(int(std::distance(rectEditor.zones().begin(), rectEditor.zones().end())) == polygonBefore,
            "Plain click prematurely committed a rectangle");
    clickPolygon(QPointF(300, 420));
    clickPolygon(QPointF(325, 450));
    clickPolygon(QPointF(260, 450));
    clickPolygon(QPointF(260, 390));
    require(int(std::distance(rectEditor.zones().begin(), rectEditor.zones().end())) == polygonBefore + 1,
            "Plain clicks did not close polygon");
    auto drawn = *(--rectEditor.zones().end());
    require(drawn.spline()->toPolygon().size() == 6, "Irregular polygon lost vertices");
    rectEditor.zones().removeZone(drawn.spline());
    rectEditor.zones().commit();
    const int countBefore = int(std::distance(rectEditor.zones().begin(), rectEditor.zones().end()));
    auto dragRect = [&](QPointF first, QPointF last, bool cancel, Qt::KeyboardModifiers modifiers = Qt::ShiftModifier) {
      first = rectEditor.imageToWidget().map(first);
      last = rectEditor.imageToWidget().map(last);
      if (modifiers == Qt::AltModifier) {
        // As with a real keyboard and mouse: Alt goes down, then the mouse moves with Alt held.
        // Qt toggles the key's own modifier for a synthetic key event, so send it without one.
        QKeyEvent alt(QEvent::KeyPress, Qt::Key_Alt, Qt::NoModifier);
        QApplication::sendEvent(rectEditor.viewport(), &alt);
        QMouseEvent hover(QEvent::MouseMove, first, first, Qt::NoButton, Qt::NoButton, modifiers);
        QApplication::sendEvent(rectEditor.viewport(), &hover);
      }
      QMouseEvent press(QEvent::MouseButtonPress, first, first, Qt::LeftButton, Qt::LeftButton, modifiers);
      QApplication::sendEvent(rectEditor.viewport(), &press);
      QMouseEvent move(QEvent::MouseMove, last, last, Qt::NoButton, Qt::LeftButton, modifiers);
      QApplication::sendEvent(rectEditor.viewport(), &move);
      if (cancel) {
        QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(rectEditor.viewport(), &escape);
      }
      QMouseEvent release(QEvent::MouseButtonRelease, last, last, Qt::LeftButton, Qt::NoButton, modifiers);
      QApplication::sendEvent(rectEditor.viewport(), &release);
    };
    dragRect(QPointF(220, 450), QPointF(160, 350), false);
    require(int(std::distance(rectEditor.zones().begin(), rectEditor.zones().end())) == countBefore + 1,
            "Shift-drag did not create rectangle");
    auto rectangle = *(--rectEditor.zones().end());
    require(rectangle.spline()->toPolygon().size() == 5
                && rectangle.spline()->toPolygon().first() == rectangle.spline()->toPolygon().last(),
            "Rectangle is not four corners");
    require(rectangle.properties()->locateOrDefault<FillColorProperty>()->textureSource() == saved,
            "Rectangle lost inherited texture source");
    dragRect(QPointF(230, 300), QPointF(280, 330), true);
    require(int(std::distance(rectEditor.zones().begin(), rectEditor.zones().end())) == countBefore + 1,
            "Escape created a rectangle");
    // Alt-drag no longer exists: Textured + Shift-drag makes the automatic repair. Without an
    // inherited sample, the zone searches the page for paper.
    {
      PropertySet plain = rectEditor.zones().defaultProperties();
      plain.locateOrCreate<FillColorProperty>()->setTextureEnabled(false);
      rectEditor.zones().setDefaultProperties(plain);
    }
    {
      const bool textured = EditorAccess::texturedNewZones(rectEditor);
      EditorAccess::texturedNewZones(rectEditor) = true;
      dragRect(QPointF(230, 300), QPointF(280, 330), false);
      EditorAccess::texturedNewZones(rectEditor) = textured;
    }
    require(int(std::distance(rectEditor.zones().begin(), rectEditor.zones().end())) == countBefore + 2,
            "Textured Shift-drag did not commit automatic repair");
    auto automatic = *(--rectEditor.zones().end());
    auto autoProp = automatic.properties()->locateOrDefault<FillColorProperty>();
    require(autoProp->textureEnabled() && !autoProp->textureSources().empty(),
            "Textured Shift-drag repair has no automatic texture");
    require(!autoProp->textureGrainOnly(), "Textured Shift-drag repair is grain-only, not full texture");
    // A texture preset keeps the kind of texture its zone had (full or grain only) when it is
    // applied, both in the editor and on pages it reaches through Settings.
    for (const bool grain : {false, true}) {
      PropertySet presetProps;
      auto presetProp = presetProps.locateOrCreate<FillColorProperty>();
      presetProp->setTextureSource(polygon(5, 5, 30, 30));
      presetProp->setTextureGrainOnly(grain);
      Settings::NamedFill preset;
      preset.name = "Texture kind";
      preset.zones.add(Zone(SerializableSpline(polygon(.55, .08, .1, .05)), presetProps));
      settings->setNamedFill(4, preset);
      const int before = int(std::distance(rectEditor.zones().begin(), rectEditor.zones().end()));
      EditorAccess::applyNamedFill(rectEditor, 4);
      require(int(std::distance(rectEditor.zones().begin(), rectEditor.zones().end())) == before + 1,
              "Texture preset did not apply");
      auto applied = (--rectEditor.zones().end())->properties()->locateOrDefault<FillColorProperty>();
      require(applied->textureEnabled() && applied->textureGrainOnly() == grain,
              grain ? "Grain-only preset became full texture" : "Full-texture preset became grain only");
      rectEditor.zones().removeZone((--rectEditor.zones().end())->spline());
      rectEditor.zones().commit();
      PropertySet pending = presetProps;
      pending.locateOrCreate<FillColorProperty>()->setAutomaticTextureSource(true);
      pending.locateOrCreate<FillColorProperty>()->setOutputRelative(true);
      auto opened
          = EditorAccess::editableFillZone(rectEditor, Zone(SerializableSpline(polygon(.55, .08, .1, .05)), pending))
                .properties()
                .locateOrDefault<FillColorProperty>();
      require(opened->textureEnabled() && !opened->automaticTextureSource() && opened->textureGrainOnly() == grain,
              "Preset on another page changed its texture kind");
    }
    settings->setNamedFill(4, Settings::NamedFill());
    // Ctrl+Shift-drag outside zones fills everything outside the rectangle; Esc, Backspace or
    // Del right after creating a zone removes it again.
    {
      auto count = [&] { return int(std::distance(rectEditor.zones().begin(), rectEditor.zones().end())); };
      auto hover = [&](QPointF imagePoint) {
        const QPointF pos = rectEditor.imageToWidget().map(imagePoint);
        QMouseEvent move(QEvent::MouseMove, pos, pos, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(rectEditor.viewport(), &move);
      };
      auto key = [&](int k) {
        QKeyEvent press(QEvent::KeyPress, k, Qt::NoModifier);
        QApplication::sendEvent(rectEditor.viewport(), &press);
        QKeyEvent release(QEvent::KeyRelease, k, Qt::NoModifier);
        QApplication::sendEvent(rectEditor.viewport(), &release);
      };
      auto deleteKey = [&] {
        for (auto* shortcut : rectEditor.findChildren<QShortcut*>())
          if (shortcut->isEnabled() && shortcut->key() == QKeySequence(Qt::Key_Delete))
            emit shortcut->activated();
      };
      auto inZone = [&](QPointF point) {
        for (const auto& zone : rectEditor.zones())
          if (zone.spline()->toPolygon().containsPoint(point, Qt::WindingFill))
            return true;
        return false;
      };
      const QPointF a(input.width() * .35, input.height() * .62), b(input.width() * .65, input.height() * .85);
      require(!inZone(a), "Inverse check start point is inside a zone");
      const int before = count();
      auto inverse = [&] {
        hover(a);
        dragRect(a, b, false, Qt::ShiftModifier | Qt::ControlModifier);
      };
      if (const auto shots = qEnvironmentVariable("STA_INVERSE_FILL_SHOTS"); !shots.isEmpty()) {
        QDir().mkpath(shots);
        hover(a);
        const QPointF from = rectEditor.imageToWidget().map(a), to = rectEditor.imageToWidget().map(b);
        const auto mods = Qt::ShiftModifier | Qt::ControlModifier;
        QMouseEvent press(QEvent::MouseButtonPress, from, from, Qt::LeftButton, Qt::LeftButton, mods);
        QApplication::sendEvent(rectEditor.viewport(), &press);
        QMouseEvent move(QEvent::MouseMove, to, to, Qt::NoButton, Qt::LeftButton, mods);
        QApplication::sendEvent(rectEditor.viewport(), &move);
        app.processEvents();
        rectEditor.viewport()->grab().save(shots + "/1-dragging.png");
        QMouseEvent release(QEvent::MouseButtonRelease, to, to, Qt::LeftButton, Qt::NoButton, mods);
        QApplication::sendEvent(rectEditor.viewport(), &release);
        app.processEvents();
        rectEditor.viewport()->grab().save(shots + "/2-created.png");
        key(Qt::Key_Escape);
        app.processEvents();
        rectEditor.viewport()->grab().save(shots + "/3-after-esc.png");
        QWidget parent;
        auto* bar = rectEditor.createNamedFillBar(&parent);
        parent.resize(900, bar->sizeHint().height());
        bar->resize(900, bar->sizeHint().height());
        parent.show();
        app.processEvents();
        bar->grab().save(shots + "/4-hint.png");
        EditorAccess::namedBar(rectEditor) = nullptr;
        require(count() == before, "Screenshot drag left a zone");
      }
      inverse();
      require(count() == before + 1, "Ctrl+Shift-drag did not create one inverse zone");
      const auto outside = (*(--rectEditor.zones().end())).spline()->toPolygon();
      const QPointF centre = (a + b) / 2;
      require(outside.containsPoint(QPointF(2, 2), Qt::WindingFill), "Inverse zone misses the top-left page corner");
      require(outside.containsPoint(QPointF(input.width() - 2, input.height() - 2), Qt::WindingFill),
              "Inverse zone misses the bottom-right page corner");
      require(outside.containsPoint(QPointF(a.x() - 3, centre.y()), Qt::WindingFill)
                  && outside.containsPoint(QPointF(b.x() + 3, centre.y()), Qt::WindingFill),
              "Inverse zone misses the side margins");
      require(
          !outside.containsPoint(centre, Qt::WindingFill) && !outside.containsPoint(a + QPointF(3, 3), Qt::WindingFill),
          "Inverse zone covers the rectangle");
      {
        const auto bounds = outside.boundingRect();
        require(bounds.left() >= -0.5 && bounds.top() >= -0.5 && bounds.right() <= input.width() + 0.5
                    && bounds.bottom() <= input.height() + 0.5,
                "Inverse zone extends past the page");
      }
      {
        const auto stored = settings->fillZonesForPage(page);
        require(int(std::distance(stored.begin(), stored.end())) == before + 1, "Inverse zone was not saved");
      }
      // New zones follow the Solid / Textured toggle; textured (the default) needs Color mode.
      auto newKind = [&] {
        auto prop = (*(--rectEditor.zones().end())).properties()->locateOrDefault<FillColorProperty>();
        return prop->textureEnabled() && !prop->textureSources().empty() && !prop->automaticTextureSource()
               && !prop->textureGrainOnly();
      };
      require(newKind() == (EditorAccess::textureAllowed(rectEditor) && EditorAccess::texturedNewZones(rectEditor)),
              "Ctrl+Shift-drag zone does not follow the Solid / Textured toggle");
      key(Qt::Key_Escape);
      require(count() == before, "Esc did not remove the new inverse zone");
      {
        const auto stored = settings->fillZonesForPage(page);
        require(int(std::distance(stored.begin(), stored.end())) == before, "Removal by Esc was not saved");
      }
      key(Qt::Key_Escape);
      require(count() == before, "A second Esc removed an older zone");
      inverse();
      require(count() == before + 1, "Second inverse drag failed");
      key(Qt::Key_Backspace);
      require(count() == before, "Backspace did not remove the new zone");
      // Uses editors of its own and leaves the saved zones as they are now, so rectEditor stays valid.
      checkUndoAfterRebuild(app, a, b, input, toImage, page, settings);
      require(count() == before, "Rebuild check left the editor out of step with the saved zones");
      dragRect(a, b, false);
      require(count() == before + 1, "Shift-drag failed");
      hover(QPointF(2, 2));
      deleteKey();
      require(count() == before, "Del did not remove the new zone away from it");
      inverse();
      require(count() == before + 1, "Third inverse drag failed");
      {
        const QPointF pos = rectEditor.imageToWidget().map(centre);
        QMouseEvent press(QEvent::MouseButtonPress, pos, pos, Qt::MiddleButton, Qt::MiddleButton, Qt::NoModifier);
        QApplication::sendEvent(rectEditor.viewport(), &press);
        QMouseEvent release(QEvent::MouseButtonRelease, pos, pos, Qt::MiddleButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(rectEditor.viewport(), &release);
      }
      key(Qt::Key_Escape);
      require(count() == before + 1, "Esc removed a zone after another click");
      // Ctrl+Shift-drag started on a zone still copies that zone.
      {
        QKeyEvent held(QEvent::KeyPress, Qt::Key_Control,
                       Qt::ShiftModifier);  // Qt adds Ctrl itself for a Ctrl key press
        QApplication::sendEvent(rectEditor.viewport(), &held);
      }
      {
        const QPointF inMargin(input.width() * .5, input.height() * .3);
        hover(inMargin);
        dragRect(inMargin, inMargin + QPointF(28, 28), false, Qt::ShiftModifier | Qt::ControlModifier);
      }
      {
        QKeyEvent let(QEvent::KeyRelease, Qt::Key_Control, Qt::NoModifier);
        QApplication::sendEvent(rectEditor.viewport(), &let);
      }
      require(count() == before + 2, "Ctrl+Shift-drag on a zone did not copy it");
      {
        auto it = rectEditor.zones().end();
        --it;
        const auto copy = (*it).spline()->toPolygon();
        --it;
        const auto original = (*it).spline()->toPolygon();
        require(copy.size() == original.size() && copy.boundingRect().size() == original.boundingRect().size(),
                "Ctrl+Shift-drag on a zone made something other than a copy");
      }
      key(Qt::Key_Escape);
      require(count() == before + 1, "Esc did not remove the copied zone");
      rectEditor.zones().removeZone((*(--rectEditor.zones().end())).spline());
      rectEditor.zones().commit();
      require(count() == before, "Inverse check did not clean up");
      {
        QWidget hintParent;
        auto* hintLabel = rectEditor.createNamedFillBar(&hintParent)->findChild<QLabel*>("namedFillHint");
        require(hintLabel && hintLabel->text().contains("Ctrl+Shift-drag"),
                "Hint line does not mention Ctrl+Shift-drag");
        EditorAccess::namedBar(rectEditor) = nullptr;
      }
      {
        const QVariant saved = QSettings().value("fillZones/texturedNewZones");
        require(EditorAccess::textureAllowed(rectEditor), "Toggle check needs a Color mode page");
        QWidget barParent;
        auto* bar = rectEditor.createNamedFillBar(&barParent);
        auto* kind = bar->findChild<QWidget*>("newZoneKind");
        require(kind && kind->isEnabled(), "Solid / Textured toggle missing or disabled in Color mode");
        auto pick = [&](const QString& label) {
          for (auto* b : kind->findChildren<QToolButton*>())
            if (b->text() == label) {
              b->click();
              return;
            }
          throw std::runtime_error("Toggle button missing");
        };
        pick("Solid");
        inverse();
        require(count() == before + 1 && !newKind()
                    && !(*(--rectEditor.zones().end()))
                            .properties()
                            ->locateOrDefault<FillColorProperty>()
                            ->textureEnabled(),
                "Solid: Ctrl+Shift-drag zone is not a solid fill");
        key(Qt::Key_Escape);
        dragRect(a, b, false);
        require(count() == before + 1
                    && !(*(--rectEditor.zones().end()))
                            .properties()
                            ->locateOrDefault<FillColorProperty>()
                            ->textureEnabled(),
                "Solid: Shift-drag zone is textured");
        key(Qt::Key_Escape);
        pick("Textured");
        dragRect(a, b, false);
        require(count() == before + 1 && newKind(), "Textured: Shift-drag zone has no automatic texture");
        key(Qt::Key_Escape);
        inverse();
        require(count() == before + 1 && newKind(), "Textured: Ctrl+Shift-drag zone has no automatic texture");
        key(Qt::Key_Escape);
        require(count() == before, "Toggle check did not clean up");
        EditorAccess::namedBar(rectEditor) = nullptr;
        if (saved.isValid())
          QSettings().setValue("fillZones/texturedNewZones", saved);
        else
          QSettings().remove("fillZones/texturedNewZones");
        EditorAccess::texturedNewZones(rectEditor) = true;
        // Outside Color mode the toggle is greyed out and new zones are solid.
        EditorAccess::textureAllowed(rectEditor) = false;
        QWidget grayParent;
        auto* grayKind = rectEditor.createNamedFillBar(&grayParent)->findChild<QWidget*>("newZoneKind");
        require(grayKind && !grayKind->isEnabled(), "Toggle enabled outside Color mode");
        inverse();
        require(count() == before + 1
                    && !(*(--rectEditor.zones().end()))
                            .properties()
                            ->locateOrDefault<FillColorProperty>()
                            ->textureEnabled(),
                "Ctrl+Shift-drag zone textured outside Color mode");
        key(Qt::Key_Escape);
        EditorAccess::textureAllowed(rectEditor) = true;
        EditorAccess::namedBar(rectEditor) = nullptr;
        require(count() == before, "Mode check did not clean up");
      }
      {
        // Adding or deleting a preset rebuilds the bar while it is on screen; its buttons must stay visible.
        QWidget barParent;
        auto* bar = rectEditor.createNamedFillBar(&barParent);
        barParent.resize(1100, bar->sizeHint().height() + 20);
        bar->resize(1100, bar->height());
        barParent.show();
        for (int n = 0; n < 5; ++n)
          app.processEvents();
        auto shown = [&] {
          for (int n = 0; n < 5; ++n) {
            app.processEvents();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
          }
          auto* scroll = bar->findChild<QScrollArea*>("namedFillScroll");
          int count = 0;
          for (auto* b : bar->findChildren<QToolButton*>())
            if (b->isVisibleTo(&barParent) && b->height() > 8 && scroll && scroll->viewport()->height() >= b->height()
                && b->mapTo(scroll->viewport(), QPoint(0, 0)).y() >= 0
                && b->mapTo(scroll->viewport(), QPoint(0, 0)).y() + b->height() <= scroll->viewport()->height())
              ++count;
          return count;
        };
        const int initial = shown();
        require(initial >= 3, "Fill Zones bar shows too few buttons");
        Settings::NamedFill probe;
        probe.name = "Probe";
        probe.zones.add(Zone(SerializableSpline(polygon(.1, .1, .2, .2)), PropertySet()));
        int slot = -1;
        for (int i = 0; i < 5 && slot < 0; ++i)
          if (settings->namedFill(i).zones.empty())
            slot = i;
        require(slot >= 0, "No free preset slot for the bar check");
        settings->setNamedFill(slot, probe);
        EditorAccess::refreshNamedFillBar(rectEditor);
        require(shown() == initial + 1, "Buttons disappeared after adding a preset");
        settings->setNamedFill(slot, Settings::NamedFill());
        EditorAccess::refreshNamedFillBar(rectEditor);
        require(shown() == initial, "Buttons disappeared after deleting a preset");
        EditorAccess::namedBar(rectEditor) = nullptr;
      }
    }
    auto autoDonor = toImage.map(autoProp->textureSource());
    validateTextureSource(input.size(), automatic.spline()->toPolygon(), autoDonor);
    QImage allDark(200, 200, QImage::Format_RGB32);
    allDark.fill(Qt::black);
    bool refused = false;
    try {
      findMarginTextureSource(allDark, polygon(80, 80, 20, 20), {});
    } catch (const std::runtime_error&) {
      refused = true;
    }
    require(refused, "Automatic search accepted an all-dark donor");
    QImage synthetic(600, 800, QImage::Format_RGB32);
    synthetic.fill(QColor(210, 180, 140));
    {
      QPainter p(&synthetic);
      p.fillRect(QRect(100, 100, 400, 600), Qt::black);
      p.fillRect(QRect(0, 0, 600, 90), Qt::black);
      p.fillRect(QRect(0, 710, 600, 90), Qt::black);
      p.fillRect(QRect(510, 0, 90, 800), Qt::black);
    }
    auto found = findMarginTextureSource(synthetic, polygon(200, 300, 25, 25), {});
    require(found.boundingRect().right() < 100, "Automatic search failed to choose the only clean margin");
    auto underneath = findMarginTextureSource(synthetic, polygon(200, 300, 25, 25), {polygon(0, 0, 100, 800)});
    require(underneath == found, "Repair geometry incorrectly excludes immutable clean source pixels");
    {
      const auto savedZones = settings->fillZonesForPage(page);
      int before = int(std::distance(rectEditor.zones().begin(), rectEditor.zones().end()));
      rectEditor.zones().addZone(std::make_shared<EditableSpline>(SerializableSpline(polygon(40, 60, 15, 15))));
      rectEditor.zones().commit();
      require(int(std::distance(rectEditor.zones().begin(), rectEditor.zones().end())) == before + 1,
              "Repair over immutable donor was refused");
      QTimer::singleShot(0, [] {
        if (auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
          dialog->button(QMessageBox::Yes)->click();
      });
      EditorAccess::deleteAllFillZones(rectEditor);
      auto cleared = settings->fillZonesForPage(page);
      require(cleared.begin() == cleared.end(), "Delete all did not clear fill zones");
      settings->setFillZones(page, savedZones);
      EditorAccess::restoreSavedZones(rectEditor);
    }
    {  // A plain click on the page starts a polygon zone; Delete all from the Operations menu must still work.
      const auto savedZones = settings->fillZonesForPage(page);
      rectEditor.zones().addZone(std::make_shared<EditableSpline>(SerializableSpline(polygon(40, 60, 15, 15))));
      rectEditor.zones().commit();
      clickPolygon(QPointF(260, 390));
      app.processEvents();
      require(rectEditor.interactionState().captured(), "Click did not start a zone (check premise)");
      QWidget barParent;
      auto* bar = rectEditor.createNamedFillBar(&barParent);
      QAction* deleteAll = nullptr;
      for (auto* menu : bar->findChildren<QMenu*>())
        for (auto* action : menu->actions())
          if (action->text() == QObject::tr("Delete all fill zones from this page"))
            deleteAll = action;
      require(deleteAll, "Delete all action missing from Fill Zone operations");
      QTimer::singleShot(0, [] {
        if (auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
          dialog->button(QMessageBox::Yes)->click();
      });
      deleteAll->trigger();
      auto cleared = settings->fillZonesForPage(page);
      require(cleared.begin() == cleared.end(), "Delete all ignored while a zone was being drawn");
      require(!rectEditor.interactionState().captured(), "Unfinished zone still open after Delete all");
      EditorAccess::namedBar(rectEditor) = nullptr;
      settings->setFillZones(page, savedZones);
      EditorAccess::restoreSavedZones(rectEditor);
    }
    {
      auto previous = settings->fillZonesForPage(page);
      ZoneSet legacy;
      PropertySet texture = props;
      texture.locateOrCreate<FillColorProperty>()->setTextureSource(sample);
      legacy.add(Zone(SerializableSpline(target), texture));
      legacy.add(Zone(SerializableSpline(polygon(200, 350, 40, 60)), texture));
      PropertySet solid;
      solid.locateOrCreate<FillColorProperty>()->setColor(Qt::white);
      legacy.add(Zone(SerializableSpline(polygon(40, 60, 15, 15)), solid));
      settings->setFillZones(page, legacy);
      FillZoneEditor recovery(
          input, ImageViewBase::createDownscaledImage(input), [](QPointF p) { return p; }, [](QPointF p) { return p; },
          page, settings);
      auto first = *recovery.zones().begin();
      first.properties()->locateOrCreate<FillColorProperty>()->setTextureSource(polygon(150, 20, 50, 50));
      recovery.zones().commit();
      require(
          settings->fillZonesForPage(page).begin()->properties().locateOrDefault<FillColorProperty>()->textureSource()
              == polygon(150, 20, 50, 50),
          "Legacy conflict could not be repaired incrementally");
      settings->setFillZones(page, previous);
    }
    {
      QTemporaryDir dir;
      QString path = dir.filePath("source.png");
      require(input.save(path), "Merge fixture save failed");
      QFile f(path);
      require(f.open(QIODevice::ReadOnly), "Merge fixture read failed");
      auto bytes = f.readAll();
      f.close();
      auto merge = mergeFillZonesIntoSource(path, fills);
      require(merge.success, "Merge fixture failed");
      auto backup = merge.backupPath;
      QFile original(backup);
      require(original.open(QIODevice::ReadOnly) && original.readAll() == bytes,
              "Merge backup differs from original bytes");
      QImage merged(path);
      require(merged.size() == input.size() && merged.pixel(180, 200) == input.pixel(180, 200)
                  && qRed(merged.pixel(345, 400)) < 245,
              "Merged source has wrong geometry or lost repair");
      ZoneSet invalid;
      PropertySet bad = props;
      bad.locateOrCreate<FillColorProperty>()->setTextureSource(polygon(-10, 20, 50, 50));
      invalid.add(Zone(SerializableSpline(target), bad));
      QFile before(path);
      before.open(QIODevice::ReadOnly);
      auto unchanged = before.readAll();
      before.close();
      bool refused = !mergeFillZonesIntoSource(path, invalid).success;
      QFile after(path);
      after.open(QIODevice::ReadOnly);
      require(refused && after.readAll() == unchanged, "Invalid merge changed source");
    }
    {
      QTemporaryDir dir;
      for (const auto& extension : {QString("tif"), QString("jpg"), QString("bmp")}) {
        auto path = dir.filePath("source." + extension);
        require(extension == "tif" ? TiffWriter::writeImage(path, input) : input.save(path),
                "Source-format fixture cannot save");
        auto backup = mergeFillZonesIntoSource(path, fills).backupPath;
        auto merged = ImageLoader::load(path);
        require(QFile::exists(backup) && merged.size() == input.size() && qRed(merged.pixel(345, 400)) < 245,
                "Source-format merge failed");
      }
      auto path = dir.filePath("merge-ui.png");
      require(input.save(path), "Merge UI fixture save failed");
      PageId mergePage{ImageId(path)};
      settings->setParams(mergePage, params);
      settings->setFillZones(mergePage, fills);
      FillZoneEditor mergeEditor(
          input, ImageViewBase::createDownscaledImage(input), [](QPointF p) { return p; }, [](QPointF p) { return p; },
          mergePage, settings);
      mergeEditor.show();
      app.processEvents();
      QTimer::singleShot(0, [] {
        if (auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
          dialog->button(QMessageBox::Cancel)->click();
      });
      mergeEditor.mergeChangesToSource();
      require(FillZoneComparator::equal(settings->fillZonesForPage(mergePage), fills), "Cancelled merge cleared zones");
      QTimer::singleShot(0, [] {
        if (auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
          dialog->button(QMessageBox::Yes)->click();
        QTimer::singleShot(0, [] {
          if (auto* info = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
            info->accept();
        });
      });
      mergeEditor.mergeChangesToSource();
      auto cleared = settings->fillZonesForPage(mergePage);
      require(cleared.begin() == cleared.end() && qRed(QImage(path).pixel(345, 400)) < 245,
              "Successful merge did not clear zones and update source");
    }
    {
      TabbedImageView tabs;
      tabs.addTab(new QWidget, "Output", TAB_OUTPUT);
      tabs.addTab(new QWidget, "Picture", TAB_PICTURE_ZONES);
      tabs.addTab(new QWidget, "Fill", TAB_FILL_ZONES);
      tabs.addTab(new QWidget, "Dewarp", TAB_DEWARPING);
      tabs.addTab(new QWidget, "Despeckle", TAB_DESPECKLING);
      for (int i = 0; i < 5; ++i) {
        bool found = false;
        for (auto* shortcut : tabs.findChildren<QShortcut*>())
          if (shortcut->key() == QKeySequence(Qt::ALT | (Qt::Key_1 + i))) {
            QMetaObject::invokeMethod(shortcut, "activated", Qt::DirectConnection);
            require(tabs.currentIndex() == i, "Alt tab shortcut selected wrong tab");
            found = true;
          }
        require(found, "Missing Alt tab shortcut");
      }
    }
    // Missing paper crossing a feather boundary must never be blended back.
    for (auto missingColor : {QColor(Qt::white), QColor(Qt::black)}) {
      auto damaged = fixture();
      {
        QPainter p(&damaged);
        p.fillRect(QRect(0, 420, 110, 120), missingColor);
      }
      auto result = damaged;
      const auto repair = polygon(15, 430, 80, 100), donor = polygon(20, 30, 100, 100);
      applyTextureFill(result, damaged, repair, donor, 1, {}, 2, 300.0 / 25.4);
      require(result.pixelColor(103, 480).red() > 190 && result.pixelColor(103, 480).red() < 245,
              "Missing-page white/black survived feather blending");
      require(result.pixel(180, 120) == damaged.pixel(180, 120), "Missing-page repair changed distant printed content");
      require(result.pixel(150, 480) == damaged.pixel(150, 480), "Missing-page repair exceeded feather band");
      auto zero = damaged;
      applyTextureFill(zero, damaged, repair, donor, 1, {}, 0, 300.0 / 25.4);
      require(zero.pixel(103, 480) == damaged.pixel(103, 480),
              "Zero feather unexpectedly expanded missing-page repair");
      // An isolated black mark in the exterior ring must not be mistaken for a missing corner.
      auto isolated = fixture();
      {
        QPainter p(&isolated);
        p.fillRect(QRect(101, 470, 5, 12), Qt::black);
      }
      auto isolatedResult = isolated;
      applyTextureFill(isolatedResult, isolated, repair, donor, 1, {}, 2, 300.0 / 25.4);
      require(isolatedResult.pixelColor(104, 475).red() < 190, "Isolated exterior ink was replaced as missing page");
    }
    {
      auto source = fixture(), destination = source;
      QImage missing(source.size(), QImage::Format_Grayscale8);
      missing.fill(0);
      {
        QPainter p(&destination);
        p.fillRect(QRect(350, 0, 70, 540), QColor(245, 220, 190));
        QPainter m(&missing);
        m.fillRect(QRect(350, 0, 70, 540), Qt::white);
      }
      auto repaired = destination;
      auto target = polygon(350, 0, 70, 540);
      auto donor = polygon(20, 30, 100, 100);
      applyTextureFill(repaired, destination, target, donor, 1, {}, 2, 300.0 / 25.4, missing, QImage(), true);
      require(repaired.pixelColor(400, 250).red() < 235, "Synthetic offcut background contaminated paper tone");
      auto second = repaired;
      applyTextureFill(second, repaired, polygon(345, 400, 55, 100), donor, 1, {}, 2, 300.0 / 25.4, missing, source);
      require(second.pixelColor(405, 450).red() < 240, "Overlapping fill mixed synthetic offcut color back in");
    }
    {
      QImage evidence(500, 500, QImage::Format_RGB32);
      evidence.fill(QColor(210, 155, 115));
      {
        QPainter p(&evidence);
        p.fillRect(QRect(20, 20, 100, 100), QColor(240, 185, 145));
        p.fillRect(QRect(350, 350, 100, 100), Qt::white);
      }
      QImage mask(evidence.size(), QImage::Format_Grayscale8);
      mask.fill(0);
      QImage base = evidence;
      {
        QPainter p(&base);
        p.fillRect(QRect(450, 0, 50, 500), QColor(240, 210, 180));
        p.fillRect(QRect(0, 450, 500, 50), QColor(240, 210, 180));
        QPainter m(&mask);
        m.fillRect(QRect(450, 0, 50, 500), Qt::white);
        m.fillRect(QRect(0, 450, 500, 50), Qt::white);
      }
      auto repaired = base;
      applyTextureFill(repaired, base, polygon(370, 370, 35, 35), polygon(20, 20, 100, 100), 1, {}, 2, 300.0 / 25.4,
                       mask, evidence);
      for (auto point : {QPoint(430, 430), QPoint(480, 480)}) {
        const auto c = repaired.pixelColor(point);
        require(std::abs(c.green() - 155) < 10 && std::abs(c.blue() - 115) < 10,
                "Complete missing corner retained white or synthetic margin colour");
      }
      require(repaired.pixel(200, 200) == base.pixel(200, 200), "Local corner repair changed distant paper");
    }
    {
      QImage donor(420, 540, QImage::Format_RGB32);
      donor.fill(Qt::black);
      {
        QPainter p(&donor);
        p.fillRect(QRect(20, 20, 20, 20), QColor(220, 175, 135));
      }
      QImage mask(donor.size(), QImage::Format_Grayscale8);
      mask.fill(0);
      {
        QPainter p(&mask);
        p.fillRect(QRect(350, 0, 70, 540), Qt::white);
      }
      auto result = donor;
      {
        QPainter p(&result);
        p.fillRect(QRect(350, 0, 70, 540), Qt::white);
      }
      require(!fillOffcutsFromPaper(result, donor, mask, {}, 300.0 / 25.4),
              "Restricted donor fixture unexpectedly found automatic sample");
      require(fillOffcutsFromPaper(result, donor, mask, {}, 300.0 / 25.4, {}, {polygon(20, 20, 20, 20)}),
              "Offcut did not reuse selected fill donor");
      require(std::abs(result.pixelColor(400, 250).green() - 175) < 5,
              "Selected donor fallback retained flat offcut colour");
    }
    {
      QImage raw(500, 500, QImage::Format_RGB32);
      raw.fill(QColor(195, 140, 100));
      {
        QPainter p(&raw);
        p.fillRect(QRect(350, 350, 100, 100), Qt::white);
      }
      QImage composite(raw.size(), QImage::Format_RGB32);
      composite.fill(QColor(220, 175, 135));
      {
        QPainter p(&composite);
        p.fillRect(QRect(20, 20, 100, 100), QColor(240, 195, 155));
        p.fillRect(QRect(350, 350, 100, 100), Qt::white);
      }
      QImage mask(raw.size(), QImage::Format_Grayscale8);
      mask.fill(0);
      {
        QPainter p(&mask);
        p.fillRect(QRect(450, 0, 50, 500), Qt::white);
        p.fillRect(QRect(0, 450, 500, 50), Qt::white);
      }
      auto repaired = composite;
      applyTextureFill(repaired, composite, polygon(370, 370, 35, 35), polygon(20, 20, 100, 100), 1, {}, 2,
                       300.0 / 25.4, mask, raw);
      require(std::abs(repaired.pixelColor(430, 430).green() - 175) < 10,
              "Corner matched raw scan instead of repaired composite");
      require(std::abs(repaired.pixelColor(480, 480).green() - 175) < 10, "Corner did not merge into repaired offcut");
      require(repaired.pixel(200, 200) == composite.pixel(200, 200), "Composite blending altered distant paper");
    }
    {
      QImage raw(500, 500, QImage::Format_RGB32);
      raw.fill(QColor(210, 155, 115));
      {
        QPainter p(&raw);
        p.fillRect(QRect(350, 350, 100, 100), Qt::white);
      }
      QImage intermediate(raw.size(), QImage::Format_RGB32);
      intermediate.fill(QColor(220, 175, 135));
      QImage mask(raw.size(), QImage::Format_Grayscale8);
      mask.fill(0);
      {
        QPainter p(&mask);
        p.fillRect(QRect(450, 0, 50, 500), Qt::white);
        p.fillRect(QRect(0, 450, 500, 50), Qt::white);
      }
      auto result = intermediate;
      applyTextureFill(result, intermediate, polygon(370, 370, 35, 35), polygon(20, 20, 100, 100), 1, {}, 2,
                       300.0 / 25.4, mask, raw);
      require(result.pixel(480, 480) == intermediate.pixel(480, 480),
              "Old raw corner was reapplied over repaired offcut");
    }
    {
      auto paper = fixture();
      {
        QPainter p(&paper);
        p.fillRect(QRect(350, 0, 70, 540), Qt::white);
      }
      auto result = paper;
      applyTextureFill(result, paper, polygon(360, 200, 30, 30), polygon(20, 30, 100, 100), 1, {}, 2, 300.0 / 25.4);
      require(result.pixel(400, 450) == paper.pixel(400, 450),
              "Corner detection expanded across a full-height white page region");
    }
    {
      QImage paper(500, 600, QImage::Format_RGB32);
      for (int y = 0; y < paper.height(); ++y)
        for (int x = 0; x < paper.width(); ++x) {
          int shade = y * 55 / 600 + x * 8 / 500;
          paper.setPixel(x, y, qRgb(230 - shade, 185 - shade, 140 - shade));
        }
      auto donor = polygon(100, 70, 50, 50);
      QPolygonF frame{QPointF(0, 0),    QPointF(500, 0), QPointF(500, 600), QPointF(0, 600),
                      QPointF(0, 0),    QPointF(40, 50), QPointF(40, 550),  QPointF(460, 550),
                      QPointF(460, 50), QPointF(40, 50), QPointF(0, 0)};
      auto result = paper;
      applyTextureFill(result, paper, frame, donor, 1, {}, 2, 300.0 / 25.4);
      for (auto point : {QPoint(5, 100), QPoint(5, 300), QPoint(5, 500), QPoint(15, 575)})
        require(std::abs(result.pixelColor(point).green() - paper.pixelColor(point).green()) <= 7,
                "Margin frame lost local paper gradient");
      QImage missing(paper.size(), QImage::Format_Grayscale8);
      missing.fill(0);
      {
        QPainter p(&missing);
        p.fillRect(QRect(0, 0, 30, 600), Qt::white);
        p.fillRect(QRect(0, 570, 500, 30), Qt::white);
      }
      auto offcut = paper;
      {
        QPainter p(&offcut);
        p.fillRect(QRect(0, 0, 30, 600), Qt::white);
        p.fillRect(QRect(0, 570, 500, 30), Qt::white);
      }
      require(fillOffcutsFromPaper(offcut, paper, missing, {}, 300.0 / 25.4), "Gradient offcut donor search failed");
      require(std::abs(offcut.pixelColor(5, 585).green() - paper.pixelColor(5, 585).green()) <= 7,
              "Offcut corner fell back to whole-page colour");
    }
    {
      QImage repaired(500, 500, QImage::Format_RGB32);
      repaired.fill(QColor(210, 155, 115));
      {
        QPainter p(&repaired);
        p.fillRect(QRect(20, 20, 100, 100), QColor(240, 185, 145));
      }
      QImage offcutMask(repaired.size(), QImage::Format_Grayscale8);
      offcutMask.fill(0);
      {
        QPainter p(&offcutMask);
        p.fillRect(QRect(250, 250, 250, 250), Qt::white);
      }
      auto result = repaired;
      applyTextureFill(result, repaired, polygon(350, 350, 100, 100), polygon(20, 20, 100, 100), 1, {}, 2, 300.0 / 25.4,
                       offcutMask);
      require(std::abs(result.pixelColor(400, 400).green() - 155) <= 3,
              "Later fill rejected colour from an already repaired offcut");
    }
    // Tone mismatch fixture: preserve grain, but match a donor 20 levels brighter.
    QImage mismatch = fixture();
    for (int y = 30; y < 160; ++y)
      for (int x = 20; x < 120; ++x) {
        auto c = mismatch.pixelColor(x, y);
        mismatch.setPixelColor(x, y, QColor(c.red() + 20, c.green() + 20, c.blue() + 20));
      }
    auto matched = mismatch;
    applyTextureFill(matched, mismatch, target, sample, 1, {}, 2, 300.0 / 25.4);
    double error = 0, variance = 0;
    int n = 0;
    for (int y = 360; y < 460; ++y)
      for (int x = 320; x < 370; ++x) {
        double v = qRed(matched.pixel(x, y));
        error += v - 220;
        variance += (v - 220) * (v - 220);
        ++n;
      }
    require(std::abs(error / n) < 8, "Paper tone matching did not remove donor brightness mismatch");
    require(variance / n > 2, "Tone matching removed paper grain");
    if (!artifacts.isEmpty()) {
      QDir().mkpath(artifacts);
      tone.save(artifacts + "/feather-before.png");
      hard.save(artifacts + "/feather-zero.png");
      soft.save(artifacts + "/feather-two-mm.png");
      input.save(artifacts + "/before.png");
      first.save(artifacts + "/after.png");
      TiffWriter::writeImage(artifacts + "/native-output.tif", native);
      editor.grab().save(artifacts + "/fill-zone-editor.png");
    }
  }
};
}  // namespace output
int main(int argc, char** argv) {
#ifdef Q_OS_WIN
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
  QApplication app(argc, argv);
  PerformanceDiagnostics::startSampling();
  int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
  if (font >= 0)
    app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(), 9));
  ColorSchemeManager::instance().setColorScheme(DarkColorScheme());
  try {
    output::TextureFillChecks::run(app, qEnvironmentVariable("STA_TEXTURE_FILL_ARTIFACTS"));
    std::cout << "Decoded/preview cache reuse/invalidation and deferred Output UI, Alt tab shortcuts, overlap "
                 "rollback, delete-all, PNG/TIFF/JPEG/BMP merge/backup/cancel/clear, offcut "
                 "XML/cache/ring/edge/fallback/native/DPI/dewarp, automatic margin donor/black-page "
                 "rejection/exclusions/Textured Shift-drag, rectangle cancellation/inheritance, tone/grain, texture "
                 "feather band/zero/DPI, feather dialog/XML/cache/stable preview, quilting, unchanged exterior, seed, "
                 "invalid/cancelled samples, XML/cache, native color/DPI/dewarp/TIFF, source-selection mouse events "
                 "and cancel passed\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
