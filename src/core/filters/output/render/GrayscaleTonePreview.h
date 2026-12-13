// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QImage>
#include <QTransform>
#include <QTimer>
#include <memory>
#include "ZoneSet.h"
class TaskStatus;
namespace output {
class Params;
bool grayscaleTonePreviewEligible(const Params&, const ZoneSet&);
bool sameGrayscaleToneContext(const Params&, const Params&);
QImage composeGrayscaleTone(const QImage& neutral,
                            int tone,
                            int whitePoint,
                            bool invert,
                            const ZoneSet&,
                            const QTransform&,
                            const QImage& background,
                            int opacity,
                            const TaskStatus&);
struct TonePreviewDelivery;
class GrayscaleTonePreview : public QObject {
  Q_OBJECT
 public:
  GrayscaleTonePreview(const QImage&,
                       const ZoneSet&,
                       const QTransform&,
                       const QImage&,
                       int opacity,
                       bool invert,
                       QObject* parent);
  ~GrayscaleTonePreview() override;
  void request(int tone, int whitePoint);
 signals:
  void ready(const QImage&, const QImage&, const QImage&, int tone, int whitePoint);
  void failed();

 private:
  QImage m_base, m_background;
  ZoneSet m_fills;
  QTransform m_transform;
  int m_opacity;
  bool m_invert;
  std::shared_ptr<TonePreviewDelivery> m_delivery;
  QTimer m_timer;
};
}  // namespace output
