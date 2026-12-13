// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "CollapsibleGroupBox.h"
#include "LevelPresetOptions.h"
class QCheckBox;
class QComboBox;
class QLabel;
namespace output {
// Experimental: Output panel for the Level presets (Settings > Miscellaneous).
class LevelPresetsWidget : public CollapsibleGroupBox {
  Q_OBJECT
 public:
  explicit LevelPresetsWidget(QWidget* parent = nullptr);
  void setOptions(const LevelPresetOptions& options);
  LevelPresetOptions options() const;
 signals:
  void changed();

 private:
  void updateEnabled();
  QCheckBox* m_enabled;
  QComboBox* m_lighten;
  QCheckBox* m_autoContrast;
  QComboBox* m_midtones;
  QComboBox* m_darkenInk;
  QWidget* m_controls;
  bool m_updating = false;
};
}  // namespace output
