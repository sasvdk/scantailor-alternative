// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "tst_core_qt.h"

#include <ImageAllocationLimit.h>
#include <ImageLoader.h>
#include <SmartFilenameOrdering.h>
#include <Units.h>
#include <foundation/Utils.h>

#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QSignalSpy>
#include <QString>
#include <QTemporaryDir>
#include <QtTest/QtTest>

void TestCoreQt::testUnitsToString() {
  QCOMPARE(unitsToString(PIXELS), QString("px"));
  QCOMPARE(unitsToString(MILLIMETRES), QString("mm"));
  QCOMPARE(unitsToString(CENTIMETRES), QString("cm"));
  QCOMPARE(unitsToString(INCHES), QString("in"));
}

void TestCoreQt::testUnitsFromString() {
  QCOMPARE(unitsFromString(QString("px")), PIXELS);
  QCOMPARE(unitsFromString(QString("mm")), MILLIMETRES);
  QCOMPARE(unitsFromString(QString("cm")), CENTIMETRES);
  QCOMPARE(unitsFromString(QString("in")), INCHES);
  QCOMPARE(unitsFromString(QString("unknown")), MILLIMETRES);
}

void TestCoreQt::testUnitsToLocalizedString() {
  QString px = unitsToLocalizedString(PIXELS);
  QString mm = unitsToLocalizedString(MILLIMETRES);
  QVERIFY(!px.isEmpty());
  QVERIFY(!mm.isEmpty());
}

void TestCoreQt::testUtilsDoubleToString() {
  QCOMPARE(foundation::Utils::doubleToString(0.0), QString("0"));
  QVERIFY(foundation::Utils::doubleToString(123.456).contains("123"));
  QVERIFY(foundation::Utils::doubleToString(-42.5).startsWith("-"));
}

void TestCoreQt::testSmartFilenameOrdering() {
  const SmartFilenameOrdering less;
  const QFileInfo a("/etc/1.png");
  const QFileInfo b("/etc/2.png");
  QVERIFY(less(a, b));
  QVERIFY(!less(b, a));
  QVERIFY(!less(a, a));

  const QFileInfo c("/etc/a_0002.png");
  const QFileInfo d("/etc/a_1.png");
  QVERIFY(less(d, c));
}

void TestCoreQt::testSignalSpy() {
  Emitter obj;
  QSignalSpy spy(&obj, &Emitter::valueChanged);
  QVERIFY(spy.isValid());
  QCOMPARE(spy.count(), 0);

  obj.doEmit(QString("hello"));
  QCOMPARE(spy.count(), 1);
  QCOMPARE(spy.at(0).at(0).toString(), QString("hello"));

  obj.doEmit(QString("world"));
  QCOMPARE(spy.count(), 2);
  QCOMPARE(spy.at(1).at(0).toString(), QString("world"));
}

namespace {
// 8200 x 8200 color pixels decode to 269 MB, more than Qt's own limit of 256 MB.
const QSize kLargeScanSize(8200, 8200);

bool writeLargeWhiteJpeg(const QString& path) {
  QImage white(kLargeScanSize, QImage::Format_RGB32);
  if (white.isNull()) {
    return false;
  }
  white.fill(Qt::white);
  return white.save(path, "JPEG", 50);
}

QImage loadThroughImageLoader(const QString& path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return QImage();
  }
  return ImageLoader::load(file, 0);
}

/** Puts the process-wide limit and the environment variable back when the test ends. */
class AllocationLimitRestorer {
 public:
  AllocationLimitRestorer()
      : m_limit(QImageReader::allocationLimit()),
        m_hadVariable(qEnvironmentVariableIsSet(kVariable)),
        m_variable(qgetenv(kVariable)) {}

  ~AllocationLimitRestorer() {
    QImageReader::setAllocationLimit(m_limit);
    if (m_hadVariable) {
      qputenv(kVariable, m_variable);
    } else {
      qunsetenv(kVariable);
    }
  }

  static constexpr const char* kVariable = "QT_IMAGEIO_MAXALLOC";

 private:
  int m_limit;
  bool m_hadVariable;
  QByteArray m_variable;
};
}  // namespace

void TestCoreQt::testLargeJpegLoads() {
  QTemporaryDir folder;
  QVERIFY(folder.isValid());
  const QString path = folder.filePath("large.jpg");
  QVERIFY(writeLargeWhiteJpeg(path));

  const AllocationLimitRestorer restorer;
  const int qtDefaultLimitMb = 256;

  // The user's own choice stays: with the variable set, the limit is not touched.
  qputenv(AllocationLimitRestorer::kVariable, "256");
  QImageReader::setAllocationLimit(qtDefaultLimitMb);
  core::raiseImageAllocationLimit();
  QCOMPARE(QImageReader::allocationLimit(), qtDefaultLimitMb);
  // This is what happened to such a scan before: no image.
  QVERIFY(loadThroughImageLoader(path).isNull());

  qunsetenv(AllocationLimitRestorer::kVariable);
  core::raiseImageAllocationLimit();
  QCOMPARE(QImageReader::allocationLimit(), core::kImageAllocationLimitMb);
  const QImage image = loadThroughImageLoader(path);
  QVERIFY(!image.isNull());
  QCOMPARE(image.size(), kLargeScanSize);
  QCOMPARE(image.pixel(kLargeScanSize.width() - 1, kLargeScanSize.height() - 1), qRgb(255, 255, 255));
}
