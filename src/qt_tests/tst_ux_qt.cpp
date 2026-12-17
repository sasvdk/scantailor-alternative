// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "tst_ux_qt.h"

#include <CollapsibleGroupBox.h>
#include <ErrorWidget.h>
#include <UpdatesPausedForDialog.h>

#include <QCheckBox>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QVBoxLayout>
#include <QWidget>
#include <QtTest/QtTest>

void TestUxQt::testButtonClickEmitsSignal() {
  QPushButton button("Click me");
  QSignalSpy spy(&button, &QPushButton::clicked);
  QVERIFY(spy.isValid());

  QTest::mouseClick(&button, Qt::LeftButton);
  QCOMPARE(spy.count(), 1);

  QTest::mouseClick(&button, Qt::LeftButton);
  QCOMPARE(spy.count(), 2);
}

void TestUxQt::testCheckBoxToggleChangesState() {
  QCheckBox box("Option");
  QVERIFY(!box.isChecked());

  box.setChecked(true);
  QVERIFY(box.isChecked());

  box.setChecked(false);
  QVERIFY(!box.isChecked());

  QSignalSpy spy(&box, &QCheckBox::toggled);
  box.setChecked(true);
  QCOMPARE(spy.count(), 1);
  QVERIFY(box.isChecked());
}

void TestUxQt::testLineEditAcceptsInput() {
  QLineEdit edit;
  QCOMPARE(edit.text(), QString());

  QTest::keyClicks(&edit, "Hello UX");
  QCOMPARE(edit.text(), QString("Hello UX"));

  edit.clear();
  QTest::keyClicks(&edit, "123");
  QCOMPARE(edit.text(), QString("123"));
}

void TestUxQt::testCollapsibleGroupBoxStateAndSignal() {
  CollapsibleGroupBox group("Options");
  QSignalSpy spy(&group, &CollapsibleGroupBox::collapsedStateChanged);
  QVERIFY(spy.isValid());

  QVERIFY(!group.isCollapsed());

  group.setCollapsed(true);
  QVERIFY(group.isCollapsed());
  QCOMPARE(spy.count(), 1);
  QCOMPARE(spy.at(0).at(0).toBool(), true);

  group.setCollapsed(false);
  QVERIFY(!group.isCollapsed());
  QCOMPARE(spy.count(), 2);
  QCOMPARE(spy.at(1).at(0).toBool(), false);
}

void TestUxQt::testCollapsibleGroupBoxKeepsHiddenChildHidden() {
  CollapsibleGroupBox group("Options");
  auto* layout = new QVBoxLayout(&group);
  auto* kept = new QCheckBox("kept", &group);
  auto* switched = new QCheckBox("switched", &group);
  layout->addWidget(kept);
  layout->addWidget(switched);
  group.show();
  QVERIFY(QTest::qWaitForWindowExposed(&group));

  // The owner hides a control while the section is closed: it stays hidden when the section opens.
  group.setCollapsed(true);
  switched->setVisible(false);
  group.setCollapsed(false);
  QVERIFY(kept->isVisible());
  QVERIFY(!switched->isVisible());

  // The owner shows it again while the section is closed: it appears only when the section opens.
  group.setCollapsed(true);
  switched->setVisible(true);
  QVERIFY(!switched->isVisible());
  group.setCollapsed(false);
  QVERIFY(switched->isVisible());

  // A closed section stays closed when its window is shown again.
  group.setCollapsed(true);
  group.hide();
  group.show();
  QVERIFY(!kept->isVisible());
  QVERIFY(!switched->isVisible());
  group.setCollapsed(false);
  QVERIFY(kept->isVisible());
  QVERIFY(switched->isVisible());
}

namespace {
class PaintCounter : public QWidget {
 public:
  int paints = 0;

 protected:
  void paintEvent(QPaintEvent*) override { ++paints; }
};
}  // namespace

void TestUxQt::testUpdatesPausedForDialog() {
  PaintCounter widget;
  widget.resize(120, 80);
  widget.show();
  QVERIFY(QTest::qWaitForWindowExposed(&widget));
  QCoreApplication::processEvents();
  const int before = widget.paints;

  widget.update();
  {
    const UpdatesPausedForDialog paused(&widget);
    QCOMPARE(widget.paints, before + 1);  // the pending repaint ran before the dialog opens
    QVERIFY(!widget.updatesEnabled());
    widget.update();
    QCoreApplication::processEvents();
    QCOMPARE(widget.paints, before + 1);  // nothing repaints while the dialog is open
  }
  QVERIFY(widget.updatesEnabled());
  QCoreApplication::processEvents();
  QCOMPARE(widget.paints, before + 2);  // one repaint when the dialog closes

  // A widget whose updates were already off keeps them off.
  widget.setUpdatesEnabled(false);
  {
    const UpdatesPausedForDialog paused(&widget);
  }
  QVERIFY(!widget.updatesEnabled());
}

void TestUxQt::testErrorWidgetCreation() {
  ErrorWidget widget("Error de prueba", Qt::PlainText);
  QVERIFY(widget.findChildren<QWidget*>().size() >= 1);
}
