#ifndef SCANTAILOR_CORE_COMICBOOK_H_
#define SCANTAILOR_CORE_COMICBOOK_H_

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <array>
#include <functional>
#include <vector>

#include "JpegWriter.h"

class QDomDocument;
class QDomElement;
class AbstractRelinker;

// Tools > Create comic book file: the project's comic settings and the logic behind them.
namespace comic {

enum Slot { FC = 0, IFC = 1, IBC = 2, BC = 3 };
constexpr int kSlots = 4;

struct Settings {
  std::array<QString, kSlots> covers;  // cover files; empty: not set
  QString pattern = QStringLiteral("{project} {n}{cover}");
  std::array<QString, kSlots> labels{QStringLiteral("fc"), QStringLiteral("ifc"), QStringLiteral("ibc"),
                                     QStringLiteral("bc")};
  int digits = 3;
  int spaces = 0;  // in the files inside: 0 keep, 1 remove, 2 "_", 3 "-"
  bool cbz = false;
  QString folder;                                     // where the comic file goes; empty: next to the project
  QString filePattern = QStringLiteral("{project}");  // the comic file's name, without .cbr or .cbz
  bool keepJpg = false;
  bool comicInfo = false;
  QString series, volume, number, year, month, day, publisher;  // the issue details (day: 1.0.93)
  QString profile = QStringLiteral("Reading copy");
  JpegOptions jpeg;

  bool isDefault() const;
  bool operator==(const Settings& o) const;
  bool operator!=(const Settings& o) const { return !(*this == o); }

  // Stored in the project file as <comic-book>, written only when not default. pack/resolve turn
  // paths into project-relative ones and back.
  QDomElement toXml(QDomDocument& doc, const std::function<QString(const QString&)>& pack) const;
  static Settings fromXml(const QDomElement& el, const std::function<QString(const QString&)>& resolve);
};

// Follows a relinking of the project's files: the cover files and the comic folder go where the relinker
// moves them (paths it does not move keep their spelling).
void relinkPaths(Settings& settings, const AbstractRelinker& relinker);

// Names from patterns. Codes: {project} {series} {volume} {number} {year} {month} {day} {publisher},
// for the files inside also {n} (the number in reading order) and {cover} (a space and the cover
// label; nothing for a page). {code:2} pads a number with zeros. A code without a value is left
// out together with the letters and separators right in front of it ("v{volume}"), brackets left
// empty go, and characters Windows does not allow become _.
struct Expansion {
  QString text;
  QStringList warnings;  // codes without a value, codes STA does not know
};
Expansion expandPattern(const QString& pattern,
                        const Settings& s,
                        const QString& project,
                        bool inner,
                        const QString& n = QString(),
                        const QString& coverLabel = QString());
QString comicFileName(const Settings& s, const QString& project);  // without .cbr or .cbz
// The resolution a picture file states (its horizontal DPI), or 0.
int statedDpi(const QString& path);

// The codes a pattern can use, with their value for this project (the Codes menu).
struct Code {
  QString code, value;
};
std::vector<Code> codes(const Settings& s, const QString& project, bool inner);

// Defaults for new projects, kept in STA's settings: the name patterns, labels and digits, CBR or
// CBZ, the JPG profile and settings, Keep the JPG files, ComicInfo.xml and a fixed publisher.
Settings loadDefaults();  // STA's original when none were saved
void saveDefaults(const Settings& s);
// s with the default fields of d (covers, folder and issue details stay s's; a non-empty publisher
// of d is used).
Settings withDefaults(Settings s, const Settings& d);

// Several cover files dropped at once: by words in the names, then by name order.
// With \p startSlot (files dropped on a slot), the unnamed files go into that slot and then the
// following empty slots in reading order (FC, IFC, IBC, BC), so dropping two files on the front
// cover fills the front and inner front cover. Without it (-1, dropped between the slots), one
// file is the front cover, two are front and back, three skip the inner back cover.
struct Assignment {
  std::array<QString, kSlots> covers;  // the result (current covers with the new ones placed)
  std::array<bool, kSlots> changed{};
  QStringList unplaced;  // files that found no free slot
  QStringList notes;     // "front.jpg → FC (name)" lines
};
Assignment assignCovers(const QStringList& files, const std::array<QString, kSlots>& current, int startSlot = -1);

// The slot a file name points to by its words, or -1.
int slotFromName(const QString& fileName);

// One archive entry's name ("<project> 001 fc.jpg"); number counts from 1 in reading order,
// slot is -1 for a page.
QString entryName(const Settings& s, const QString& project, int number, int slot);

// Series, volume, number and year from a name like "Frontier Stories v17 n02 [1948-Spring]".
void fillInfoFromName(Settings& s, const QString& projectName);

// ComicInfo.xml (the ComicRack format); slotOfEntry holds, per archive entry, its slot or -1.
QByteArray comicInfoXml(const Settings& s, const std::vector<int>& slotOfEntry);

// The ComicInfo month and day (0: none); Month "10-03" gives month 10, day 3 (1.0.93).
void comicInfoDate(const Settings& s, int* month, int* day);
// Notes on a month or day that ComicInfo.xml cannot hold.
QStringList comicInfoWarnings(const Settings& s);

// Named JPG settings, shared by all projects (ApplicationSettings).
struct Profile {
  QString name;
  JpegOptions options;
};
std::vector<Profile> loadProfiles();
void saveProfiles(const std::vector<Profile>& profiles);

QString slotCode(int slot);   // "fc", ... (the fixed short name, not the user's label)
QString slotTitle(int slot);  // "Front", ...

// The file types that can be a cover (lower case, no dot), defined once for the dialog, the drop
// handler and the "make this page a cover" check. Unlike the scan types, PNG is not a cover type.
const QStringList& coverExtensions();
bool isCoverExtension(const QString& suffix);  // any case, no dot
}  // namespace comic

#endif  // SCANTAILOR_CORE_COMICBOOK_H_
