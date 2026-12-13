// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Included only by check programs. The one definition of output::FillZoneEditor::TestAccess.
// Protected virtuals of the interaction classes are not here: call the public dispatchers of
// InteractionHandler (paint, mousePressEvent, ...) as production does. onPaint is the exception:
// FillZoneEditor derives from InteractionHandler protected, so its dispatcher is not reachable.

#include <QImage>
#include <QRect>
#include <QSize>
#include <set>

#include "FillZoneEditor.h"

namespace output {

class FillZoneEditor::TestAccess {
 public:
  // Texture preview.
  static void rebuildTexturePreview(FillZoneEditor& editor) { editor.rebuildTexturePreview(); }
  static const QImage& texturePreview(const FillZoneEditor& editor) { return editor.m_texturePreview; }
  static quint64 previewCompleted(const FillZoneEditor& editor) { return editor.m_previewCompleted; }
  static quint64 previewRevision(const FillZoneEditor& editor) { return editor.m_previewRevision->load(); }
  static QRect lastPreviewArea(const FillZoneEditor& editor) { return editor.m_lastPreviewArea; }
  static QSize interactivePreviewSize(const FillZoneEditor& editor) { return editor.interactivePreviewSize(); }

  // Named fills. namedBar is returned by reference: checks set it to nullptr to rebuild the bar.
  static QWidget*& namedBar(FillZoneEditor& editor) { return editor.m_namedBar; }
  static void refreshNamedFillBar(FillZoneEditor& editor) { editor.refreshNamedFillBar(); }
  static void showNamedFillScope(FillZoneEditor& editor, int slot, bool remove) {
    editor.showNamedFillScope(slot, remove);
  }
  static void applyNamedFill(FillZoneEditor& editor, int slot) { editor.applyNamedFill(slot); }
  static void applyNamedFillToPages(FillZoneEditor& editor, int slot, const std::set<PageId>& pages, bool remove) {
    editor.applyNamedFillToPages(slot, pages, remove);
  }

  // Zones.
  static void restoreSavedZones(FillZoneEditor& editor) { editor.restoreSavedZones(); }
  static void deleteAllFillZones(FillZoneEditor& editor) { editor.deleteAllFillZones(); }
  static void deleteAllProjectFillZones(FillZoneEditor& editor) { editor.deleteAllProjectFillZones(); }
  static Zone editableFillZone(const FillZoneEditor& editor, const Zone& zone, bool searchSamples = true) {
    return editor.editableFillZone(zone, searchSamples);
  }
  static InteractionHandler* joinConnected(FillZoneEditor& editor,
                                           const EditableZoneSet::Zone& zone,
                                           InteractionState& interaction) {
    return editor.joinConnected(zone, interaction);
  }
  static bool& texturedNewZones(FillZoneEditor& editor) { return editor.m_texturedNewZones; }

  // Texture source.
  static InteractionHandler* selectTextureSource(FillZoneEditor& editor,
                                                 const EditableZoneSet::Zone& zone,
                                                 InteractionState& interaction) {
    return editor.selectTextureSource(zone, interaction);
  }
  static bool& textureAllowed(FillZoneEditor& editor) { return editor.m_textureAllowed; }
  static void showTextureConversionScope(FillZoneEditor& editor) { editor.showTextureConversionScope(); }
  static InteractionHandler* configureTextureFeather(FillZoneEditor& editor,
                                                     const EditableZoneSet::Zone& zone,
                                                     InteractionState& interaction) {
    return editor.configureTextureFeather(zone, interaction);
  }
  static void onPaint(FillZoneEditor& editor, QPainter& painter, const InteractionState& interaction) {
    editor.onPaint(painter, interaction);
  }
  // InteractionHandler is a protected base of the editor, so the public base function is not reachable.
  static void makeFirstFollower(FillZoneEditor& editor, InteractionHandler& handler) {
    editor.makeFirstFollower(handler);
  }
};

}  // namespace output
