// SPDX-License-Identifier: GPL-3.0-or-later
#include "ImageView.h"
#include "OptionsWidget.h"
#include "Settings.h"
#include "Params.h"
#include "Utils.h"
#include <QDomDocument>
#include "PageInfo.h"
#include "ProjectPages.h"
#include "ImageMetadata.h"
#include <QApplication>
#include <QContextMenuEvent>
#include <QFontDatabase>
#include <QAction>
#include <QScreen>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPushButton>
#include <QDoubleSpinBox>
#include <QDialog>
#include <core/DefaultParams.h>
#include <core/DefaultParamsProvider.h>
#include <UnitsConverter.h>
#include <iostream>
#include <stdexcept>
#include <cmath>

#include <core/Application.h>
#include <QSettings>
#include <QTemporaryDir>

static void require(bool ok, const char* why) {
  if (!ok)
    throw std::runtime_error(why);
}
int main(int argc, char** argv) {
  QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
  // The default parameters code reads Application's portable-version flag (it casts qApp to Application), so a plain
  // QApplication would read memory that is not there. Settings go to a temporary folder, not the user's.
  Application app(argc, argv);
  QTemporaryDir settingsFolder;
  QCoreApplication::setOrganizationName("STA-Test");
  QCoreApplication::setApplicationName("guide-placement-checks");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsFolder.path());
  try {
    int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
    if (font >= 0)
      app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(), 9));
    {
      using namespace page_layout;
      Settings settings;
      PageId regular(ImageId("regular.tif")), ad(ImageId("ad.tif"));
      Alignment standard(Alignment::TOP, Alignment::HCENTER), excluded = standard;
      excluded.setUseForSize(false);
      settings.setPageParams(regular, Params(Margins(10, 10, 10, 10), {}, {}, QSizeF(130, 210), standard, false));
      settings.setPageParams(ad, Params(Margins(10, 10, 10, 10), {}, {}, QSizeF(170, 240), excluded, false));
      require(settings.getAggregateHardSizeMM() == QSizeF(150, 230), "Excluded advertisement enlarged common size");
      require(settings.getAggregateHardSizeMM(ad, QSizeF(200, 290), excluded) == QSizeF(150, 230),
              "Interactive excluded size enlarged reference");
      auto margins = Utils::calcSoftMarginsMM(QSizeF(190, 260), QSizeF(150, 230), excluded, {}, {}, {});
      require(std::abs(190 + margins.left() + margins.right() - 150) < .001
                  && std::abs(260 + margins.top() + margins.bottom() - 230) < .001,
              "Excluded page did not retain common canvas");
      QDomDocument doc;
      require(!Alignment(excluded.toXml(doc, "alignment")).useForSize(), "Size reference setting did not roundtrip");
      auto old = standard.toXml(doc, "alignment");
      old.removeAttribute("size-reference");
      require(Alignment(old).useForSize(), "Old project reference default changed");
      settings.setPageAlignment(ad, standard);
      require(settings.getAggregateHardSizeMM() == QSizeF(190, 260), "Reincluded page did not affect size");
    }
    // 1.0.74: content of a page excluded from the size calculation can be moved past the page
    // edge (negative margin; 10 mm of it stays on the page, 1.0.76); a regular page still stops at 0.
    for (bool exclude : {true, false}) {
      auto settings = std::make_shared<page_layout::Settings>();
      PageId page(ImageId(QStringLiteral("edge-fixture.tif"))), other(ImageId(QStringLiteral("edge-other.tif")));
      QImage image(2000, 1400, QImage::Format_RGB32);
      image.fill(Qt::white);
      const Dpi dpi(300, 300);
      ImageTransformation xform(image.rect(), dpi);
      const QRectF content(150, 150, 1700, 1100);
      const QSizeF contentMm(1700 * 25.4 / 300, 1100 * 25.4 / 300);
      page_layout::Alignment alignment(page_layout::Alignment::TOP, page_layout::Alignment::HCENTER);
      page_layout::Alignment own = alignment;
      own.setUseForSize(!exclude);
      settings->setPageParams(
          other, page_layout::Params(Margins(0, 0, 0, 0), image.rect(), content,
                                     QSizeF(contentMm.width(), contentMm.height() + 20), alignment, false));
      settings->setPageParams(page,
                              page_layout::Params(Margins(0, 0, 0, 0), image.rect(), content, contentMm, own, false));
      page_layout::OptionsWidget options(settings, std::make_shared<ProjectPages>(), PageSelectionAccessor(nullptr));
      options.preUpdateUI(PageInfo(page, ImageMetadata(image.size(), dpi), 1, false, false), Margins(0, 0, 0, 0), own);
      page_layout::ImageView view(settings, page, image, image.scaled(1000, 700), ContentMask(), xform, content,
                                  options);
      view.hqTransformSetEnabled(false);
      view.resize(1000, 800);
      view.show();
      app.processEvents();
      view.activateWindow();
      view.viewport()->setFocus();
      app.processEvents();
      auto key = [&](int k, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        QKeyEvent press(QEvent::KeyPress, k, modifiers);
        QApplication::sendEvent(QApplication::focusWidget(), &press);
        app.processEvents();
      };
      for (int i = 0; i < 10; ++i)
        key(Qt::Key_Up, Qt::ShiftModifier);
      auto m = settings->getHardMarginsMM(page);
      const double step = 25.4 / 300;
      std::cout << "edge exclude=" << exclude << " top=" << m.top() << " bottom=" << m.bottom() << '\n';
      if (exclude) {
        require(std::abs(m.top() + 50 * step) < .001, "Excluded page content did not move past the top edge");
        require(std::abs(m.bottom() - 50 * step) < .001, "Moving past the edge changed the box size");
        // The output page keeps the common height; the top 50 px of content fall outside it.
        const QPolygonF pagePoly = page_layout::Utils::calcPageRectPhys(
            xform, QPolygonF(content), *settings->getPageParams(page), settings->getAggregateHardSizeMM());
        const QRectF pageRect = pagePoly.boundingRect();
        require(std::abs(pageRect.top() - (content.top() + 50)) < .01, "Output page does not start below the cut");
        require(std::abs(pageRect.height() * 25.4 / 300 - settings->getAggregateHardSizeMM().height()) < .01,
                "Output page height differs from the common size");
        // 1.0.76: no fixed limit, but 10 mm of the content stays on the page so it can be grabbed.
        for (int i = 0; i < 400; ++i)
          key(Qt::Key_Up, Qt::ShiftModifier);
        m = settings->getHardMarginsMM(page);
        std::cout << "edge limit top=" << m.top() << " bottom=" << m.bottom() << " want " << -(contentMm.height() - 10)
                  << std::endl;
        require(std::abs(m.top() + (contentMm.height() - 10)) < .1, "Content not stopped with 10 mm on the page");
        require(std::abs(m.bottom() - (contentMm.height() - 10)) < .1, "Limit changed the box size");
        for (int i = 0; i < 800; ++i)
          key(Qt::Key_Down, Qt::ShiftModifier);
        m = settings->getHardMarginsMM(page);
        std::cout << "edge limit down top=" << m.top() << " bottom=" << m.bottom() << std::endl;
        const double pageH = settings->getAggregateHardSizeMM().height();
        require(std::abs(m.top() - (pageH - 10)) < .1, "Content not stopped with 10 mm on the page going down");
      } else {
        require(std::abs(m.top()) < .001, "Regular page got a negative top margin");
      }
    }
    // 1.0.75: Alt turns Apply to… into Reset (margins and alignment back to Default parameters);
    // triple-click in a margin field sets it to 0.
    {
      auto settings = std::make_shared<page_layout::Settings>();
      PageId page(ImageId(QStringLiteral("reset-fixture.tif")));
      QImage image(2000, 1400, QImage::Format_RGB32);
      image.fill(Qt::white);
      const Dpi dpi(300, 300);
      ImageTransformation xform(image.rect(), dpi);
      const QRectF content(150, 150, 1700, 1100);
      page_layout::Alignment odd(page_layout::Alignment::BOTTOM, page_layout::Alignment::RIGHT);
      odd.setUseForSize(false);
      settings->setPageParams(page, page_layout::Params(Margins(3, 40, 7, 1), image.rect(), content,
                                                        QSizeF(1700 * 25.4 / 300, 1100 * 25.4 / 300), odd, false));
      page_layout::OptionsWidget options(settings, std::make_shared<ProjectPages>(), PageSelectionAccessor(nullptr));
      options.preUpdateUI(PageInfo(page, ImageMetadata(image.size(), dpi), 1, false, false), Margins(3, 40, 7, 1), odd);
      page_layout::ImageView view(settings, page, image, image.scaled(1000, 700), ContentMask(), xform, content,
                                  options);
      QObject::connect(&options, SIGNAL(marginsSetLocally(const Margins&)), &view,
                       SLOT(marginsSetExternally(const Margins&)));
      QObject::connect(&options, SIGNAL(alignmentChanged(const Alignment&)), &view,
                       SLOT(alignmentChanged(const Alignment&)));
      QObject::connect(&view, SIGNAL(marginsSetLocally(const Margins&)), &options,
                       SLOT(marginsSetExternally(const Margins&)));
      options.postUpdateUI();
      options.resize(330, 900);
      options.show();
      view.resize(800, 700);
      view.show();
      app.processEvents();
      auto* applyMargins = options.findChild<QPushButton*>("applyMarginsBtn");
      auto* applyAlignment = options.findChild<QPushButton*>("applyAlignmentBtn");
      require(applyMargins && applyAlignment, "Apply to buttons missing");
      const QString applyText = applyMargins->text();
      const int applyWidth = applyMargins->width();
      auto altKey = [&](bool press) {
        QKeyEvent e(press ? QEvent::KeyPress : QEvent::KeyRelease, Qt::Key_Alt,
                    press ? Qt::AltModifier : Qt::NoModifier);
        QApplication::sendEvent(&options, &e);
        app.processEvents();
      };
      auto click = [&](QPushButton* b) {
        const QPointF c = QRectF(b->rect()).center();
        QMouseEvent p(QEvent::MouseButtonPress, c, b->mapToGlobal(c), Qt::LeftButton, Qt::LeftButton, Qt::AltModifier);
        QApplication::sendEvent(b, &p);
        QMouseEvent r(QEvent::MouseButtonRelease, c, b->mapToGlobal(c), Qt::LeftButton, Qt::NoButton, Qt::AltModifier);
        QApplication::sendEvent(b, &r);
        app.processEvents();
      };
      altKey(true);
      std::cout << "alt: '" << applyMargins->text().toStdString() << "' width " << applyWidth << " -> "
                << applyMargins->width() << '\n';
      require(applyMargins->text() == "Reset" && applyAlignment->text() == "Reset", "Alt did not show Reset");
      require(applyMargins->width() == applyWidth, "Reset changed the button width");
      bool dialog = false;
      for (auto* w : QApplication::topLevelWidgets())
        if (qobject_cast<QDialog*>(w) && w->isVisible())
          dialog = true;
      require(!dialog, "Dialog open before Reset");
      click(applyMargins);
      click(applyAlignment);
      for (auto* w : QApplication::topLevelWidgets())
        if (qobject_cast<QDialog*>(w) && w->isVisible())
          dialog = true;
      require(!dialog, "Alt+click opened the Apply dialog");
      altKey(false);
      require(applyMargins->text() == applyText, "Releasing Alt did not restore Apply to…");
      const auto& defaults = DefaultParamsProvider::getInstance().getParams();
      const auto& layout = defaults.getPageLayoutParams();
      Margins want = layout.getHardMargins();
      {
        double l = want.left(), t = want.top(), r = want.right(), b = want.bottom();
        UnitsConverter c(dpi);
        c.convert(l, t, defaults.getUnits(), MILLIMETRES);
        c.convert(r, b, defaults.getUnits(), MILLIMETRES);
        want = Margins(l, t, r, b);
      }
      const auto got = settings->getHardMarginsMM(page);
      std::cout << "reset margins " << got.left() << ' ' << got.top() << ' ' << got.right() << ' ' << got.bottom()
                << " auto " << layout.isAutoMargins() << '\n';
      if (!layout.isAutoMargins())
        require(std::abs(got.left() - want.left()) < .01 && std::abs(got.top() - want.top()) < .01
                    && std::abs(got.right() - want.right()) < .01 && std::abs(got.bottom() - want.bottom()) < .01,
                "Reset did not restore default margins");
      const auto align = settings->getPageAlignment(page);
      require(align.vertical() == layout.getAlignment().vertical()
                  && align.horizontal() == layout.getAlignment().horizontal(),
              "Reset did not restore default alignment");
      require(!align.useForSize(), "Reset changed whether the page sets the common size");
      // Triple-click in Top: double click then one more press at the same spot.
      auto* top = options.findChild<QDoubleSpinBox*>("topMarginSpinBox");
      require(top != nullptr, "Top field missing");
      top->setValue(12.0);
      app.processEvents();
      auto* edit = top->findChild<QLineEdit*>();
      const QPointF c = QRectF(edit->rect()).center();
      QMouseEvent d(QEvent::MouseButtonDblClick, c, edit->mapToGlobal(c), Qt::LeftButton, Qt::LeftButton,
                    Qt::NoModifier);
      QApplication::sendEvent(edit, &d);
      QMouseEvent p(QEvent::MouseButtonPress, c, edit->mapToGlobal(c), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(edit, &p);
      app.processEvents();
      std::cout << "triple-click top " << top->value() << " stored " << settings->getHardMarginsMM(page).top() << '\n';
      require(std::abs(top->value()) < 1e-9 && std::abs(settings->getHardMarginsMM(page).top()) < 1e-6,
              "Triple-click did not set Top to 0");
    }
    for (double zoom : {1., 1.25, 2.})
      for (int origin : {0, 80}) {
        auto settings = std::make_shared<page_layout::Settings>();
        PageId page(ImageId(QStringLiteral("guide-fixture.tif")));
        QImage image(2000, 1400, QImage::Format_RGB32);
        image.fill(Qt::white);
        const Dpi dpi(300, 300);
        ImageTransformation xform(image.rect(), dpi);
        const QRectF content(150, 150, 1700, 1100);
        page_layout::Alignment alignment(page_layout::Alignment::VCENTER, page_layout::Alignment::HCENTER);
        settings->setPageParams(page,
                                page_layout::Params(Margins(10, 10, 10, 10), image.rect(), content,
                                                    QSizeF(1700 * 25.4 / 300, 1100 * 25.4 / 300), alignment, false));
        page_layout::OptionsWidget options(settings, std::make_shared<ProjectPages>(), PageSelectionAccessor(nullptr));
        options.preUpdateUI(PageInfo(page, ImageMetadata(image.size(), dpi), 1, false, false), Margins(10, 10, 10, 10),
                            alignment);
        page_layout::ImageView view(settings, page, image, image.scaled(1000, 700), ContentMask(), xform, content,
                                    options);
        view.hqTransformSetEnabled(false);
        view.resize(1000, 800);
        view.move(origin, 0);
        view.show();
        app.processEvents();
        view.setZoomLevel(zoom);
        app.processEvents();
        auto* viewport = view.viewport();
        view.activateWindow();
        viewport->setFocus();
        app.processEvents();
        const auto before = settings->getHardMarginsMM(page);
        const auto sizeBefore = settings->getAggregateHardSizeMM();
        auto key = [&](int k, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
          QKeyEvent press(QEvent::KeyPress, k, modifiers);
          QApplication::sendEvent(QApplication::focusWidget(), &press);
          app.processEvents();
        };
        key(Qt::Key_Right);
        auto moved = settings->getHardMarginsMM(page);
        require(std::abs(moved.left() - before.left() - 25.4 / 300) < .00002, "Right nudge not one page pixel");
        require(std::abs(moved.right() - before.right() + 25.4 / 300) < .00002,
                "Right nudge did not redistribute margins");
        require(std::abs(view.zoomLevel() - zoom) < .00001, "Keyboard nudge changed zoom");
        key(Qt::Key_Left);
        key(Qt::Key_Down, Qt::ShiftModifier);
        moved = settings->getHardMarginsMM(page);
        require(std::abs(moved.top() - before.top() - 5 * 25.4 / 300) < .00002, "Shift nudge not five page pixels");
        key(Qt::Key_Up, Qt::ShiftModifier);
        key(Qt::Key_Left, Qt::ControlModifier);
        moved = settings->getHardMarginsMM(page);
        require(std::abs(moved.left() - before.left()) < .00002 && std::abs(moved.top() - before.top()) < .00002,
                "Nudge inverse or modifier isolation failed");
        require(std::abs(settings->getAggregateHardSizeMM().width() - sizeBefore.width()) < .00002
                    && std::abs(settings->getAggregateHardSizeMM().height() - sizeBefore.height()) < .00002,
                "Nudge changed page size");
        {
          QLineEdit field(viewport);
          field.show();
          field.setFocus();
          app.processEvents();
          key(Qt::Key_Right);
          require(std::abs(settings->getHardMarginsMM(page).left() - before.left()) < .00002,
                  "Text-field arrow moved page");
          field.hide();
          viewport->setFocus();
          app.processEvents();
        }
        const auto box = view.virtualToWidget().mapRect(content).intersected(viewport->rect());
        for (double fraction : {.1, .3, .5, .7, .9}) {
          QPoint pos(int(box.left() + box.width() * fraction), int(box.center().y()));
          for (auto* action : view.findChildren<QAction*>())
            if (action->text() == "Remove all the guides")
              action->trigger();
          QContextMenuEvent event(QContextMenuEvent::Mouse, pos, viewport->mapToGlobal(pos));
          QApplication::sendEvent(viewport, &event);
          QAction* add = nullptr;
          for (auto* action : view.findChildren<QAction*>())
            if (action->text() == "Add a vertical guide")
              add = action;
          require(add != nullptr, "Missing add-guide action");
          add->trigger();
          for (auto* menu : view.findChildren<QMenu*>())
            menu->hide();
          require(settings->guides().size() == 1, "Guide creation failed");
          app.processEvents();
          auto painted = viewport->grab().toImage().convertToFormat(QImage::Format_RGB32);
          const double dpr = painted.devicePixelRatio();
          double weighted = 0, count = 0;
          for (int y = 0; y < painted.height(); ++y)
            for (int x = 0; x < painted.width(); ++x) {
              auto p = painted.pixel(x, y);
              if (qRed(p) < 15 && std::abs(qGreen(p) - 157) < 12 && std::abs(qBlue(p) - 159) < 12) {
                weighted += x + .5;
                ++count;
              }
            }
          require(count > 10, "Guide rendering not found");
          const double actual = weighted / count / dpr, expected = pos.x() + .5;
          std::cout << "dpr=" << dpr << " zoom=" << zoom << " origin=" << origin << " click=" << expected
                    << " line=" << actual << " error=" << actual - expected << '\n';
          require(std::abs(actual - expected) <= 1.1, "Guide shifted from click");
        }
      }
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
