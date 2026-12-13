// SPDX-License-Identifier: GPL-3.0-or-later
#include "GrayscaleTonePreview.h"
#include <QDomDocument>
#include <QElapsedTimer>
#include <QRunnable>
#include <QThreadPool>
#include <atomic>
#include <mutex>
#include <stdexcept>
#include "GrayImage.h"
#include "GrayscaleTone.h"
#include "ImageViewBase.h"
#include "OutputGenerator.h"
#include "PerformanceDiagnostics.h"
#include "TaskStatus.h"
#include "filters/output/FillColorProperty.h"
#include "filters/output/Params.h"
#include "filters/output/RenderParams.h"
#include "filters/output/restoration/PaperTexture.h"
namespace output {
bool grayscaleTonePreviewEligible(const Params& params, const ZoneSet& fills) {
  const auto color = params.colorParams();
  const RenderParams render(color, params.splittingOptions());
  if (color.colorMode() != PAPER_GRAYSCALE || !color.colorCommonOptions().paperRestoration().enabled
      || params.splittingOptions().isSplitOutput() || render.splitOutput()
      || color.colorCommonOptions().getPosterizationOptions().isEnabled() || render.posterize()
      || params.dewarpingOptions().dewarpingMode() != OFF)
    return false;
  for (const auto& zone : fills)
    if (zone.properties().locateOrDefault<FillColorProperty>()->textureEnabled())
      return false;
  return true;
}
bool sameGrayscaleToneContext(const Params& a, const Params& b) {
  auto neutral = [](Params p) {
    auto c = p.colorParams();
    auto common = c.colorCommonOptions();
    auto paper = common.paperRestoration();
    paper.tone = 0;
    paper.whitePoint = 255;
    common.setPaperRestoration(paper);
    c.setColorCommonOptions(common);
    p.setColorParams(c);
    QDomDocument doc;
    doc.appendChild(p.toXml(doc, "params"));
    return doc.toByteArray();
  };
  return neutral(a) == neutral(b);
}
QImage composeGrayscaleTone(const QImage& base,
                            int tone,
                            int whitePoint,
                            bool invert,
                            const ZoneSet& fills,
                            const QTransform& map,
                            const QImage& background,
                            int opacity,
                            const TaskStatus& status) {
  if (base.isNull() || base.depth() != 8 || !base.isGrayscale())
    throw std::runtime_error("No valid pre-tone grayscale image");
  PerformanceDiagnostics::Scope timing("tone.compose");
  status.throwIfCancelled();
  imageproc::GrayImage image(base.size());
  const auto lut = grayscaleToneLut(tone, whitePoint);
  for (int y = 0; y < base.height(); ++y) {
    if (y % 128 == 0)
      status.throwIfCancelled();
    const auto* source = base.constScanLine(y);
    auto* dest = image.data() + y * image.stride();
    for (int x = 0; x < base.width(); ++x)
      dest[x] = lut[source[x]];
  }
  QImage result = image;
  result.setDotsPerMeterX(base.dotsPerMeterX());
  result.setDotsPerMeterY(base.dotsPerMeterY());
  if (invert)
    result.invertPixels();
  result = OutputGenerator::applySolidFillZones(result, fills, map, status);
  if (!background.isNull())
    result = blendPaperTexture(result, background, opacity, [&] { status.throwIfCancelled(); });
  status.throwIfCancelled();
  timing.finish("complete");
  return result;
}
struct TonePreviewDelivery {
  std::atomic<quint64> revision{0};
  std::mutex mutex;
  QImage image, downscaled, thumbnail;
  quint64 delivered = 0;
  int tone = 0, white = 255;
  bool failed = false;
};
namespace {
class PreviewStatus final : public TaskStatus {
 public:
  PreviewStatus(std::shared_ptr<TonePreviewDelivery> state, quint64 revision)
      : m_state(std::move(state)), m_revision(revision) {}
  void cancel() override { m_cancelled = true; }
  bool isCancelled() const override { return m_cancelled || m_state->revision.load() != m_revision; }
  void throwIfCancelled() const override {
    if (isCancelled())
      throw std::runtime_error("Tone preview superseded");
  }

 private:
  std::shared_ptr<TonePreviewDelivery> m_state;
  quint64 m_revision;
  bool m_cancelled = false;
};
}  // namespace
GrayscaleTonePreview::GrayscaleTonePreview(const QImage& base,
                                           const ZoneSet& fills,
                                           const QTransform& map,
                                           const QImage& background,
                                           int opacity,
                                           bool invert,
                                           QObject* parent)
    : QObject(parent),
      m_base(base),
      m_background(background),
      m_fills(fills),
      m_transform(map),
      m_opacity(opacity),
      m_invert(invert),
      m_delivery(std::make_shared<TonePreviewDelivery>()) {
  m_timer.setInterval(8);
  connect(&m_timer, &QTimer::timeout, this, [this] {
    QImage image, small, thumb;
    int tone, white;
    bool failed;
    {
      std::lock_guard<std::mutex> lock(m_delivery->mutex);
      if (!m_delivery->delivered || m_delivery->delivered != m_delivery->revision.load())
        return;
      image = std::move(m_delivery->image);
      small = std::move(m_delivery->downscaled);
      thumb = std::move(m_delivery->thumbnail);
      tone = m_delivery->tone;
      white = m_delivery->white;
      failed = m_delivery->failed;
      m_delivery->delivered = 0;
    }
    m_timer.stop();
    if (failed)
      emit this->failed();
    else
      emit ready(image, small, thumb, tone, white);
  });
}
GrayscaleTonePreview::~GrayscaleTonePreview() {
  ++m_delivery->revision;
}
void GrayscaleTonePreview::request(int tone, int white) {
  const auto state = m_delivery;
  const auto revision = ++state->revision;
  // Process lifetime pool: queued jobs capture only immutable image/settings
  // values and shared revisions, never a widget or QObject pointer.
  static QThreadPool* pool = []() {
    auto* p = new QThreadPool;
    p->setMaxThreadCount(1);
    return p;
  }();
  m_timer.start();
  QElapsedTimer queued;
  queued.start();
  pool->start(
      QRunnable::create([state, revision, base = m_base, fills = m_fills, map = m_transform, background = m_background,
                         opacity = m_opacity, invert = m_invert, tone, white, queued] {
        PreviewStatus status(state, revision);
        QImage image, small, thumb;
        bool failed = false;
        try {
          status.throwIfCancelled();
          PerformanceDiagnostics::event("tone.preview.queue", queued.nsecsElapsed() / 1e6, "started");
          image = composeGrayscaleTone(base, tone, white, invert, fills, map, background, opacity, status);
          small = ImageViewBase::createDownscaledImage(image);
          status.throwIfCancelled();
          thumb = image.scaled(QSize(256, 256), Qt::KeepAspectRatio, Qt::SmoothTransformation);
          status.throwIfCancelled();
        } catch (...) {
          if (status.isCancelled()) {
            PerformanceDiagnostics::event("tone.preview", 0, "discarded");
            return;
          }
          failed = true;
        }
        {
          std::lock_guard<std::mutex> lock(state->mutex);
          if (state->revision.load() != revision)
            return;
          state->image = std::move(image);
          state->downscaled = std::move(small);
          state->thumbnail = std::move(thumb);
          state->tone = tone;
          state->white = white;
          state->failed = failed;
          state->delivered = revision;
        }
      }));
}
}  // namespace output
