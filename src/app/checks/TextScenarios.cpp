// SPDX-License-Identifier: GPL-3.0-or-later
#include <BinaryImage.h>
#include <BinaryThreshold.h>
#include <GrayImage.h>
#include <SkewFinder.h>
#include <Transform.h>
#include <QAbstractScrollArea>
#include <QAbstractSlider>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDataStream>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QDomDocument>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QFile>
#include <QFontDatabase>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QGroupBox>
#include <QHeaderView>
#include <QHelpEvent>
#include <QImageReader>
#include <QImageWriter>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QLocale>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSpinBox>
#include <QStackedLayout>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyleOptionButton>
#include <QStyleOptionSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextStream>
#include <QThread>
#include <QToolButton>
#include <QToolTip>
#include <QTranslator>
#include <QWheelEvent>
#include <QtPdf/QPdfDocument>
#include <QtPdf/QPdfDocumentRenderOptions>
#include <chrono>
#include <cstring>
#include <iostream>
#include <map>
#include <set>
#include "Accent.h"
#include "Application.h"
#include "ApplicationSettings.h"
#include "AutoRemovingFile.h"
#include "BasicImageView.h"
#include "CollapsibleGroupBox.h"
#include "ColorSchemeManager.h"
#include "ComicBook.h"
#include "ComicBookDialog.h"
#include "ComicBookExporter.h"
#include "CompositeCacheDrivenTask.h"
#include "DarkColorScheme.h"
#include "DebugImages.h"
#include "DefaultParamsDialog.h"
#include "FilterData.h"
#include "FilterOptionsWidget.h"
#include "FixDpiDialog.h"
#include "IconProvider.h"
#include "ImageLoader.h"
#include "ImageViewBase.h"
#include "IncompleteThumbnail.h"
#include "LightColorScheme.h"
#include "MainWindow.h"
#include "MainWindowTestAccess.h"
#include "NewOpenProjectPanel.h"
#include "NullTaskStatus.h"
#include "OutputSectionHeader.h"
#include "PageJobScheduler.h"
#include "PagePreviewWindow.h"
#include "PdfImport.h"
#include "PdfImportDialog.h"
#include "ProcessingIndicationWidget.h"
#include "ProjectCreationContext.h"
#include "ProjectFilesDialog.h"
#include "ProjectPages.h"
#include "ProjectReader.h"
#include "ProjectSession.h"
#include "ProjectWriter.h"
#include "RecentProjects.h"
#include "RelinkingDialog.h"
#include "ScenarioHarness.h"
#include "ScenarioModes.h"
#include "SerializableSpline.h"
#include "SettingsDialog.h"
#include "ShowInExplorer.h"
#include "StageListView.h"
#include "StageSequence.h"
#include "StyledIconPack.h"
#include "ThumbnailDragDrop.h"
#include "ThumbnailPixmapCache.h"
#include "ThumbnailSequence.h"
#include "TiffWriter.h"
#include "UnitsProvider.h"
#include "XmlUnmarshaller.h"
#include "filters/deskew/Filter.h"
#include "filters/deskew/FrameMath.h"
#include "filters/deskew/ImageView.h"
#include "filters/deskew/ObliqueFinder.h"
#include "filters/deskew/Params.h"
#include "filters/output/CacheDrivenTask.h"
#include "filters/output/ColorParams.h"
#include "filters/output/FillColorProperty.h"
#include "filters/output/FillZoneComparator.h"
#include "filters/output/LevelPresetOptions.h"
#include "filters/output/LevelPresetsWidget.h"
#include "filters/output/OutputApplyScope.h"
#include "filters/output/OutputParams.h"
#include "filters/output/Settings.h"
#include "filters/output/editing/FillZoneEditor.h"
#include "filters/output/editing/IsolatedSpot.h"
#include "filters/output/editing/TabbedImageView.h"
#include "filters/select_content/ContentBoxFinder.h"
#include "filters/select_content/ImageView.h"
#include "version.h"

// UI consistency (1.0.65, audit UI-008/023/024/026/029/031 and the cross-application rules): every
// visible text, icon-only button and disabled control in the stages, the Output tabs, the menus and
// the main dialogs. Rules: "…" not "..." and no space before it; "×" in dimensions; US spelling;
// sentence case; icon-only buttons have a tooltip and an accessible name; disabled controls say why.
struct HomeScreenChecks::UiIssues {
  QStringList list;
  QSet<QString> seen;
  QStringList disabled;
  static QString plain(QString t) {
    t.replace("&&", "&");
    t.remove(QRegularExpression("<[^>]*>"));
    t.replace("&amp;", "&");
    t.replace("&nbsp;", " ");
    return t.simplified();
  }
  static bool titleCase(const QString& text) {
    static const QSet<QString> keep = [] {
      QSet<QString> k;
      for (const auto& w :
           QStringLiteral("ScanTailor Alternative DPI TIFF TIF PNG JPG JPEG PDF CBZ CBR DjVu OpenGL CPU GPU RAM OK "
                          "ComicInfo Explorer Windows Qt Ctrl Shift Alt Esc Home End PgUp PgDown PgDn Enter Tab Del "
                          "Fix Orientation Split Pages Deskew Select Content Margins Output Sauvola Wolf Otsu "
                          "Bradley EdgeDiv Savitzky Golay Gaussian Frame Grid Auto Manual Off On L R I II X Y FC IFC "
                          "IBC BC Thumbnails Fill Zones Default Parameters Picture Dewarping Despeckling Undo Redo "
                          "Advanced Lead Joseph Artsimovich Tools Photoshop Hebrew Arabic Ctrl-click Shift-drag")
               .split(' '))
        k << w;
      return k;
    }();
    for (const QString& sentence : text.split(QRegularExpression("[.:!?•;()\\[\\]\"“”]|\\s-\\s"), Qt::SkipEmptyParts)) {
      QStringList words;
      auto it = QRegularExpression("[A-Za-z][A-Za-z'&-]*").globalMatch(sentence);
      while (it.hasNext())
        words << it.next().captured();
      if (words.size() < 2 || sentence.size() > 60)
        continue;
      int caps = 0, lower = 0;
      for (int i = 1; i < words.size(); ++i) {
        const QString& w = words[i];
        if (keep.contains(w) || keep.contains(w.section(QChar(0x2d), 0, 0)) || w == w.toUpper())
          continue;
        if (w[0].isUpper())
          ++caps;
        else
          ++lower;
      }
      if (caps >= 1 && (caps >= lower || words.size() <= 4))
        return true;
    }
    return false;
  }
  void text(const QString& where, const QString& raw) {
    const QString t = plain(raw);
    if (t.isEmpty())
      return;
    // A file path in a tooltip is data, not wording: the folder names of the machine must not decide any rule.
    // A Windows path (C:\ or C:/) or an absolute Unix path, to the end of its line. GitHub's Mac temp folders have
    // names such as "xlpmsm3s0x30", which the dimension rule read as "0x3".
    static const QRegularExpression filePath("(?:[A-Za-z]:[\\\\/]|(?<![\\w.])/(?=[^\\s/]))[^\\n]*");
    const QString wording = QString(t).remove(filePath);
    auto add = [&](const char* rule) {
      const QString line = QString("%1: %2: \"%3\"").arg(where, rule, t.left(90));
      if (!seen.contains(line)) {
        seen << line;
        list << line;
      }
    };
    if (wording.contains("...") || wording.contains(QString(" ") + QChar(0x2026)))
      add("ellipsis");
    if (wording.contains(QRegularExpression("\\d\\s*x\\s*\\d")))
      add("dimension x");
    if (wording.contains(QRegularExpression(
            "\\b(\\w*colour\\w*|centre\\w*|\\w*metres?|grey\\w*|behaviour\\w*|\\w*isation|artefact\\w*|cancelled|"
            "favour\\w*|labelled|(normal|optim|recogn|initial|organ|custom|minim|maxim|synchron|visual|colour|real|"
            "util|summar|special|categor|prior)is(e|es|ed|ing))\\b",
            QRegularExpression::CaseInsensitiveOption)))
      add("UK spelling");
    if (wording.contains(QRegularExpression("\\b(B&W|b&w|BW|Scan Tailor|DJVU|[Ff]ilter options|Relinking)\\b")))
      add("glossary");
    if (titleCase(wording))
      add("Title Case");
  }
  static bool control(QWidget* w) {
    return qobject_cast<QAbstractButton*>(w) || qobject_cast<QComboBox*>(w) || qobject_cast<QAbstractSpinBox*>(w)
           || qobject_cast<QLineEdit*>(w) || qobject_cast<QAbstractSlider*>(w);
  }
  void widgets(QWidget* top, const QString& where) {
    QList<QWidget*> all = top->findChildren<QWidget*>();
    all.prepend(top);
    text(where + " title", top->windowTitle());
    for (QWidget* w : all) {
      if (w != top && !w->isVisibleTo(top))
        continue;
      if (w->objectName().startsWith("qt_") || qobject_cast<QScrollBar*>(w)
          || (w->parentWidget()
              && (qobject_cast<QTabBar*>(w->parentWidget()) || qobject_cast<QAbstractSpinBox*>(w->parentWidget())
                  || qobject_cast<QComboBox*>(w->parentWidget()))))
        continue;
      const QString name
          = where + " " + (w->objectName().isEmpty() ? QString(w->metaObject()->className()) : w->objectName());
      if (!w->objectName().startsWith("namedFillSlot"))
        text(name + " tooltip", w->toolTip());  // preset names are the user's own
      if (auto* l = qobject_cast<QLabel*>(w))
        text(name, l->text());
      if (auto* g = qobject_cast<QGroupBox*>(w))
        text(name, g->title());
      if (auto* e = qobject_cast<QLineEdit*>(w))
        text(name + " placeholder", e->placeholderText());
      if (auto* c = qobject_cast<QComboBox*>(w))
        for (int i = 0; i < c->count(); ++i)
          text(name + " item", c->itemText(i));
      if (auto* b = qobject_cast<QTabBar*>(w))
        for (int i = 0; i < b->count(); ++i) {
          text(name + " tab", b->tabText(i));
          text(name + " tab tooltip", b->tabToolTip(i));
        }
      if (auto* b = qobject_cast<QAbstractButton*>(w)) {
        text(name, b->text());
        const QString shown = b->text().trimmed();
        if (!qobject_cast<QCheckBox*>(b) && !qobject_cast<QRadioButton*>(b)
            && (shown.isEmpty() || shown == "..." || shown == QString(QChar(0x2026)))) {
          if (b->toolTip().trimmed().isEmpty())
            list << name + ": icon-only button without tooltip";
          if (b->accessibleName().trimmed().isEmpty())
            list << name + ": icon-only button without accessible name";
        }
      }
      if (control(w) && !w->isEnabled()) {
        // The reason belongs to the widget that was disabled: the control itself or the ancestor
        // with WA_ForceDisabled. It is set with setDisabledReason() or worded as a condition.
        QWidget* cause = w;
        while (cause && !cause->testAttribute(Qt::WA_ForceDisabled))
          cause = (cause == top ? nullptr : cause->parentWidget());
        if (!cause)
          continue;  // the whole window or dialog is disabled
        static const QRegularExpression condition(
            "^(Available|Used when|Used with|Not used|Not available|Turn on|Turn "
            "off|Select|Choose|Only|Requires|Change|Some pages)|first\\.|while ",
            QRegularExpression::CaseInsensitiveOption);
        const QString tip = plain(cause->toolTip());
        const QString causeName = cause == w
                                      ? QString()
                                      : " (via "
                                            + (cause->objectName().isEmpty() ? QString(cause->metaObject()->className())
                                                                             : cause->objectName())
                                            + ")";
        if (cause->property("disabledReason").isValid() || tip.contains(condition))
          disabled << name + causeName + ": " + tip.left(120);
        else
          list << name + causeName + ": disabled without a reason"
                      + (tip.isEmpty() ? QString() : " (tooltip: " + tip.left(60) + ")");
      }
    }
  }
  void menus(QMenuBar* bar) {
    std::function<void(QMenu*, QString)> walk = [&](QMenu* m, const QString& path) {
      for (QAction* a : m->actions()) {
        if (a->isSeparator())
          continue;
        const QString t = QString(a->text()).remove('&');
        text(path + " > " + t, t);
        text(path + " > " + t + " tooltip", a->toolTip() == QString(a->text()).remove('&') ? QString() : a->toolTip());
        if (a->menu())
          walk(a->menu(), path + " > " + t);
      }
    };
    for (QAction* a : bar->actions())
      if (a->menu())
        walk(a->menu(), QString(a->text()).remove('&'));
  }
};

using namespace std::chrono_literals;
using Access = MainWindow::TestAccess;
using scenario::child;
using scenario::settle;
using scenario::waitForIdle;
using scenario::waitUntil;

void HomeScreenChecks::uiConsistency(MainWindow& window, const QString& path) {
  window.show();
  window.openProject(path);
  settle();
  waitForIdle(window, 30s, "the UI consistency check");
  window.resize(1600, 1000);
  auto& filterDock = *child<QDockWidget>(window, "filterDockWidget");
  auto& filterOptions = *child<QWidget>(window, "filterOptions");
  window.resizeDocks({&filterDock}, {360}, Qt::Horizontal);
  settle();
  UiIssues issues;
  QAction* stages[6];
  for (int i = 0; i < 6; ++i)
    stages[i] = child<QAction>(window, QString("actionSwitchFilter%1").arg(i + 1));
  for (int i = 0; i < 6; ++i) {
    stages[i]->trigger();
    waitForIdle(window, 30s, "the UI consistency check");
    for (auto* g : filterOptions.findChildren<CollapsibleGroupBox*>())
      if (g->isCollapsed()) {
        g->setCollapsed(false);
      }
    settle();
    issues.widgets(&window, QString("stage %1").arg(i + 1));
    if (!qEnvironmentVariable("STA_UI_SHOTS").isEmpty()) {
      QDir().mkpath(qEnvironmentVariable("STA_UI_SHOTS"));
      window.grab().save(QString("%1/stage%2.png").arg(qEnvironmentVariable("STA_UI_SHOTS")).arg(i + 1));
    }
    // UI-002 (1.0.67): at the narrowest panel nothing sticks out past the edge or is squeezed.
    {
      window.resizeDocks({&filterDock}, {1}, Qt::Horizontal);
      settle();
      auto* area = filterOptions.findChild<QScrollArea*>();
      QWidget* view = area ? area->viewport() : &filterOptions;
      const int edge = view->width();
      int widest = 0;
      for (auto* w : view->findChildren<QWidget*>()) {
        if (!w->isVisibleTo(view) || w->width() <= 0 || qobject_cast<QScrollBar*>(w)
            || w->objectName().startsWith("qt_"))
          continue;
        if (w->parentWidget()
            && (qobject_cast<QAbstractSpinBox*>(w->parentWidget()) || qobject_cast<QComboBox*>(w->parentWidget())))
          continue;
        const int right = w->mapTo(view, QPoint(w->width(), 0)).x();
        widest = std::max(widest, right);
        const QString name
            = QString("stage %1 at %2 px: %3")
                  .arg(i + 1)
                  .arg(edge)
                  .arg(w->objectName().isEmpty() ? QString(w->metaObject()->className()) : w->objectName());
        if (right > edge + 1)
          issues.list << name + QString(" sticks out by %1 px").arg(right - edge);
        const bool squeezable = qobject_cast<QLabel*>(w) && qobject_cast<QLabel*>(w)->wordWrap();
        if (!squeezable
            && (qobject_cast<QAbstractButton*>(w) || qobject_cast<QComboBox*>(w) || qobject_cast<QLabel*>(w))
            && w->width() + 1 < w->minimumSizeHint().width())
          issues.list << name + QString(" squeezed to %1 of %2 px").arg(w->width()).arg(w->minimumSizeHint().width());
      }
      std::cout << "stage " << i + 1 << ": narrowest panel " << edge << " px, content to " << widest << " px"
                << std::endl;
      if (i == 5 && !qEnvironmentVariable("STA_NARROW_SHOT").isEmpty())
        filterOptions.grab().save(qEnvironmentVariable("STA_NARROW_SHOT"));
      window.resizeDocks({&filterDock}, {360}, Qt::Horizontal);
      settle();
    }
    if (i == 3) {
      // UI-022 (1.0.67): the Deskew section shows this page's values and links to the Deskew stage.
      auto* values = filterOptions.findChild<QLabel*>("geometryValues");
      auto* link = filterOptions.findChild<QLabel*>("geometryEditInDeskew");
      const QString text = values ? values->text() : QString();
      std::cout << "Select Content Deskew section: \"" << text.toStdString() << "\", link \""
                << (link ? UiIssues::plain(link->text()).toStdString() : std::string()) << "\"" << std::endl;
      if (!text.contains(
              QRegularExpression(QString::fromUtf8("^Rotation -?\\d+[.,]\\d\\d\u00b0 \\((Auto|Manual)\\) \u00b7 "
                                                   "Oblique -?\\d+[.,]\\d\\d\u00b0 \\((Auto|Manual)\\)$"))))
        issues.list << "UI-022: Deskew section values missing: " + text;
      // The link shows the shortcut in the platform's own notation: Ctrl+3 on Windows and Linux, the command sign on
      // Mac.
      const QString nativeCtrl3 = QKeySequence(Qt::CTRL | Qt::Key_3).toString(QKeySequence::NativeText);
      if (!link || !link->text().contains(nativeCtrl3))
        issues.list << "UI-022: no Edit in Deskew link with Ctrl+3";
      else {
        QMetaObject::invokeMethod(link, "linkActivated", Q_ARG(QString, "#deskew"));
        waitForIdle(window, 30s, "the UI consistency check");
        if (Access::currentStageIndex(window) != 2)
          issues.list << "UI-022: Edit in Deskew did not open the Deskew stage";
        stages[3]->trigger();
        waitForIdle(window, 30s, "the UI consistency check");
      }
    }
    if (i == 5) {
      // 1.0.68: the Output view tabs stay on the right edge of the image (the user's choice).
      for (auto* t : window.findChildren<QTabWidget*>())
        if (t->count() >= 4 && t->isVisible() && t->tabPosition() != QTabWidget::East)
          issues.list << "Output view tabs are not on the right edge";
      // The image view is rebuilt on a tab switch: look the tab widget up again every time.
      auto tabs = [&]() -> QTabWidget* {
        for (auto* t : window.findChildren<QTabWidget*>())
          if (t->count() >= 4 && t->isVisible())
            return t;
        return nullptr;
      };
      const int count = tabs() ? tabs()->count() : 0;
      for (int k = 0; k < count; ++k) {
        QTabWidget* t = tabs();
        if (!t || !t->isTabEnabled(k))
          continue;
        const QString name = t->tabText(k);
        t->setCurrentIndex(k);
        waitForIdle(window, 30s, "the UI consistency check");
        issues.widgets(&window, "output tab " + name);
      }
      if (QTabWidget* t = tabs()) {
        t->setCurrentIndex(0);
        waitForIdle(window, 30s, "the UI consistency check");
      }
    }
  }
  // 1.0.66: long tooltips wrap into short lines (Output is the current stage here).
  {
    QWidget* longest = nullptr;
    for (auto* w : filterOptions.findChildren<QWidget*>())
      if (w->isVisible() && !Qt::mightBeRichText(w->toolTip())
          && (!longest || w->toolTip().size() > longest->toolTip().size()))
        longest = w;
    if (!longest || longest->toolTip().size() <= 120)
      issues.list << "tooltip wrap: no long tooltip found to test";
    else {
      QHelpEvent help(QEvent::ToolTip, QPoint(5, 5), longest->mapToGlobal(QPoint(5, 5)));
      QApplication::sendEvent(longest, &help);
      settle();
      QLabel* tip = nullptr;
      for (auto* w : QApplication::topLevelWidgets())
        if (w->isVisible() && w->inherits("QTipLabel"))
          tip = qobject_cast<QLabel*>(w);
      std::cout << "Tooltip of " << longest->objectName().toStdString() << " (" << longest->toolTip().size()
                << " characters): " << (tip ? tip->width() : 0) << " x " << (tip ? tip->height() : 0) << " px"
                << std::endl;
      if (tip && !qEnvironmentVariable("STA_TIP_SHOT").isEmpty())
        tip->grab().save(qEnvironmentVariable("STA_TIP_SHOT"));
      if (!tip)
        issues.list << "tooltip wrap: no tooltip shown";
      else if (tip->width() > 600 || tip->height() < 2 * tip->fontMetrics().height())
        issues.list << "tooltip wrap: long tooltip is not wrapped";
      QToolTip::hideText();
      settle();
    }
  }
  issues.menus(window.menuBar());
  auto dialog = [&](QDialog* d, const QString& name) {
    d->show();
    settle();
    const QString shots = qEnvironmentVariable("STA_UI_SHOTS");
    if (auto* tabs = d->findChild<QTabWidget*>()) {
      for (int k = 0; k < tabs->count(); ++k) {
        tabs->setCurrentIndex(k);
        settle();
        issues.widgets(d, name + " tab " + tabs->tabText(k));
        if (!shots.isEmpty())
          d->grab().save(QString("%1/%2-%3.png").arg(shots, name).arg(k));
      }
    } else
      issues.widgets(d, name);
    d->close();
    delete d;
  };
  dialog(new SettingsDialog(&window), "Settings");
  {
    auto* fix = new FixDpiDialog(Access::session(window).pages()->toImageFileInfo(), &window);
    fix->show();
    settle();
    auto* empty = fix->findChild<QLabel*>("fixDpiEmptyLabel");
    if (!empty || !empty->isVisible() || empty->text() != QObject::tr("All pages have a usable DPI."))
      issues.list << "Fix DPI: no empty state on Needs fixing";
    dialog(fix, "Fix DPI");
  }
  {
    // UI-028 (1.0.67): "Profile:" label, Units combo that converts the values, content top-left.
    auto* params = new DefaultParamsDialog(&window);
    params->show();
    settle();
    auto* units = params->findChild<QComboBox*>("defaultUnitsCombo");
    auto* top = params->findChild<QDoubleSpinBox*>("topMarginSpinBox");
    bool profileLabel = false;
    for (auto* l : params->findChildren<QLabel*>())
      if (l->text() == "Profile:" && l->isVisible())
        profileLabel = true;
    if (!profileLabel)
      issues.list << "UI-028: no Profile: label";
    if (!units || !top)
      issues.list << "UI-028: no Units combo";
    else {
      const QString before = units->currentText();
      const double mm = top->value();
      auto choose = [&](const QString& name) {
        const int k = units->findText(name);
        units->setCurrentIndex(k);
        emit units->activated(k);
        settle();
      };
      QList<QDoubleSpinBox*> fields;
      for (const char* n : {"topMarginSpinBox", "bottomMarginSpinBox", "leftMarginSpinBox", "rightMarginSpinBox",
                            "widthSpinBox", "heightSpinBox"})
        fields << params->findChild<QDoubleSpinBox*>(n);
      auto read = [&] {
        QList<double> v;
        for (auto* f : fields)
          v << f->value();
        return v;
      };
      choose("Millimeters");
      const auto inMm = read();
      choose("Centimeters");
      const auto inCm = read();
      choose("Millimeters");
      const auto back = read();
      std::cout << "Default parameters units: " << before.toStdString() << "; top/bottom/left/right " << inMm[0] << "/"
                << inMm[1] << "/" << inMm[2] << "/" << inMm[3] << " mm = " << inCm[0] << "/" << inCm[1] << "/"
                << inCm[2] << "/" << inCm[3] << " cm, back " << back[0] << "/" << back[1] << "/" << back[2] << "/"
                << back[3] << " mm" << std::endl;
      for (int k = 0; k < fields.size(); ++k)
        if (std::abs(inCm[k] * 10 - inMm[k]) > 0.051 || std::abs(back[k] - inMm[k]) > 0.051) {
          issues.list << "UI-028: changing Units does not convert " + fields[k]->objectName();
        }
      (void) mm;
    }
    auto* tabs = params->findChild<QTabWidget*>("tabWidget");
    for (int k = 0; tabs && k < tabs->count(); ++k) {
      tabs->setCurrentIndex(k);
      settle();
      if (auto* area = tabs->currentWidget()->findChild<QScrollArea*>())
        if (area->widget()) {
          int left = 1 << 30, topEdge = 1 << 30;
          for (auto* g : area->widget()->findChildren<QGroupBox*>(QString(), Qt::FindDirectChildrenOnly)) {
            left = std::min(left, g->x());
            topEdge = std::min(topEdge, g->y());
          }
          if (left > 30 || topEdge > 30)
            issues.list << QString("UI-028: tab %1 content not at the top left (%2, %3)")
                               .arg(tabs->tabText(k))
                               .arg(left)
                               .arg(topEdge);
        }
    }
    params->close();
    delete params;
  }
  dialog(new DefaultParamsDialog(&window), "Default parameters");
  dialog(new ProjectFilesDialog(&window), "Project files");
  // UI-024: labelled status bar values.
  bool pageOf = false, fileTip = false;
  for (auto* l : Access::statusBarPanel(window).findChildren<QLabel*>()) {
    if (l->text().contains(QRegularExpression("^Page \\d+ of \\d+$")))
      pageOf = true;
    if (l->toolTip().startsWith("Source file"))
      fileTip = true;
  }
  if (!pageOf)
    issues.list << "status bar: no \"Page N of M\"";
  if (!fileTip)
    issues.list << "status bar: file name has no Source file tooltip";
  if (!qEnvironmentVariable("STA_UI_DISABLED_REPORT").isEmpty()) {
    QFile f(qEnvironmentVariable("STA_UI_DISABLED_REPORT"));
    f.open(QIODevice::WriteOnly | QIODevice::Text);
    f.write(issues.disabled.join("\n").toUtf8());
  }
  std::cout << "UI consistency: " << issues.list.size() << " issues, " << issues.disabled.size()
            << " disabled controls with a reason" << std::endl;
  for (const auto& line : issues.list)
    std::cout << "  " << line.toStdString() << std::endl;
  if (!issues.list.isEmpty())
    throw std::runtime_error("UI consistency issues");
}

// 1.0.71: every installed language loads; each stage shows translated texts that fit.
int HomeScreenChecks::widest(const QFontMetrics& fm, const QString& t) {
  int m = 0;
  for (const auto& line : t.split(QChar(10)))
    m = std::max(m, fm.horizontalAdvance(line));
  return m;
}

std::set<QString> HomeScreenChecks::stageTexts(const QString& path,
                                               std::vector<QString>* clipped,
                                               std::vector<int>* panelWidths,
                                               std::vector<QString>* widestRows) {
  MainWindow window;
  window.show();
  window.openProject(path);
  settle();
  waitForIdle(window, 60s, "the stage texts");
  window.resize(1600, 1000);
  auto& filterDock = *child<QDockWidget>(window, "filterDockWidget");
  auto& filterOptions = *child<QWidget>(window, "filterOptions");
  std::set<QString> texts;
  QAction* stages[6];
  for (int i = 0; i < 6; ++i)
    stages[i] = child<QAction>(window, QString("actionSwitchFilter%1").arg(i + 1));
  // 1.0.73: one pass first, as after a first session: every stage seen once, every section open.
  for (QAction* stage : stages) {
    stage->trigger();
    waitForIdle(window, 60s, "the stage texts");
    for (auto* g : window.findChildren<CollapsibleGroupBox*>())
      if (g->isVisible() && g->isCollapsed())
        g->setCollapsed(false);
    settle();
  }
  for (QAction* stage : stages) {
    stage->trigger();
    waitForIdle(window, 60s, "the stage texts");
    for (auto* g : window.findChildren<CollapsibleGroupBox*>())
      if (g->isVisible() && g->isCollapsed())
        g->setCollapsed(false);
    settle();
    for (QWidget* w : window.findChildren<QWidget*>()) {
      if (!w->isVisible())
        continue;
      QString t;
      bool wraps = false;
      if (auto* l = qobject_cast<QLabel*>(w)) {
        t = l->text();
        wraps = l->wordWrap();
      } else if (auto* b = qobject_cast<QAbstractButton*>(w))
        t = b->text();
      else if (auto* g = qobject_cast<QGroupBox*>(w))
        t = g->title();
      t = t.trimmed();
      if (t.isEmpty() || t.contains('<'))
        continue;
      texts.insert(t);
      if (clipped && !wraps && w->width() > 0 && widest(w->fontMetrics(), t) > w->contentsRect().width() + 1
          && (qobject_cast<QLabel*>(w) || qobject_cast<QPushButton*>(w) || qobject_cast<QCheckBox*>(w)
              || qobject_cast<QRadioButton*>(w)))
        clipped->push_back(QString("%1 \"%2\" needs %3 px, has %4")
                               .arg(w->metaObject()->className(), t)
                               .arg(widest(w->fontMetrics(), t))
                               .arg(w->contentsRect().width()));
    }
    if (panelWidths) {
      // 1.0.72: the narrowest the panel gets, and the widest row (what sets that width).
      window.resizeDocks({&filterDock}, {1}, Qt::Horizontal);
      settle();
      auto* area = filterOptions.findChild<QScrollArea*>();
      QWidget* view = area ? area->viewport() : &filterOptions;
      panelWidths->push_back(filterDock.width());  // the panel itself (a scroll bar takes room inside it)
      // STA_LANG_WIDEST: name the widgets that need the most width in the panel (1.0.94).
      if (qEnvironmentVariableIsSet("STA_LANG_WIDEST")) {
        std::vector<std::pair<int, QString>> wide;
        for (QWidget* w : filterDock.findChildren<QWidget*>()) {
          if (!w->isVisible())
            continue;
          {
            bool leaf = true;
            for (QWidget* c : w->findChildren<QWidget*>(Qt::FindDirectChildrenOnly))
              if (c->isVisible()) {
                leaf = false;
                break;
              }
            if (!leaf && !qobject_cast<QAbstractButton*>(w) && !qobject_cast<QComboBox*>(w)
                && !qobject_cast<QAbstractSpinBox*>(w))
              continue;
          }
          const int need = w->mapTo(&filterDock, QPoint()).x() + w->minimumSizeHint().width();
          QString t;
          if (auto* b = qobject_cast<QAbstractButton*>(w))
            t = b->text();
          else if (auto* l = qobject_cast<QLabel*>(w))
            t = l->text().left(60);
          wide.push_back({need, QString("%1 %2 \"%3\"").arg(w->metaObject()->className(), w->objectName(), t)});
        }
        std::sort(wide.rbegin(), wide.rend());
        for (size_t k = 0; k < wide.size() && k < 6; ++k)
          std::cout << "    needs " << wide[k].first << ": " << wide[k].second.toStdString() << std::endl;
      }
      if (qEnvironmentVariableIsSet("STA_LANG_WIDEST") && Access::optionsWidget(window)) {
        QWidget* panel = Access::optionsWidget(window);
        std::cout << "    panel min " << panel->minimumSizeHint().width() << ":";
        for (QWidget* w = panel; w;) {
          QWidget* best = nullptr;
          int bestNeed = -1;
          for (QWidget* c : w->findChildren<QWidget*>(Qt::FindDirectChildrenOnly)) {
            if (!c->isVisibleTo(panel))
              continue;
            const int need = c->mapTo(panel, QPoint()).x() + c->minimumSizeHint().width();
            if (need > bestNeed) {
              bestNeed = need;
              best = c;
            }
          }
          if (!best)
            break;
          QString t;
          if (auto* b = qobject_cast<QAbstractButton*>(best))
            t = b->text();
          else if (auto* l = qobject_cast<QLabel*>(best))
            t = l->text().left(50);
          else if (auto* g = qobject_cast<QGroupBox*>(best))
            t = g->title();
          std::cout << " > " << best->metaObject()->className() << "(" << best->objectName().toStdString()
                    << (t.isEmpty() ? "" : " \"" + t.toStdString() + "\"") << ") " << bestNeed;
          w = best;
        }
        std::cout << std::endl;
      }
      // The widest row: the horizontal layout that needs the most room (left edge + minimum width).
      int best = 0;
      QString what;
      for (auto* l : view->findChildren<QHBoxLayout*>()) {
        QWidget* owner = l->parentWidget();
        if (!owner || !owner->isVisibleTo(view))
          continue;
        const int need = owner->mapTo(view, l->geometry().topLeft()).x() + l->minimumSize().width();
        if (need <= best)
          continue;
        QStringList parts;
        for (int k = 0; k < l->count(); ++k)
          if (QWidget* w = l->itemAt(k)->widget()) {
            if (auto* b = qobject_cast<QAbstractButton*>(w))
              parts << b->text();
            else if (auto* t = qobject_cast<QLabel*>(w))
              parts << t->text();
          }
        best = need;
        what = QString("%1 px: %2").arg(need).arg(parts.join(" | ").simplified());
      }
      // Single labels and buttons that do not wrap.
      for (auto* w : view->findChildren<QWidget*>()) {
        if (!w->isVisibleTo(view))
          continue;
        QString t;
        if (auto* l = qobject_cast<QLabel*>(w)) {
          if (l->wordWrap())
            continue;
          t = l->text();
        } else if (auto* b = qobject_cast<QAbstractButton*>(w))
          t = b->text();
        else if (auto* c = qobject_cast<QComboBox*>(w))
          t = "combo: " + c->currentText();
        else
          continue;
        if (qEnvironmentVariableIsSet("STA_WIDTH_DUMP")
            && std::max(w->minimumWidth(), w->minimumSizeHint().width()) > 120)
          std::cout << "      dump " << w->mapTo(view, QPoint(0, 0)).x() << "+"
                    << std::max(w->minimumWidth(), w->minimumSizeHint().width()) << " " << t.simplified().toStdString()
                    << std::endl;
        const int need = w->mapTo(view, QPoint(0, 0)).x() + std::max(w->minimumWidth(), w->minimumSizeHint().width());
        if (need > best && !t.trimmed().isEmpty()) {
          best = need;
          what = QString("%1 px: %2").arg(need).arg(t.simplified());
        }
      }
      if (widestRows)
        widestRows->push_back(what);
      window.resizeDocks({&filterDock}, {360}, Qt::Horizontal);
      settle();
    }
  }
  for (QAction* a : window.menuBar()->actions()) {
    texts.insert(a->text().remove('&'));
    if (a->menu())
      for (QAction* b : a->menu()->actions())
        if (!b->text().isEmpty())
          texts.insert(b->text().remove('&'));
  }
  window.close();
  return texts;
}

// How much wider than in English a translated stage panel may be. The 40 px were measured with Segoe UI on the Windows
// style. The panel's minimum comes from its widest button row, so a wider font (DejaVu Sans on Linux) makes the same
// German or Russian text 50 to 60 px wider than English there. A quarter of the English width still fails a layout
// that runs away with a long translation.
static int allowedPanelGrowth(int englishWidth) {
#ifdef Q_OS_WIN
  Q_UNUSED(englishWidth);
  return 40;
#else
  return std::max(40, englishWidth / 4);
#endif
}

void HomeScreenChecks::languages(const QString& path) {
  auto* app = static_cast<Application*>(qApp);
  const std::list<QString> list = app->getLanguagesList();
  std::cout << "languages:";
  for (const auto& l : list)
    std::cout << " " << l.toStdString();
  std::cout << std::endl;
  for (const char* want : {"de", "es", "fr", "it", "ja", "ko", "pl", "pt", "ru"})
    if (std::find(list.begin(), list.end(), QString(want)) == list.end())
      throw std::runtime_error(std::string("language not found: ") + want);
  {
    SettingsDialog dialog;
    auto* box = dialog.findChild<QComboBox*>("languageBox");
    if (!box || !box->isEnabled() || box->count() < 9)
      throw std::runtime_error("Settings language list not enabled with all languages");
    std::cout << "Settings lists:";
    for (int i = 0; i < box->count(); ++i)
      std::cout << " " << box->itemText(i).toStdString();
    std::cout << std::endl;
  }
  app->installLanguage("en");
  // 1.0.72: a row of equal-width buttons too wide for the panel stacks them, centered.
  {
    QWidget host;
    auto* box = new QVBoxLayout(&host);
    auto* one = new QPushButton("A rather long first label", &host);
    auto* two = new QPushButton("Second long label", &host);
    QHBoxLayout* row = centredRow({one, two});
    box->addLayout(row);
    compactEqualWidths(&host, {one, two}, 20, {row}, 200);
    host.resize(400, 200);
    host.show();
    settle();
    if (row->direction() != QBoxLayout::TopToBottom || one->y() == two->y()
        || std::abs(one->geometry().center().x() - two->geometry().center().x()) > 1)
      throw std::runtime_error("a too wide button row is not stacked and centered");
    QWidget host2;
    auto* box2 = new QVBoxLayout(&host2);
    auto* a1 = new QPushButton("Auto", &host2);
    auto* a2 = new QPushButton("Manual", &host2);
    QHBoxLayout* row2 = centredRow({a1, a2});
    box2->addLayout(row2);
    compactEqualWidths(&host2, {a1, a2}, 20, {row2}, 200);
    host2.show();
    settle();
    if (row2->direction() != QBoxLayout::LeftToRight || a1->y() != a2->y())
      throw std::runtime_error("a short button row was stacked");
    std::cout << "button rows: a too wide row stacks, a short row stays" << std::endl;
  }
  std::vector<int> englishWidths;
  const std::set<QString> english = stageTexts(path, nullptr, &englishWidths);
  std::cout << "en panel widths:";
  for (int w : englishWidths)
    std::cout << " " << w;
  std::cout << std::endl;
  if (*std::max_element(englishWidths.begin(), englishWidths.end())
          - *std::min_element(englishWidths.begin(), englishWidths.end())
      > 1)
    throw std::runtime_error("English panel width changes between stages");
  // Texts that are the same in every language: names, codes, numbers.
  static const QRegularExpression neutral(
      "^([0-9 "
      ".,:%x×°+\\-/"
      "()…?]*|[A-Z0-9]{1,4}|DPI|OK|Otsu|Sauvola|Wolf|Fox|Window|Bradley|Grad|EdgePlus|BlurDiv|EdgeDiv|ScanTailor.*|"
      "Auto|Normal|Manual|Ctrl.*|Alt.*|Shift.*|[0-9]+ × [0-9]+ mm|page-[0-9]+)$");
  // Words spelled the same in that language.
  const std::map<QString, QStringList> sameWord{{"de", {"Filter:"}},
                                                {"es", {"Color"}},
                                                {"it", {"File"}},
                                                {"fr", {"Angle", "Mode", "Oblique", "Rotation", "Auto oblique"}}};
  int failures = 0;
  for (const char* lang : {"de", "es", "fr", "it", "ja", "ko", "pl", "pt", "ru"}) {  // pt complete since 1.0.94
    app->installLanguage(lang);
    if (app->getCurrentLocale() != lang)
      throw std::runtime_error(std::string("could not load ") + lang);
    std::vector<QString> clipped;
    std::vector<int> widths;
    std::vector<QString> rows;
    const std::set<QString> texts = stageTexts(path, &clipped, &widths, &rows);
    // 1.0.72: a translation may make a stage panel at most 40 px wider than in English (allowedPanelGrowth).
    std::cout << lang << " panel widths:";
    for (int w : widths)
      std::cout << " " << w;
    std::cout << std::endl;
    for (size_t i = 0; i < widths.size() && i < englishWidths.size(); ++i)
      if (widths[i] > englishWidths[i] + allowedPanelGrowth(englishWidths[i]))
        clipped.push_back(QString("stage %1 panel %2 px (English %3 px), widest: %4")
                              .arg(i + 1)
                              .arg(widths[i])
                              .arg(englishWidths[i])
                              .arg(rows[i]));
    // 1.0.73: one width in all six stages, so the panel does not jump when you switch stages.
    if (!widths.empty()
        && *std::max_element(widths.begin(), widths.end()) - *std::min_element(widths.begin(), widths.end()) > 1)
      clipped.push_back(QString("panel width changes between stages: %1 to %2 px")
                            .arg(*std::min_element(widths.begin(), widths.end()))
                            .arg(*std::max_element(widths.begin(), widths.end())));
    std::vector<QString> same;
    for (const auto& t : texts)
      if (english.count(t) && !neutral.match(t).hasMatch()
          && !(sameWord.count(QString(lang)) && sameWord.at(QString(lang)).contains(t)))
        same.push_back(t);
    std::cout << lang << ": " << texts.size() << " texts, " << same.size() << " still English, " << clipped.size()
              << " cut off" << std::endl;
    for (size_t i = 0; i < same.size() && i < 12; ++i)
      std::cout << "    english: " << same[i].toStdString() << std::endl;
    for (size_t i = 0; i < clipped.size() && i < 12; ++i)
      std::cout << "    cut: " << clipped[i].toStdString() << std::endl;
    if (!same.empty() || !clipped.empty())
      ++failures;
  }
  app->installLanguage("en");
  if (failures)
    throw std::runtime_error(std::to_string(failures) + " languages show English or cut-off texts");
  std::cout << "Languages: all checks passed" << std::endl;
}

// Qt's own texts from a qt_xx.qm next to STA's language file (1.0.94).
static int qtTranslations(const QStringList& args) {
  int bad = 0;
  for (int i = 2; i < args.size(); ++i) {
    QTranslator t;
    const bool ok = t.load(args[i]);
    const QString cancel = t.translate("QPlatformTheme", "Cancel"), copy = t.translate("QWidgetTextControl", "&Copy"),
                  yes = t.translate("QPlatformTheme", "Yes");
    std::cout << QFileInfo(args[i]).fileName().toStdString() << ": " << (ok ? "loaded" : "NOT LOADED")
              << ", Cancel=" << cancel.toStdString() << ", Yes=" << yes.toStdString() << ", Copy=" << copy.toStdString()
              << std::endl;
    if (!ok || cancel.isEmpty())
      ++bad;
  }
  return bad ? 1 : 0;
}

void scenario::registerTextModes(std::vector<ScenarioMode>& modes) {
  modes.push_back(pathMode("--languages-project", &HomeScreenChecks::languages));
  modes.push_back(windowMode("--ui-consistency-project", &HomeScreenChecks::uiConsistency));
  modes.push_back({"--qt-translations", 1, kAnyCount, "<qt_xx.qm>...", qtTranslations});
}
