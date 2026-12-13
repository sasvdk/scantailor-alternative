// SPDX-License-Identifier: GPL-3.0-or-later
#include "TextureSourceInteraction.h"
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QShortcut>
#include "FillZoneEditor.h"
#include "filters/output/FillColorProperty.h"
#include "filters/output/restoration/TextureFill.h"
namespace output {
TextureSourceInteraction::TextureSourceInteraction(FillZoneEditor& editor) : m_editor(editor) {
  m_capture.setInteractionCursor(Qt::CrossCursor);
  m_capture.setInteractionStatusTip(QObject::tr(
      "Drag a rectangle over clean paper to use as texture. Avoid printed marks and damaged paper. Escape cancels."));
  m_cancel = std::make_unique<QShortcut>(Qt::Key_Escape, &editor);
  m_cancel->setEnabled(false);
  m_cancel->setAutoRepeat(false);
  QObject::connect(m_cancel.get(), &QShortcut::activated, &editor, [this] { finish(); });
}
TextureSourceInteraction::~TextureSourceInteraction() {
  unlink();
}
void TextureSourceInteraction::start(const EditableZoneSet::Zone& zone, InteractionState& state) {
  m_properties = zone.properties();
  m_dragging = false;
  state.capture(m_capture);
  m_cancel->setEnabled(true);
}
bool TextureSourceInteraction::active(const InteractionState& state) const {
  return state.capturedBy(m_capture);
}
void TextureSourceInteraction::onPaint(QPainter& p, const InteractionState&) {
  if (!m_dragging)
    return;
  p.setWorldTransform(m_editor.imageToWidget());
  QPen pen(QColor(0, 230, 230), 2, Qt::DashLine);
  pen.setCosmetic(true);
  p.setPen(pen);
  p.setBrush(QColor(0, 230, 230, 25));
  p.drawRect(QRectF(m_start, m_end).normalized());
}
void TextureSourceInteraction::onMousePressEvent(QMouseEvent* e, InteractionState&) {
  if (e->button() == Qt::LeftButton) {
    m_start = m_end = m_editor.widgetToImage().map(e->position());
    m_dragging = true;
    e->accept();
    m_editor.update();
  } else if (e->button() == Qt::RightButton)
    finish();
}
void TextureSourceInteraction::onMouseMoveEvent(QMouseEvent* e, InteractionState&) {
  if (m_dragging)
    m_end = m_editor.widgetToImage().map(e->position());
  m_editor.update();
  e->accept();
}
void TextureSourceInteraction::onMouseReleaseEvent(QMouseEvent* e, InteractionState&) {
  if (e->button() != Qt::LeftButton || !m_dragging)
    return;
  e->accept();
  m_end = m_editor.widgetToImage().map(e->position());
  QRectF rect = QRectF(m_start, m_end).normalized();
  QPolygonF sample{rect.topLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()};
  try {
    if (rect.width() < 24 || rect.height() < 24)
      throw std::runtime_error("Texture fill: drag a source rectangle at least 24 pixels wide and high.");
    for (const auto& zone : m_editor.zones())
      validateTextureSource(m_editor.baseImage().size(), zone.spline()->toPolygon(), sample);
    QPolygonF original;
    for (auto point : sample)
      original << m_editor.toOriginal(point);
    m_properties->locateOrCreate<FillColorProperty>()->setTextureSource(original);
    m_properties->locateOrCreate<FillColorProperty>()->setAutomaticTextureSource(false);
    auto defaults = *m_properties;
    defaults.locateOrCreate<FillColorProperty>()->setNamedFillId(QString());
    m_editor.zones().setDefaultProperties(defaults);
    m_editor.zones().commit();
    finish();
  } catch (const std::exception& error) {
    m_dragging = false;
    m_editor.update();
    QMessageBox::warning(&m_editor, QObject::tr("Texture source"), QString::fromUtf8(error.what()));
  }
}
void TextureSourceInteraction::finish() {
  m_properties.reset();
  m_dragging = false;
  m_capture.release();
  m_cancel->setEnabled(false);
  makePeerPreceeder(*m_editor.context().createDefaultInteraction());
  unlink();
  m_editor.update();
}
}  // namespace output
