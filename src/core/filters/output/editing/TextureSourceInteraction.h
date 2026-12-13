// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "InteractionHandler.h"
#include "InteractionState.h"
#include "EditableZoneSet.h"
#include <QPointF>
#include <memory>
class QShortcut;
namespace output {
class FillZoneEditor;
class TextureSourceInteraction : public InteractionHandler {
 public:
  // Check programs reach private state only through this class (TextureSourceInteractionTestAccess.h).
  class TestAccess;

  explicit TextureSourceInteraction(FillZoneEditor& editor);
  ~TextureSourceInteraction() override;
  void start(const EditableZoneSet::Zone& zone, InteractionState& interaction);
  bool active(const InteractionState& interaction) const;

 protected:
  void onPaint(QPainter& painter, const InteractionState& interaction) override;
  void onMousePressEvent(QMouseEvent* event, InteractionState& interaction) override;
  void onMouseMoveEvent(QMouseEvent* event, InteractionState& interaction) override;
  void onMouseReleaseEvent(QMouseEvent* event, InteractionState& interaction) override;

 private:
  void finish();
  FillZoneEditor& m_editor;
  InteractionState::Captor m_capture;
  std::unique_ptr<QShortcut> m_cancel;
  std::shared_ptr<PropertySet> m_properties;
  QPointF m_start, m_end;
  bool m_dragging = false;
};
}  // namespace output
