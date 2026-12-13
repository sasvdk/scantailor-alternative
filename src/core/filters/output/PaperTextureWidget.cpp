#include <QFileInfo>
#include "DisabledReason.h"
#include <QDir>
// SPDX-License-Identifier: GPL-3.0-or-later
#include "PaperTextureWidget.h"
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QSpinBox>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
namespace output {
PaperTextureWidget::PaperTextureWidget(QWidget* parent, bool defaults)
    : CollapsibleGroupBox(tr("Replace background"), parent), m_defaults(defaults) {
  setObjectName("paperTextureWidget");
  if (defaults)
    setCollapsible(false);
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(9, 14, 9, 9);
  m_enabled = new QCheckBox(tr("Enable background replacement"), this);
  m_enabled->setObjectName("paperTextureEnabled");
  layout->addWidget(m_enabled);
  if (!defaults) {
    auto* shared = new QLabel(tr("Background images are shared by all pages in this project."), this);
    shared->setWordWrap(true);
    layout->addWidget(shared);
    m_enabled->setToolTip(
        tr("Enable or disable replacement for this page. Use Apply to… to copy this choice and ink opacity to other "
           "pages."));
  }
  m_controls = new QWidget(this);
  layout->addWidget(m_controls);
  auto* inner = new QVBoxLayout(m_controls);
  inner->setContentsMargins(0, 0, 0, 0);
  m_mode = new QComboBox(m_controls);
  m_mode->setObjectName("paperTextureMode");
  m_mode->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  m_mode->setMinimumContentsLength(12);
  m_mode->addItems({tr("One background image"), tr("Two background images")});
  m_mode->setItemData(0, tr("Use image 1 for all pages with background replacement enabled."), Qt::ToolTipRole);
  m_mode->setItemData(1,
                      tr("Alternate images by project page order: image 1 for odd pages, image 2 for even pages. The "
                         "first project page is odd."),
                      Qt::ToolTipRole);
  inner->addWidget(m_mode);
  auto row = [&](int number, QLineEdit*& field) {
    auto* widget = new QWidget(m_controls);
    auto* horizontal = new QHBoxLayout(widget);
    horizontal->setContentsMargins(10, 0, 0, 0);
    horizontal->setSpacing(5);
    auto* label = new QLabel(QString::number(number), widget);
    label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    horizontal->addWidget(label);
    field = new QLineEdit(widget);
    field->setReadOnly(true);
    field->setMinimumWidth(50);
    field->setPlaceholderText(tr("Choose background…"));
    horizontal->addWidget(field, 1);
    auto* browse = new QPushButton(QString::fromUtf8("\u2026"), widget);
    browse->setObjectName(QString("paperTextureBrowse%1").arg(number));
    browse->setMinimumWidth(0);
    browse->setMaximumWidth(36);
    browse->setStyleSheet("QPushButton { min-width: 22px; max-width: 22px; padding-left: 4px; padding-right: 4px; }");
    browse->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    browse->setToolTip(tr("Choose background image %1").arg(number));
    browse->setAccessibleName(tr("Choose background image %1").arg(number));
    field->setAccessibleName(tr("Background image %1").arg(number));
    horizontal->addWidget(browse);
    connect(browse, &QPushButton::clicked, this, [this, field] {
      QString path = QFileDialog::getOpenFileName(
          this, tr("Choose background image"), field->property("backgroundPath").toString(),
          tr("Background images (*.tif *.tiff *.png *.jpg *.jpeg *.bmp *.psd)"));
      if (!path.isEmpty()) {
        field->setProperty("backgroundPath", path);
        field->setText(QFileInfo(path).fileName());
        field->setToolTip(QDir::toNativeSeparators(path));
        emit changed();
      }
    });
    connect(field, &QLineEdit::editingFinished, this, [this] {
      if (!m_updating)
        emit changed();
    });
    inner->addWidget(widget);
    return widget;
  };
  row(1, m_first);
  m_first->setObjectName("paperTextureFirst");
  m_secondRow = row(2, m_second);
  m_second->setObjectName("paperTextureSecond");
  auto* opacityRow = new QHBoxLayout;
  opacityRow->addWidget(new QLabel(tr("Ink opacity"), this));
  m_opacity = new QSpinBox(this);
  m_opacity->setObjectName("paperTextureOpacity");
  m_opacity->setRange(0, 100);
  m_opacity->setValue(89);
  m_opacity->setSuffix(" %");
  m_opacity->setToolTip(tr("89% follows the Photoshop action. Higher values keep ink darker."));
  opacityRow->addWidget(m_opacity);
  inner->addLayout(opacityRow);
  setToolTip(
      tr("Background images are shared by the whole project. Enable replacement and ink opacity are per-page settings. "
         "Fits the whole page without stretching. First project page is odd. Output with a background image is 24-bit "
         "RGB."));
  if (!defaults) {
    auto* apply = new QPushButton(tr("Apply to…"), this);
    layout->addWidget(apply);
    connect(apply, &QPushButton::clicked, this, &PaperTextureWidget::applyRequested);
  }
  connect(m_enabled, &QCheckBox::toggled, this, [this] {
    updateEnabled();
    if (!m_updating)
      emit changed();
  });
  connect(m_mode, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
    updateEnabled();
    if (!m_updating)
      emit changed();
  });
  connect(m_opacity, qOverload<int>(&QSpinBox::valueChanged), this, [this] {
    if (!m_updating)
      emit changed();
  });
  updateEnabled();
}
void PaperTextureWidget::setAvailable(bool available) {
  // Disabled controls say why (UI-023, 1.0.65).
  const QString reason = tr("Available in color to grayscale mode, with Paper cleanup turned on.");
  setDisabledReason(this, reason);
  setDisabledReason(m_enabled, reason);
  for (auto* button : findChildren<QPushButton*>(QString(), Qt::FindDirectChildrenOnly))
    setDisabledReason(button, reason);
  setDisabledReason(m_controls, tr("Turn on “Enable background replacement” first."));
  m_available = available;
  setEnabled(available);
  m_enabled->setEnabled(available);
  for (auto* button : findChildren<QPushButton*>(QString(), Qt::FindDirectChildrenOnly))
    button->setEnabled(available);
  updateEnabled();
}
void PaperTextureWidget::updateEnabled() {
  m_mode->setToolTip(m_mode->currentData(Qt::ToolTipRole).toString());
  m_controls->setEnabled(m_available && m_enabled->isChecked());
  m_secondRow->setVisible(m_mode->currentIndex() == 1);
}
void PaperTextureWidget::setOptions(const PaperTextureOptions& t) {
  m_updating = true;
  m_enabled->setChecked(t.enabled && !t.skip);
  m_mode->setCurrentIndex(t.twoBackgrounds ? 1 : 0);
  m_first->setProperty("backgroundPath", t.first);
  m_first->setText(QFileInfo(t.first).fileName());
  m_first->setToolTip(QDir::toNativeSeparators(t.first));
  m_second->setProperty("backgroundPath", t.second);
  m_second->setText(QFileInfo(t.second).fileName());
  m_second->setToolTip(QDir::toNativeSeparators(t.second));
  m_opacity->setValue(t.opacity);
  updateEnabled();
  m_updating = false;
}
PaperTextureOptions PaperTextureWidget::options() const {
  PaperTextureOptions t;
  t.enabled = m_enabled->isChecked();
  t.twoBackgrounds = m_mode->currentIndex() == 1;
  t.skip = false;
  t.first = m_first->property("backgroundPath").toString();
  t.second = m_second->property("backgroundPath").toString();
  t.opacity = m_opacity->value();
  return t;
}
}  // namespace output
