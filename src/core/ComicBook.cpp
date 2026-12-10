#include "ComicBook.h"

#include "ImageMetadata.h"
#include "ImageMetadataLoader.h"

#include <QCollator>
#include <QObject>
#include <QDomDocument>
#include <QDomElement>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QXmlStreamWriter>
#include <algorithm>

namespace comic {

QString slotCode(int slot) {
  static const char* codes[] = {"fc", "ifc", "ibc", "bc"};
  return (slot >= 0 && slot < kSlots) ? QString::fromLatin1(codes[slot]) : QString();
}

QString slotTitle(int slot) {
  switch (slot) {
    case FC: return QObject::tr("Front");
    case IFC: return QObject::tr("Inner front");
    case IBC: return QObject::tr("Inner back");
    case BC: return QObject::tr("Back");
  }
  return QString();
}

bool Settings::isDefault() const { return *this == Settings(); }

bool Settings::operator==(const Settings& o) const {
  return covers == o.covers && pattern == o.pattern && labels == o.labels && digits == o.digits && spaces == o.spaces && cbz == o.cbz &&
         folder == o.folder && filePattern == o.filePattern && keepJpg == o.keepJpg && comicInfo == o.comicInfo &&
         series == o.series && volume == o.volume && number == o.number && year == o.year && month == o.month && day == o.day &&
         publisher == o.publisher &&
         profile == o.profile && jpeg == o.jpeg;
}

QDomElement Settings::toXml(QDomDocument& doc, const std::function<QString(const QString&)>& pack) const {
  QDomElement el = doc.createElement(QStringLiteral("comic-book"));
  el.setAttribute(QStringLiteral("format"), cbz ? QStringLiteral("cbz") : QStringLiteral("cbr"));
  el.setAttribute(QStringLiteral("pattern"), pattern);
  el.setAttribute(QStringLiteral("digits"), digits);
  if (spaces > 0) el.setAttribute(QStringLiteral("spaces"), spaces == 1 ? QStringLiteral("remove") : spaces == 2 ? QStringLiteral("underscore") : QStringLiteral("hyphen"));
  if (!folder.isEmpty()) el.setAttribute(QStringLiteral("folder"), pack(folder));
  el.setAttribute(QStringLiteral("filePattern"), filePattern);
  el.setAttribute(QStringLiteral("keepJpg"), keepJpg ? 1 : 0);
  el.setAttribute(QStringLiteral("comicInfo"), comicInfo ? 1 : 0);
  el.setAttribute(QStringLiteral("profile"), profile);
  for (int s = 0; s < kSlots; ++s) {
    QDomElement cover = doc.createElement(QStringLiteral("cover"));
    cover.setAttribute(QStringLiteral("slot"), slotCode(s));
    cover.setAttribute(QStringLiteral("label"), labels[s]);
    if (!covers[s].isEmpty()) cover.setAttribute(QStringLiteral("file"), pack(covers[s]));
    el.appendChild(cover);
  }
  QDomElement j = doc.createElement(QStringLiteral("jpeg"));
  j.setAttribute(QStringLiteral("quality"), jpeg.quality);
  j.setAttribute(QStringLiteral("noSubsampling"), jpeg.noSubsampling ? 1 : 0);
  j.setAttribute(QStringLiteral("progressive"), jpeg.progressive ? 1 : 0);
  j.setAttribute(QStringLiteral("grayscale"), jpeg.grayscaleAsGray ? 1 : 0);
  j.setAttribute(QStringLiteral("dpi"), jpeg.keepDpi ? 1 : 0);
  j.setAttribute(QStringLiteral("maxHeight"), jpeg.maxHeight);
  if (jpeg.toProjectDpi) j.setAttribute(QStringLiteral("projectDpi"), 1);
  el.appendChild(j);
  QDomElement info = doc.createElement(QStringLiteral("info"));
  info.setAttribute(QStringLiteral("series"), series);
  info.setAttribute(QStringLiteral("volume"), volume);
  info.setAttribute(QStringLiteral("number"), number);
  info.setAttribute(QStringLiteral("year"), year);
  if (!month.isEmpty()) info.setAttribute(QStringLiteral("month"), month);
  if (!day.isEmpty()) info.setAttribute(QStringLiteral("day"), day);
  info.setAttribute(QStringLiteral("publisher"), publisher);
  el.appendChild(info);
  return el;
}

Settings Settings::fromXml(const QDomElement& el, const std::function<QString(const QString&)>& resolve) {
  Settings s;
  if (el.isNull()) return s;
  s.cbz = el.attribute(QStringLiteral("format")) == QLatin1String("cbz");
  s.pattern = el.attribute(QStringLiteral("pattern"), s.pattern);
  s.digits = std::clamp(el.attribute(QStringLiteral("digits"), QStringLiteral("3")).toInt(), 1, 6);
  const QString spaces = el.attribute(QStringLiteral("spaces"));
  s.spaces = spaces == QLatin1String("remove") ? 1 : spaces == QLatin1String("underscore") ? 2 : spaces == QLatin1String("hyphen") ? 3 : 0;
  const QString folder = el.attribute(QStringLiteral("folder"));
  s.folder = folder.isEmpty() ? QString() : resolve(folder);
  s.filePattern = el.attribute(QStringLiteral("filePattern"), s.filePattern);
  // 1.0.37 to 1.0.40 kept one path: its folder, and its name as a fixed pattern.
  const QString file = el.attribute(QStringLiteral("file"));
  if (!file.isEmpty() && !el.hasAttribute(QStringLiteral("filePattern"))) {
    const QFileInfo old(resolve(file));
    s.folder = old.absolutePath();
    s.filePattern = old.completeBaseName();
  }
  s.keepJpg = el.attribute(QStringLiteral("keepJpg")) == QLatin1String("1");
  s.comicInfo = el.attribute(QStringLiteral("comicInfo")) == QLatin1String("1");
  s.profile = el.attribute(QStringLiteral("profile"), s.profile);
  for (QDomElement cover = el.firstChildElement(QStringLiteral("cover")); !cover.isNull();
       cover = cover.nextSiblingElement(QStringLiteral("cover"))) {
    const QString code = cover.attribute(QStringLiteral("slot"));
    for (int i = 0; i < kSlots; ++i) {
      if (code == slotCode(i)) {
        s.labels[i] = cover.attribute(QStringLiteral("label"), s.labels[i]);
        const QString path = cover.attribute(QStringLiteral("file"));
        s.covers[i] = path.isEmpty() ? QString() : resolve(path);
      }
    }
  }
  const QDomElement j = el.firstChildElement(QStringLiteral("jpeg"));
  if (!j.isNull()) {
    s.jpeg.quality = std::clamp(j.attribute(QStringLiteral("quality"), QStringLiteral("80")).toInt(), 1, 100);
    s.jpeg.noSubsampling = j.attribute(QStringLiteral("noSubsampling")) == QLatin1String("1");
    s.jpeg.progressive = j.attribute(QStringLiteral("progressive")) == QLatin1String("1");
    s.jpeg.grayscaleAsGray = j.attribute(QStringLiteral("grayscale"), QStringLiteral("1")) == QLatin1String("1");
    s.jpeg.keepDpi = j.attribute(QStringLiteral("dpi"), QStringLiteral("1")) == QLatin1String("1");
    s.jpeg.maxHeight = std::max(0, j.attribute(QStringLiteral("maxHeight")).toInt());
    s.jpeg.toProjectDpi = j.attribute(QStringLiteral("projectDpi")) == QLatin1String("1");
  }
  const QDomElement info = el.firstChildElement(QStringLiteral("info"));
  if (!info.isNull()) {
    s.series = info.attribute(QStringLiteral("series"));
    s.volume = info.attribute(QStringLiteral("volume"));
    s.number = info.attribute(QStringLiteral("number"));
    s.year = info.attribute(QStringLiteral("year"));
    s.month = info.attribute(QStringLiteral("month"));
    s.day = info.attribute(QStringLiteral("day"));
    s.publisher = info.attribute(QStringLiteral("publisher"));
  }
  return s;
}

int slotFromName(const QString& fileName) {
  static const QRegularExpression split(QStringLiteral("[^\\p{L}\\p{N}]+"));
  const QStringList words = QFileInfo(fileName).completeBaseName().toLower().split(split, Qt::SkipEmptyParts);
  auto has = [&](const char* w) { return words.contains(QLatin1String(w)); };
  // Inside and inner first, so "inside front" never counts as the front cover.
  if (has("ifc")) return IFC;
  if (has("ibc")) return IBC;
  for (int i = 0; i + 1 < words.size(); ++i) {
    const QString& a = words[i];
    const QString& b = words[i + 1];
    const bool inner = a == QLatin1String("inside") || a == QLatin1String("inner") || a == QLatin1String("in");
    const bool innerAfter = b == QLatin1String("inside") || b == QLatin1String("inner");
    if ((inner && b == QLatin1String("front")) || (a == QLatin1String("front") && innerAfter)) return IFC;
    if ((inner && b == QLatin1String("back")) || (a == QLatin1String("back") && innerAfter)) return IBC;
  }
  if (has("fc") || has("front")) return FC;
  if (has("bc") || has("back")) return BC;
  return -1;
}

Assignment assignCovers(const QStringList& files, const std::array<QString, kSlots>& current, const int startSlot) {
  Assignment a;
  a.covers = current;
  std::array<bool, kSlots> taken{};
  QStringList rest;
  for (const QString& file : files) {
    const int slot = slotFromName(file);
    if (slot >= 0 && !taken[slot]) {
      a.covers[slot] = file;
      a.changed[slot] = true;
      taken[slot] = true;
      a.notes << QObject::tr("%1 → %2 (name)").arg(QFileInfo(file).fileName(), slotCode(slot).toUpper());
    } else {
      rest << file;
    }
  }
  QCollator collator;
  collator.setNumericMode(true);
  collator.setCaseSensitivity(Qt::CaseInsensitive);
  std::sort(rest.begin(), rest.end(), [&](const QString& x, const QString& y) {
    return collator.compare(QFileInfo(x).fileName(), QFileInfo(y).fileName()) < 0;
  });
  // Files without a telling word fill free slots in reading order: one file is the front cover,
  // two are the front and back cover, three skip the inner back cover.
  std::vector<int> preference;
  switch (rest.size()) {
    case 0: break;
    case 1: preference = {FC}; break;
    case 2: preference = {FC, BC}; break;
    case 3: preference = {FC, IFC, BC}; break;
    default: preference = {FC, IFC, IBC, BC}; break;
  }
  for (int s : {FC, IFC, IBC, BC}) {
    if (std::find(preference.begin(), preference.end(), s) == preference.end()) preference.push_back(s);
  }
  std::vector<int> order;
  if (startSlot >= 0 && startSlot < kSlots && !taken[startSlot]) {
    // Dropped on a slot: that slot (even if it holds a cover, as for a single file), then the
    // empty slots after it in reading order, then any empty slots before it.
    order.push_back(startSlot);
    for (int s = startSlot + 1; s < kSlots; ++s) {
      if (!taken[s] && current[s].isEmpty()) order.push_back(s);
    }
    for (int s = 0; s < startSlot; ++s) {
      if (!taken[s] && current[s].isEmpty()) order.push_back(s);
    }
  } else {
    for (int s : preference) {
      if (!taken[s] && current[s].isEmpty()) order.push_back(s);
    }
  }
  for (int i = 0; i < rest.size(); ++i) {
    if (i < int(order.size())) {
      const int slot = order[size_t(i)];
      a.covers[slot] = rest[i];
      a.changed[slot] = true;
      a.notes << QObject::tr("%1 → %2 (order)").arg(QFileInfo(rest[i]).fileName(), slotCode(slot).toUpper());
    } else {
      a.unplaced << rest[i];
    }
  }
  return a;
}

namespace {
QString codeValue(const Settings& s, const QString& project, const QString& code) {
  if (code == QLatin1String("project")) return project;
  if (code == QLatin1String("series")) return s.series.trimmed();
  if (code == QLatin1String("volume")) return s.volume.trimmed();
  if (code == QLatin1String("number")) return s.number.trimmed();
  if (code == QLatin1String("year")) return s.year.trimmed();
  if (code == QLatin1String("month")) return s.month.trimmed();
  if (code == QLatin1String("day")) return s.day.trimmed();
  if (code == QLatin1String("publisher")) return s.publisher.trimmed();
  return QString();
}
const QStringList& issueCodes() {
  static const QStringList c{QStringLiteral("project"), QStringLiteral("series"), QStringLiteral("volume"), QStringLiteral("number"),
                             QStringLiteral("year"), QStringLiteral("month"), QStringLiteral("day"), QStringLiteral("publisher")};
  return c;
}
}  // namespace

Expansion expandPattern(const QString& pattern, const Settings& s, const QString& project, bool inner, const QString& n,
                        const QString& coverLabel) {
  static const QRegularExpression codeRe(QStringLiteral("(\\S*?)\\{(\\w+)(?::(\\d+))?\\}"));
  static const QRegularExpression leftover(QStringLiteral("[A-Za-z]*[\\s\\-_.,]*$"));
  Expansion e;
  QString out;
  qsizetype last = 0;
  auto it = codeRe.globalMatch(pattern);
  while (it.hasNext()) {
    const auto m = it.next();
    out += pattern.mid(last, m.capturedStart(0) - last);
    last = m.capturedEnd(0);
    QString before = m.captured(1);
    const QString code = m.captured(2);
    const int pad = m.captured(3).toInt();
    const bool known = issueCodes().contains(code) || (inner && (code == QLatin1String("n") || code == QLatin1String("cover")));
    if (!known) {
      e.warnings << QObject::tr("{%1} is not a code STA knows").arg(code);
      out += before;
      continue;
    }
    if (code == QLatin1String("cover")) {
      out += coverLabel.isEmpty() ? before : before + QLatin1Char(' ') + coverLabel;
      continue;
    }
    QString value = code == QLatin1String("n") ? n : codeValue(s, project, code);
    if (value.isEmpty()) {
      // A monthly has no day: {day} is left out without a note (1.0.93).
      if (code != QLatin1String("n") && code != QLatin1String("day")) e.warnings << QObject::tr("{%1} has no value: left out").arg(code);
      out += before.remove(leftover);
      continue;
    }
    if (pad > 0 && !value.isEmpty() && std::all_of(value.begin(), value.end(), [](QChar c) { return c.isDigit(); })) {
      value = value.rightJustified(std::min(pad, 9), QLatin1Char('0'));
    }
    out += before + value;
  }
  out += pattern.mid(last);
  // Brackets left empty or half empty, characters Windows does not allow, doubled and loose spaces.
  static const QRegularExpression emptyBrackets(QStringLiteral("[\\[(]\\s*[\\-_.,\\s]*\\s*[\\])]"));
  static const QRegularExpression openSep(QStringLiteral("([\\[(])[\\s\\-_.,]+"));
  static const QRegularExpression sepClose(QStringLiteral("[\\s\\-_.,]+([\\])])"));
  static const QRegularExpression spaces(QStringLiteral("\\s{2,}"));
  static const QRegularExpression ends(QStringLiteral("^[\\s\\-_.,]+|[\\s\\-_.,]+$"));
  out.replace(emptyBrackets, QString());
  out.replace(openSep, QStringLiteral("\\1"));
  out.replace(sepClose, QStringLiteral("\\1"));
  for (QChar& c : out) {
    if (c.unicode() < 32 || QStringLiteral("\\/:*?\"<>|").contains(c)) c = QLatin1Char('_');
  }
  out.replace(spaces, QStringLiteral(" "));
  out.replace(ends, QString());
  e.text = out;
  e.warnings.removeDuplicates();
  return e;
}

QString entryName(const Settings& s, const QString& project, int number, int slot) {
  const QString n = QString::number(number).rightJustified(std::max(1, s.digits), QLatin1Char('0'));
  const QString label = slot >= 0 ? s.labels[slot] : QString();
  QString name = expandPattern(s.pattern, s, project, true, n, label).text;
  if (name.isEmpty()) name = n;
  if (s.spaces > 0) {
    // No spaces in the files inside: removed, or one "_" or "-" (doubled separators become one).
    const QString sep = s.spaces == 1 ? QString() : s.spaces == 2 ? QStringLiteral("_") : QStringLiteral("-");
    static const QRegularExpression runs(QStringLiteral("\\s+"));
    name.replace(runs, sep);
    if (!sep.isEmpty()) {
      const QRegularExpression doubled(QRegularExpression::escape(sep) + QStringLiteral("{2,}"));
      name.replace(doubled, sep);
    }
  }
  return name + QStringLiteral(".jpg");
}

QString comicFileName(const Settings& s, const QString& project) {
  const QString name = expandPattern(s.filePattern, s, project, false).text;
  return name.isEmpty() ? expandPattern(QStringLiteral("{project}"), s, project, false).text : name;
}

std::vector<Code> codes(const Settings& s, const QString& project, bool inner) {
  std::vector<Code> list;
  for (const QString& c : issueCodes()) {
    const QString v = codeValue(s, project, c);
    list.push_back({QLatin1Char('{') + c + QLatin1Char('}'), v.isEmpty() ? QObject::tr("(empty)") : v});
    if (c == QLatin1String("number") || c == QLatin1String("volume")) {
      list.push_back({QLatin1Char('{') + c + QStringLiteral(":2}"), v.isEmpty() ? QObject::tr("(empty)") : v.rightJustified(2, QLatin1Char('0'))});
    }
  }
  list.push_back({QString(), QObject::tr("Any number after the colon pads with zeros: {number:3} gives 004")});
  if (inner) {
    list.push_back({QStringLiteral("{n}"), QObject::tr("001, 002 … in reading order")});
    list.push_back({QStringLiteral("{cover}"), QObject::tr("fc, ifc … (nothing for a page)")});
  }
  return list;
}

int statedDpi(const QString& path) {
  int dpi = 0;
  ImageMetadataLoader::load(path, [&](const ImageMetadata& m) {
    if (dpi == 0 && !m.dpi().isNull()) dpi = m.dpi().horizontal();
  });
  return dpi;
}

Settings loadDefaults() {
  QSettings q;
  Settings d;
  q.beginGroup(QStringLiteral("comicBook/defaults"));
  if (q.value(QStringLiteral("saved"), false).toBool()) {
    d.pattern = q.value(QStringLiteral("pattern"), d.pattern).toString();
    d.filePattern = q.value(QStringLiteral("filePattern"), d.filePattern).toString();
    const QStringList labels = q.value(QStringLiteral("labels")).toStringList();
    if (labels.size() == kSlots) {
      for (int i = 0; i < kSlots; ++i) d.labels[size_t(i)] = labels[i];
    }
    d.digits = std::clamp(q.value(QStringLiteral("digits"), d.digits).toInt(), 1, 6);
    d.spaces = std::clamp(q.value(QStringLiteral("spaces"), d.spaces).toInt(), 0, 3);
    d.jpeg.toProjectDpi = q.value(QStringLiteral("projectDpi"), d.jpeg.toProjectDpi).toBool();
    d.cbz = q.value(QStringLiteral("cbz"), d.cbz).toBool();
    d.profile = q.value(QStringLiteral("profile"), d.profile).toString();
    d.jpeg.quality = q.value(QStringLiteral("quality"), d.jpeg.quality).toInt();
    d.jpeg.noSubsampling = q.value(QStringLiteral("noSubsampling"), d.jpeg.noSubsampling).toBool();
    d.jpeg.progressive = q.value(QStringLiteral("progressive"), d.jpeg.progressive).toBool();
    d.jpeg.grayscaleAsGray = q.value(QStringLiteral("grayscale"), d.jpeg.grayscaleAsGray).toBool();
    d.jpeg.keepDpi = q.value(QStringLiteral("dpi"), d.jpeg.keepDpi).toBool();
    d.jpeg.maxHeight = q.value(QStringLiteral("maxHeight"), d.jpeg.maxHeight).toInt();
    d.keepJpg = q.value(QStringLiteral("keepJpg"), d.keepJpg).toBool();
    d.comicInfo = q.value(QStringLiteral("comicInfo"), d.comicInfo).toBool();
    d.publisher = q.value(QStringLiteral("publisher")).toString();
  }
  q.endGroup();
  return d;
}

void saveDefaults(const Settings& s) {
  QSettings q;
  q.beginGroup(QStringLiteral("comicBook/defaults"));
  q.setValue(QStringLiteral("saved"), true);
  q.setValue(QStringLiteral("pattern"), s.pattern);
  q.setValue(QStringLiteral("filePattern"), s.filePattern);
  q.setValue(QStringLiteral("labels"), QStringList(s.labels.begin(), s.labels.end()));
  q.setValue(QStringLiteral("digits"), s.digits);
  q.setValue(QStringLiteral("spaces"), s.spaces);
  q.setValue(QStringLiteral("projectDpi"), s.jpeg.toProjectDpi);
  q.setValue(QStringLiteral("cbz"), s.cbz);
  q.setValue(QStringLiteral("profile"), s.profile);
  q.setValue(QStringLiteral("quality"), s.jpeg.quality);
  q.setValue(QStringLiteral("noSubsampling"), s.jpeg.noSubsampling);
  q.setValue(QStringLiteral("progressive"), s.jpeg.progressive);
  q.setValue(QStringLiteral("grayscale"), s.jpeg.grayscaleAsGray);
  q.setValue(QStringLiteral("dpi"), s.jpeg.keepDpi);
  q.setValue(QStringLiteral("maxHeight"), s.jpeg.maxHeight);
  q.setValue(QStringLiteral("keepJpg"), s.keepJpg);
  q.setValue(QStringLiteral("comicInfo"), s.comicInfo);
  q.setValue(QStringLiteral("publisher"), s.publisher);
  q.endGroup();
}

Settings withDefaults(Settings s, const Settings& d) {
  s.pattern = d.pattern;
  s.filePattern = d.filePattern;
  s.labels = d.labels;
  s.digits = d.digits;
  s.spaces = d.spaces;
  s.cbz = d.cbz;
  s.profile = d.profile;
  s.jpeg = d.jpeg;
  s.keepJpg = d.keepJpg;
  s.comicInfo = d.comicInfo;
  if (!d.publisher.isEmpty()) s.publisher = d.publisher;
  return s;
}

void fillInfoFromName(Settings& s, const QString& projectName) {
  static const QRegularExpression issue(QStringLiteral("^(.*?)\\s+v(?:ol(?:ume)?)?\\.?\\s*(\\d+)\\s*(?:n|no|nr|#)\\.?\\s*(\\d+)"),
                                        QRegularExpression::CaseInsensitiveOption);
  static const QRegularExpression yearRe(QStringLiteral("(?<!\\d)(1[89]\\d\\d|20\\d\\d)(?!\\d)"));
  const auto m = issue.match(projectName);
  if (m.hasMatch()) {
    s.series = m.captured(1).trimmed();
    s.volume = QString::number(m.captured(2).toInt());
    s.number = QString::number(m.captured(3).toInt());
  } else {
    QString series = projectName;
    const int bracket = series.indexOf(QLatin1Char('['));
    if (bracket > 0) series = series.left(bracket);
    s.series = series.trimmed();
  }
  const auto y = yearRe.match(projectName);
  if (y.hasMatch()) s.year = y.captured(1);
  // "[1945-08]", "1936-09&10": the (first) month after the year.
  static const QRegularExpression monthRe(QStringLiteral("(?<!\\d)(?:1[89]\\d\\d|20\\d\\d)-(0[1-9]|1[0-2])(?!\\d)"));
  const auto mo = monthRe.match(projectName);
  if (mo.hasMatch()) s.month = mo.captured(1);
  // "[1936-10-03]": a weekly's day after the month (1.0.93).
  static const QRegularExpression dayRe(QStringLiteral("(?<!\\d)(?:1[89]\\d\\d|20\\d\\d)-(?:0[1-9]|1[0-2])-(0[1-9]|[12]\\d|3[01])(?!\\d)"));
  const auto da = dayRe.match(projectName);
  if (da.hasMatch()) s.day = da.captured(1);
}

void comicInfoDate(const Settings& s, int* month, int* day) {
  // Month "10-03" (a day typed into the Month field before 1.0.93) is month 10, day 3.
  static const QRegularExpression md(QStringLiteral("^\\s*(\\d{1,2})(?:\\s*[-/.]\\s*(\\d{1,2}))?\\s*$"));
  *month = 0;
  *day = 0;
  const auto m = md.match(s.month);
  if (m.hasMatch()) {
    const int mo = m.captured(1).toInt();
    if (mo >= 1 && mo <= 12) {
      *month = mo;
      if (!m.captured(2).isEmpty()) *day = m.captured(2).toInt();
    }
  }
  const QString dayText = s.day.trimmed();
  if (!dayText.isEmpty()) *day = dayText.toInt();
  if (*day < 1 || *day > 31) *day = 0;
}

QStringList comicInfoWarnings(const Settings& s) {
  QStringList warnings;
  int month = 0, day = 0;
  comicInfoDate(s, &month, &day);
  if (!s.month.trimmed().isEmpty() && month == 0)
    warnings << QObject::tr("Month \"%1\" is not a month from 1 to 12: ComicInfo.xml leaves it out").arg(s.month.trimmed());
  if (!s.day.trimmed().isEmpty() && day == 0)
    warnings << QObject::tr("Day \"%1\" is not a day from 1 to 31: ComicInfo.xml leaves it out").arg(s.day.trimmed());
  return warnings;
}

QByteArray comicInfoXml(const Settings& s, const std::vector<int>& slotOfEntry) {
  QByteArray out;
  QXmlStreamWriter xml(&out);
  xml.setAutoFormatting(true);
  xml.writeStartDocument();
  xml.writeStartElement(QStringLiteral("ComicInfo"));
  xml.writeNamespace(QStringLiteral("http://www.w3.org/2001/XMLSchema"), QStringLiteral("xsd"));
  xml.writeNamespace(QStringLiteral("http://www.w3.org/2001/XMLSchema-instance"), QStringLiteral("xsi"));
  auto field = [&](const char* name, const QString& value) {
    if (!value.trimmed().isEmpty()) xml.writeTextElement(QString::fromLatin1(name), value.trimmed());
  };
  field("Series", s.series);
  field("Number", s.number);
  field("Volume", s.volume);
  field("Year", s.year);
  int month = 0, day = 0;
  comicInfoDate(s, &month, &day);
  field("Month", month > 0 ? QString::number(month) : QString());
  field("Day", day > 0 ? QString::number(day) : QString());
  field("Publisher", s.publisher);
  xml.writeTextElement(QStringLiteral("PageCount"), QString::number(slotOfEntry.size()));
  xml.writeStartElement(QStringLiteral("Pages"));
  for (size_t i = 0; i < slotOfEntry.size(); ++i) {
    const int slot = slotOfEntry[i];
    if (slot < 0) continue;
    xml.writeStartElement(QStringLiteral("Page"));
    xml.writeAttribute(QStringLiteral("Image"), QString::number(i));
    xml.writeAttribute(QStringLiteral("Type"), slot == FC ? QStringLiteral("FrontCover")
                                               : slot == BC ? QStringLiteral("BackCover")
                                                            : QStringLiteral("InnerCover"));
    xml.writeEndElement();
  }
  xml.writeEndElement();
  xml.writeEndElement();
  xml.writeEndDocument();
  return out;
}

std::vector<Profile> loadProfiles() {
  QSettings settings;
  std::vector<Profile> profiles;
  const int n = settings.beginReadArray(QStringLiteral("comicBook/jpegProfiles"));
  for (int i = 0; i < n; ++i) {
    settings.setArrayIndex(i);
    Profile p;
    p.name = settings.value(QStringLiteral("name")).toString();
    p.options.quality = settings.value(QStringLiteral("quality"), 80).toInt();
    p.options.noSubsampling = settings.value(QStringLiteral("noSubsampling"), false).toBool();
    p.options.progressive = settings.value(QStringLiteral("progressive"), false).toBool();
    p.options.grayscaleAsGray = settings.value(QStringLiteral("grayscale"), true).toBool();
    p.options.keepDpi = settings.value(QStringLiteral("dpi"), true).toBool();
    p.options.maxHeight = settings.value(QStringLiteral("maxHeight"), 0).toInt();
    p.options.toProjectDpi = settings.value(QStringLiteral("projectDpi"), false).toBool();
    if (!p.name.isEmpty()) profiles.push_back(p);
  }
  settings.endArray();
  if (profiles.empty()) {
    // The first profile matches common IrfanView settings: quality 80, chroma subsampling on.
    profiles.push_back({QObject::tr("Reading copy"), JpegOptions()});
    JpegOptions archive;
    archive.quality = 92;
    archive.noSubsampling = true;
    profiles.push_back({QObject::tr("Archive"), archive});
  }
  return profiles;
}

void saveProfiles(const std::vector<Profile>& profiles) {
  QSettings settings;
  settings.remove(QStringLiteral("comicBook/jpegProfiles"));
  settings.beginWriteArray(QStringLiteral("comicBook/jpegProfiles"));
  for (int i = 0; i < int(profiles.size()); ++i) {
    settings.setArrayIndex(i);
    const Profile& p = profiles[size_t(i)];
    settings.setValue(QStringLiteral("name"), p.name);
    settings.setValue(QStringLiteral("quality"), p.options.quality);
    settings.setValue(QStringLiteral("noSubsampling"), p.options.noSubsampling);
    settings.setValue(QStringLiteral("progressive"), p.options.progressive);
    settings.setValue(QStringLiteral("grayscale"), p.options.grayscaleAsGray);
    settings.setValue(QStringLiteral("dpi"), p.options.keepDpi);
    settings.setValue(QStringLiteral("maxHeight"), p.options.maxHeight);
    settings.setValue(QStringLiteral("projectDpi"), p.options.toProjectDpi);
  }
  settings.endArray();
}
}  // namespace comic
