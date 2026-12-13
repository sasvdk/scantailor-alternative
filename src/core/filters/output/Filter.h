// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_OUTPUT_FILTER_H_
#define SCANTAILOR_OUTPUT_FILTER_H_

#include <QCoreApplication>
#include <QImage>
#include <memory>
#include <functional>

#include "AbstractFilter.h"
#include "PageSelectionAccessor.h"
#include "FillZonePropFactory.h"
#include "FilterResult.h"
#include "ImageViewTab.h"
#include "NonCopyable.h"
#include "PageView.h"
#include "PictureZonePropFactory.h"
#include "SafeDeletingQObjectPtr.h"

class PageSelectionAccessor;
class ThumbnailPixmapCache;
class OutputFileNameGenerator;
class QString;

namespace output {
class OptionsWidget;
class Task;
class CacheDrivenTask;
class Settings;

class Filter : public AbstractFilter {
  DECLARE_NON_COPYABLE(Filter)

  Q_DECLARE_TR_FUNCTIONS(output::Filter)
 public:
  // Read-only use (Project info window).
  const std::shared_ptr<Settings>& settings() const { return m_settings; }

  explicit Filter(const PageSelectionAccessor& pageSelectionAccessor);

  ~Filter() override;

  QString getName() const override;

  PageView getView() const override;

  void performRelinking(const AbstractRelinker& relinker) override;

  void preUpdateUI(FilterUiInterface* ui, const PageInfo& pageInfo) override;

  QDomElement saveSettings(const ProjectWriter& writer, QDomDocument& doc) const override;

  void loadSettings(const ProjectReader& reader, const QDomElement& filtersEl) override;

  void loadDefaultSettings(const PageInfo& pageInfo) override;

  std::shared_ptr<Task> createTask(const PageId& pageId,
                                   std::shared_ptr<ThumbnailPixmapCache> thumbnailCache,
                                   const OutputFileNameGenerator& outFileNameGen,
                                   bool batch,
                                   bool debug);

  std::shared_ptr<CacheDrivenTask> createCacheDrivenTask(const OutputFileNameGenerator& outFileNameGen);

  void setContentLayoutProvider(std::function<QString(const PageId&)> provider);
  const PageSelectionAccessor& pageSelectionAccessor() const { return m_pageSelectionAccessor; }
  OptionsWidget* optionsWidget();

  QWidget* optionsPanel() override;
  bool fillZoneTabActive();
  // The Output tab the next page shows (Alt+1 .. Alt+5 change it in the shown view); setLastTab()
  // only chooses it, for a stage that is not on screen.
  ImageViewTab lastTab() const;
  void setLastTab(ImageViewTab tab);
  // Connects OptionsWidget::fillZonesEdited(const PageId&) to receiver's slot (SLOT() string).
  void connectFillZonesEdited(QObject* receiver, const char* slot);
  // See OptionsWidget::markOutputRefreshed.
  void markOutputRefreshed(const PageId& page);

  std::vector<PageOrderOption> pageOrderOptions() const override;

  int selectedPageOrder() const override;

  void selectPageOrder(int option) override;

 private:
  void writePageSettings(QDomDocument& doc, QDomElement& filterEl, const PageId& pageId, int numericId) const;

  PageSelectionAccessor m_pageSelectionAccessor;
  std::shared_ptr<Settings> m_settings;
  SafeDeletingQObjectPtr<OptionsWidget> m_optionsWidget;
  PictureZonePropFactory m_pictureZonePropFactory;
  FillZonePropFactory m_fillZonePropFactory;
  std::vector<PageOrderOption> m_pageOrderOptions;
  int m_selectedPageOrder;
};
}  // namespace output
#endif  // ifndef SCANTAILOR_OUTPUT_FILTER_H_
