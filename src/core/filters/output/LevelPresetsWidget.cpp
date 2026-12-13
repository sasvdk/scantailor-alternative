// SPDX-License-Identifier: GPL-3.0-or-later
#include "LevelPresetsWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QVBoxLayout>

namespace output {
namespace {
void selectValue(QComboBox* box, int value) {
  int index = box->findData(value);
  if (index < 0) {
    // A value from a project made elsewhere: shown as it is.
    box->addItem(QString::number(value), value);
    index = box->count() - 1;
  }
  box->setCurrentIndex(index);
}
}  // namespace

LevelPresetsWidget::LevelPresetsWidget(QWidget* parent) : CollapsibleGroupBox(tr("Level presets"), parent) {
  setObjectName("levelPresetsWidget");
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(9, 14, 9, 9);
  m_enabled = new QCheckBox(tr("Lighten with level presets"), this);
  m_enabled->setObjectName("levelPresetsEnabled");
  layout->addWidget(m_enabled);

  m_controls = new QWidget(this);
  layout->addWidget(m_controls);
  auto* form = new QFormLayout(m_controls);
  form->setContentsMargins(0, 0, 0, 0);

  m_lighten = new QComboBox(m_controls);
  m_lighten->setObjectName("levelPresetsLighten");
  m_lighten->addItem(tr("Off"), 0);
  for (int v = 20; v <= 70; v += 10)
    m_lighten->addItem(QString::number(v), v);
  m_lighten->setToolTip(
      tr("Step 1: the Levels white slider moved in by this much (Photoshop Levels, input white 255 minus the value). "
         "Higher values lighten more."));
  form->addRow(tr("Lighten paper"), m_lighten);

  m_autoContrast = new QCheckBox(tr("Auto contrast"), m_controls);
  m_autoContrast->setObjectName("levelPresetsAutoContrast");
  m_autoContrast->setToolTip(
      tr("Step 2: stretches the darkest ink to black, measured on each page as Photoshop's Auto Contrast does. Blank "
         "pages, which have nothing to measure, get the black point of a typical text page."));
  form->addRow(QString(), m_autoContrast);

  m_midtones = new QComboBox(m_controls);
  m_midtones->setObjectName("levelPresetsMidtones");
  m_midtones->addItem(tr("Off"), 0);
  for (int v : {25, 50, 75})
    m_midtones->addItem(QString::number(v), v);
  m_midtones->setToolTip(
      tr("Step 2, after Auto contrast: the Levels middle slider moved left by this much. Higher values lighten the "
         "gray tones more."));
  form->addRow(tr("Midtones"), m_midtones);

  m_darkenInk = new QComboBox(m_controls);
  m_darkenInk->setObjectName("levelPresetsDarkenInk");
  m_darkenInk->addItem(tr("Off"), 0);
  for (int v : {25, 50, 75, 100})
    m_darkenInk->addItem(QString::number(v), v);
  m_darkenInk->setToolTip(tr(
      "Last step: pulls dark ink towards black. Paper and light tones keep their color. Higher values darken more."));
  form->addRow(tr("Darken ink"), m_darkenInk);

  auto* note = new QLabel(tr("Experimental. Works on color and mixed output."), this);
  note->setWordWrap(true);
  note->setObjectName("levelPresetsNote");
  layout->addWidget(note);
  setToolTip(
      tr("Recreates a Photoshop lightening routine: Levels white point, then Auto Contrast and a midtone shift."));

  auto emitChanged = [this] {
    updateEnabled();
    if (!m_updating)
      emit changed();
  };
  connect(m_enabled, &QCheckBox::toggled, this, emitChanged);
  connect(m_autoContrast, &QCheckBox::toggled, this, emitChanged);
  connect(m_lighten, qOverload<int>(&QComboBox::currentIndexChanged), this, emitChanged);
  connect(m_midtones, qOverload<int>(&QComboBox::currentIndexChanged), this, emitChanged);
  connect(m_darkenInk, qOverload<int>(&QComboBox::currentIndexChanged), this, emitChanged);
  setOptions(LevelPresetOptions());
}

void LevelPresetsWidget::setOptions(const LevelPresetOptions& options) {
  m_updating = true;
  m_enabled->setChecked(options.enabled);
  selectValue(m_lighten, options.lighten);
  m_autoContrast->setChecked(options.autoContrast);
  selectValue(m_midtones, options.midtones);
  selectValue(m_darkenInk, options.darkenInk);
  m_updating = false;
  updateEnabled();
}

LevelPresetOptions LevelPresetsWidget::options() const {
  LevelPresetOptions options;
  options.enabled = m_enabled->isChecked();
  options.lighten = m_lighten->currentData().toInt();
  options.autoContrast = m_autoContrast->isChecked();
  options.midtones = m_midtones->currentData().toInt();
  options.darkenInk = m_darkenInk->currentData().toInt();
  return options;
}

void LevelPresetsWidget::updateEnabled() {
  m_controls->setEnabled(m_enabled->isChecked());
}
}  // namespace output
