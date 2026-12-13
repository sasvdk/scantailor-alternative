// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "CollapsibleGroupBox.h"
#include "PaperTextureOptions.h"
class QCheckBox;
class QComboBox;
class QLineEdit;
class QSpinBox;
namespace output {
class PaperTextureWidget : public CollapsibleGroupBox {
  Q_OBJECT
 public:
  explicit PaperTextureWidget(QWidget* parent = nullptr, bool defaults = false);
  void setAvailable(bool available);
  void setOptions(const PaperTextureOptions& options);
  PaperTextureOptions options() const;
 signals:
  void changed();
  void applyRequested();

 private:
  void updateEnabled();
  QCheckBox* m_enabled;
  QComboBox* m_mode;
  QLineEdit *m_first, *m_second;
  QSpinBox* m_opacity;
  QWidget* m_controls;
  QWidget* m_secondRow;
  bool m_available = true;
  bool m_updating = false;
  bool m_defaults = false;
};
}  // namespace output
