// SPDX-License-Identifier: GPL-3.0-or-later
// Checks for the fill-zone merge service, with synthetic images in a temporary folder.
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QPolygonF>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>
#include "FillColorProperty.h"
#include "PropertySet.h"
#include "SerializableSpline.h"
#include "Zone.h"
#include "ZoneSet.h"
#include "filters/output/restoration/FillZoneMerge.h"

using namespace output;

namespace {
const QRgb kPaper = qRgb(200, 200, 200);
const QRgb kRepair = qRgb(255, 0, 0);

void require(bool condition, const char* why) {
  if (!condition) {
    throw std::runtime_error(why);
  }
}

QByteArray readBytes(const QString& path) {
  QFile file(path);
  require(file.open(QIODevice::ReadOnly), "cannot read file");
  return file.readAll();
}

QImage makeSource() {
  QImage image(120, 80, QImage::Format_RGB32);
  image.fill(kPaper);
  image.setPixel(5, 5, qRgb(10, 20, 30));
  return image;
}

ZoneSet makeRepairZone() {
  PropertySet props;
  props.locateOrCreate<FillColorProperty>()->setColor(QColor(kRepair));
  ZoneSet zones;
  zones.add(Zone(SerializableSpline(QPolygonF(QRectF(20, 20, 40, 30))), props));
  return zones;
}

void requireFailure(const FillZoneMergeResult& result, const char* why) {
  require(!result.success && !result.error.isEmpty() && result.writtenPath.isEmpty(), why);
}

void checkFirstMerge(const QString& path, const QByteArray& originalBytes, QString& backupOut) {
  const FillZoneMergeResult result = mergeFillZonesIntoSource(path, makeRepairZone());
  require(result.success && result.error.isEmpty(), "merge into a PNG failed");
  require(result.writtenPath == path, "written path is not the source path");
  require(result.backupPath != path && result.backupPath.startsWith(path + ".before-fill-merge-")
              && result.backupPath.endsWith(".png"),
          "backup name does not follow the documented pattern");
  require(readBytes(result.backupPath) == originalBytes, "backup differs from the original bytes");
  const QImage merged(path);
  require(merged.size() == QSize(120, 80), "merged image changed size");
  require(merged.pixel(40, 35) == kRepair, "pixel inside the zone was not repaired");
  require(merged.pixel(100, 70) == kPaper, "pixel outside the zone changed");
  require(merged.pixel(5, 5) == qRgb(10, 20, 30), "marker pixel outside the zone changed");
  require(merged.pixel(19, 35) == kPaper && merged.pixel(61, 35) == kPaper, "zone spilled sideways");
  backupOut = result.backupPath;
}

// Every merge makes its own backup of the file as it is at that moment; an earlier backup stays untouched.
void checkSecondMerge(const QString& path, const QString& firstBackup, const QByteArray& originalBytes) {
  const QByteArray afterFirst = readBytes(path);
  const FillZoneMergeResult second = mergeFillZonesIntoSource(path, makeRepairZone());
  require(second.success, "second merge failed");
  require(second.backupPath != firstBackup && QFile::exists(second.backupPath), "second merge reused a backup name");
  require(readBytes(second.backupPath) == afterFirst, "second backup is not the file as it was before that merge");
  require(readBytes(firstBackup) == originalBytes, "first backup was changed by the second merge");
}

void checkFailures(const QString& folder) {
  const QString missingFolder = folder + "/no/such/folder/source.png";
  requireFailure(mergeFillZonesIntoSource(missingFolder, makeRepairZone()), "a missing folder was not reported");
  requireFailure(mergeFillZonesIntoSource(folder + "/absent.png", makeRepairZone()), "a missing file not reported");

  const QString textPath = folder + "/notes.txt";
  QFile text(textPath);
  require(text.open(QIODevice::WriteOnly) && text.write("text") == 4, "cannot write text fixture");
  text.close();
  requireFailure(mergeFillZonesIntoSource(textPath, makeRepairZone()), "an unsupported format was not refused");
  require(readBytes(textPath) == "text", "an unsupported format was modified");

  const QString emptyPath = folder + "/empty.png";
  require(makeSource().save(emptyPath), "cannot save fixture");
  const QByteArray before = readBytes(emptyPath);
  requireFailure(mergeFillZonesIntoSource(emptyPath, ZoneSet()), "an empty zone set was not refused");
  require(readBytes(emptyPath) == before, "a refused merge changed the source");
  require(QDir(folder).entryList(QStringList() << "empty.png.before-fill-merge-*").isEmpty(),
          "a refused merge left a backup behind");
}
}  // namespace

int main(int argc, char** argv) {
  QGuiApplication app(argc, argv);
  try {
    QTemporaryDir dir;
    require(dir.isValid(), "no temporary folder");
    const QString path = dir.filePath("source.png");
    require(makeSource().save(path), "cannot save fixture");
    const QByteArray originalBytes = readBytes(path);
    QString firstBackup;
    checkFirstMerge(path, originalBytes, firstBackup);
    checkSecondMerge(path, firstBackup, originalBytes);
    checkFailures(dir.path());
  } catch (const std::exception& error) {
    std::cerr << "fill_zone_merge_checks: " << error.what() << std::endl;
    return 1;
  }
  std::cout << "fill_zone_merge_checks: ok" << std::endl;
  return 0;
}
