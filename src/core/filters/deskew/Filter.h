// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_DESKEW_FILTER_H_
#define SCANTAILOR_DESKEW_FILTER_H_

#include <QCoreApplication>
#include <memory>

#include "AbstractFilter.h"
#include "FilterResult.h"
#include "NonCopyable.h"
#include "PageView.h"
#include "SafeDeletingQObjectPtr.h"
#include "Settings.h"

class QString;
class PageSelectionAccessor;
class ImageSettings;

namespace select_content {
class Task;
class CacheDrivenTask;
}  // namespace select_content

namespace deskew {
class OptionsWidget;
class Task;
class CacheDrivenTask;
class Settings;

class Filter : public AbstractFilter {
  DECLARE_NON_COPYABLE(Filter)

  Q_DECLARE_TR_FUNCTIONS(deskew::Filter)
 public:
  // Read-only use (Project info window).
  const std::shared_ptr<Settings>& settings() const { return m_settings; }
  // Read-only use: the light-on-dark detection per page (thumbnail filter, 1.0.93).
  const std::shared_ptr<ImageSettings>& imageSettings() const { return m_imageSettings; }

  explicit Filter(const PageSelectionAccessor& pageSelectionAccessor);

  ~Filter() override;

  QString getName() const override;

  PageView getView() const override;

  void performRelinking(const AbstractRelinker& relinker) override;

  void preUpdateUI(FilterUiInterface* ui, const PageInfo& pageInfo) override;

  QDomElement saveSettings(const ProjectWriter& writer, QDomDocument& doc) const override;

  void loadSettings(const ProjectReader& reader, const QDomElement& filtersEl) override;

  void loadDefaultSettings(const PageInfo& pageInfo) override;

  /** What applyGeometry() does to each page. */
  enum class GeometryAction { AutoDeskew, AutoOblique, Reset };

  /**
   * Changes the deskew settings of \p pages as the Deskew stage would:
   * AutoDeskew detects rotation and oblique, AutoOblique keeps the rotation and
   * detects the oblique, Reset sets both to 0 (Manual) and drops the frame.
   * Used from Select Content; the pages are processed again when shown.
   */
  void applyGeometry(const std::set<PageId>& pages, GeometryAction action);

  /** The page's deskew settings, or null if it has none yet. */
  std::unique_ptr<Params> pageParams(const PageId& pageId) const;

  std::shared_ptr<Task> createTask(const PageId& pageId,
                                   std::shared_ptr<select_content::Task> nextTask,
                                   bool batchProcessing,
                                   bool debug);

  std::shared_ptr<CacheDrivenTask> createCacheDrivenTask(std::shared_ptr<select_content::CacheDrivenTask> nextTask);

  OptionsWidget* optionsWidget();

  QWidget* optionsPanel() override;

  std::vector<PageOrderOption> pageOrderOptions() const override;

  int selectedPageOrder() const override;

  void selectPageOrder(int option) override;

 private:
  void writeParams(QDomDocument& doc, QDomElement& filterEl, const PageId& pageId, int numericId) const;

  void saveImageSettings(const ProjectWriter& writer, QDomDocument& doc, QDomElement& filterEl) const;

  void writeImageParams(QDomDocument& doc, QDomElement& filterEl, const PageId& pageId, int numericId) const;

  void loadImageSettings(const ProjectReader& reader, const QDomElement& imageSettingsEl);

  std::shared_ptr<Settings> m_settings;
  std::shared_ptr<ImageSettings> m_imageSettings;
  SafeDeletingQObjectPtr<OptionsWidget> m_optionsWidget;
  std::vector<PageOrderOption> m_pageOrderOptions;
  int m_selectedPageOrder;
};
}  // namespace deskew
#endif  // ifndef SCANTAILOR_DESKEW_FILTER_H_
