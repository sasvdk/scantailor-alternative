// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_SELECT_CONTENT_OPTIONSWIDGET_H_
#define SCANTAILOR_SELECT_CONTENT_OPTIONSWIDGET_H_

#include <AutoManualMode.h>
#include <UnitsListener.h>
#include <core/ConnectionManager.h>

#include <QRectF>
#include <QSizeF>
#include <QTimer>
#include <list>
#include <functional>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QToolButton>
#include <memory>

#include "Dependencies.h"
#include "FilterOptionsWidget.h"
#include "PageId.h"
#include "PageSelectionAccessor.h"
#include "Params.h"
#include "PhysSizeCalc.h"
#include "ui_OptionsWidget.h"

namespace select_content {
class Settings;

class OptionsWidget : public FilterOptionsWidget, public UnitsListener, private Ui::OptionsWidget {
  Q_OBJECT
 public:
  class UiData {
    // Member-wise copying is OK.
   public:
    UiData();

    ~UiData();

    void setSizeCalc(const PhysSizeCalc& calc);

    void setContentRect(const QRectF& contentRect);

    void setPageRect(const QRectF& contentRect);

    const QRectF& contentRect() const;

    const QRectF& pageRect() const;

    QSizeF contentSizeMM() const;

    void setDependencies(const Dependencies& deps);

    const Dependencies& dependencies() const;

    void setContentDetectionMode(AutoManualMode mode);

    void setPageDetectionMode(AutoManualMode mode);

    bool isFineTuningCornersEnabled() const;

    void setFineTuneCornersEnabled(bool fineTune);

    AutoManualMode contentDetectionMode() const;

    AutoManualMode pageDetectionMode() const;

    void setTrim(const Margins& trimMm, const QRectF& untrimmedContentRect) {
      m_trimMm = trimMm;
      m_untrimmedContentRect = untrimmedContentRect;
    }

    const Margins& trimMm() const { return m_trimMm; }

    const QRectF& untrimmedContentRect() const { return m_untrimmedContentRect; }

   private:
    Margins m_trimMm;
    QRectF m_untrimmedContentRect;
    QRectF m_contentRect;  // In virtual image coordinates.
    QRectF m_pageRect;
    PhysSizeCalc m_sizeCalc;
    Dependencies m_deps;
    AutoManualMode m_contentDetectionMode;
    AutoManualMode m_pageDetectionMode;
    bool m_fineTuneCornersEnabled;
  };


  OptionsWidget(std::shared_ptr<Settings> settings, const PageSelectionAccessor& pageSelectionAccessor);

  ~OptionsWidget() override;
  void setSizeReferenceProvider(std::function<bool(const PageId&)> get, std::function<void(const PageId&, bool)> set) {
    m_getReference = std::move(get);
    m_setReference = std::move(set);
  }
  void setGeometryHandler(std::function<void(const std::set<PageId>&, int)> handler) {
    m_geometry = std::move(handler);
  }

 private:
  /** Runs a Geometry action (0 auto deskew, 1 auto oblique, 2 reset) on \p pages. */
  void runGeometry(const std::set<PageId>& pages, int action);
  std::function<void(const std::set<PageId>&, int)> m_geometry;
  QCheckBox* m_redetect = nullptr;
  // UI-022 (1.0.67): the page's current rotation and oblique, read-only, with a link to Deskew.
 public:
  void setGeometryInfoProvider(std::function<QString(const PageId&)> provider) {
    m_geometryInfo = std::move(provider);
    updateGeometryInfo();
  }

 private:
  std::function<QString(const PageId&)> m_geometryInfo;
  QLabel* m_geometryValues = nullptr;
  QLabel* m_editInDeskew = nullptr;
  void updateGeometryInfo();
  QWidget* m_pageBoxSection = nullptr;
  QWidget* m_contentBoxSection = nullptr;
  void setBoxesUpdatesEnabled(bool enabled);
  QCheckBox* m_reference = nullptr;
  std::function<bool(const PageId&)> m_getReference;
  std::function<void(const PageId&, bool)> m_setReference;

  // Trim panel: trims the content box per side, in millimetres, measured from the untrimmed box.
  void buildTrimPanel();
  Margins trimFromFields() const;
  void showTrim(const Margins& trimMm);
  void trimFieldChanged(QDoubleSpinBox* changed);
  /** Sets \p trimMm on \p pages; returns how many pages were skipped (no content box). */
  int applyTrim(const std::set<PageId>& pages, const Margins& trimMm);
  QDoubleSpinBox* m_trimTop = nullptr;
  QDoubleSpinBox* m_trimBottom = nullptr;
  QDoubleSpinBox* m_trimLeft = nullptr;
  QDoubleSpinBox* m_trimRight = nullptr;
  QToolButton* m_trimTopBottomLink = nullptr;
  QToolButton* m_trimLeftRightLink = nullptr;
  bool m_trimTopBottomLinked = true;
  bool m_trimLeftRightLinked = true;
  // Field changes are collected for a moment and applied together (typing "16" is one change),
  // and wait while the page is still loading instead of being dropped (1.0.61).
  QTimer m_trimApply;
  PageId m_trimPage;  // the page the pending change was typed for
  Margins m_trimValue;
  void applyTrimToCurrentPage();

 public:
  void preUpdateUI(const PageInfo& pageInfo);

  void postUpdateUI(const UiData& uiData);

  void onUnitsChanged(Units units) override;

 public slots:

  void manualContentRectSet(const QRectF& contentRect);

  void manualPageRectSet(const QRectF& pageRect);

  void updatePageRectSize(const QSizeF& size);

 signals:

  void pageRectChangedLocally(const QRectF& pageRect);

  /** The Trim panel changed the current page's content box (shown without a reload). */
  void contentRectChangedLocally(const QRectF& contentRect);

  void pageRectStateChanged(bool state);

 private slots:

  void showApplyToDialog();

  void showApplyBoxDialog(bool pageBox);

  void applySelection(const std::set<PageId>& pages, bool applyContentBox, bool applyPageBox);

  void contentDetectToggled(AutoManualMode mode);

  void pageDetectToggled(AutoManualMode mode);

  void fineTuningChanged(bool checked);

  void dimensionsChangedLocally(double);

 private:
  void updateContentModeIndication(AutoManualMode mode);

  void updatePageModeIndication(AutoManualMode mode);

  void updatePageDetectOptionsDisplay();

  void commitCurrentParams();

  void updateDependenciesIfNecessary();

  void setupUiConnections();

  std::shared_ptr<Settings> m_settings;
  UiData m_uiData;
  PageSelectionAccessor m_pageSelectionAccessor;
  PageId m_pageId;
  Dpi m_dpi;
  bool m_contentAutoRequested = false;
  QTimer m_showBusyOptions;

  ConnectionManager m_connectionManager;
};


inline void OptionsWidget::UiData::setSizeCalc(const PhysSizeCalc& calc) {
  m_sizeCalc = calc;
}

inline void OptionsWidget::UiData::setContentRect(const QRectF& contentRect) {
  m_contentRect = contentRect;
}

inline const QRectF& OptionsWidget::UiData::contentRect() const {
  return m_contentRect;
}

inline void OptionsWidget::UiData::setPageRect(const QRectF& pageRect) {
  m_pageRect = pageRect;
}

inline const QRectF& OptionsWidget::UiData::pageRect() const {
  return m_pageRect;
}

inline QSizeF OptionsWidget::UiData::contentSizeMM() const {
  return m_sizeCalc.sizeMM(m_contentRect);
}

inline void OptionsWidget::UiData::setDependencies(const Dependencies& deps) {
  m_deps = deps;
}

inline const Dependencies& OptionsWidget::UiData::dependencies() const {
  return m_deps;
}

inline void OptionsWidget::UiData::setContentDetectionMode(AutoManualMode mode) {
  m_contentDetectionMode = mode;
}

inline AutoManualMode OptionsWidget::UiData::contentDetectionMode() const {
  return m_contentDetectionMode;
}

inline void OptionsWidget::UiData::setPageDetectionMode(AutoManualMode mode) {
  m_pageDetectionMode = mode;
}

inline AutoManualMode OptionsWidget::UiData::pageDetectionMode() const {
  return m_pageDetectionMode;
}
inline void OptionsWidget::UiData::setFineTuneCornersEnabled(bool fineTune) {
  m_fineTuneCornersEnabled = fineTune;
}

inline bool OptionsWidget::UiData::isFineTuningCornersEnabled() const {
  return m_fineTuneCornersEnabled;
}
}  // namespace select_content
#endif  // ifndef SCANTAILOR_SELECT_CONTENT_OPTIONSWIDGET_H_
