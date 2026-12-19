#include "ComicArchive.h"

#include <zlib.h>
#include <QFile>
#include <QFileInfo>

namespace {
void put16(QByteArray& b, quint32 v) {
  b.append(char(v & 0xff));
  b.append(char((v >> 8) & 0xff));
}

void put32(QByteArray& b, quint32 v) {
  put16(b, v & 0xffff);
  put16(b, (v >> 16) & 0xffff);
}

// MS-DOS date and time, as RAR and ZIP headers store them (2-second resolution, 1980 onwards).
void dosDateTime(const QDateTime& when, quint16* time, quint16* date) {
  QDateTime local = when.isValid() ? when.toLocalTime() : QDateTime::currentDateTime();
  int year = local.date().year();
  if (year < 1980) {
    local = QDateTime(QDate(1980, 1, 1), QTime(0, 0));
    year = 1980;
  }
  *time = quint16((local.time().hour() << 11) | (local.time().minute() << 5) | (local.time().second() / 2));
  *date = quint16(((year - 1980) << 9) | (local.date().month() << 5) | local.date().day());
}

bool isAscii(const QString& s) {
  for (const QChar c : s) {
    if (c.unicode() >= 0x80)
      return false;
  }
  return true;
}

// A RAR 4 name with characters outside ASCII (LHD_UNICODE). UnRAR reads a name without the
// encoded part in the OEM code page, not as UTF-8, so the name is stored as: an ASCII fallback
// ('_' for the rest), a zero byte, then the UTF-16 name in RAR's encoding: a high byte (0 here),
// then groups of up to four characters behind a flag byte that gives two bits per character:
// 0 = one byte (a character below 256), 2 = two bytes, low then high.
QByteArray rarUnicodeName(const QString& name) {
  QByteArray out;
  for (const QChar c : name)
    out.append(c.unicode() < 0x80 ? char(c.unicode()) : '_');
  out.append('\0');
  out.append('\0');  // high byte, not used (no flag 1 entries)
  const qsizetype n = name.size();
  for (qsizetype group = 0; group < n; group += 4) {
    const qsizetype flagsAt = out.size();
    out.append('\0');
    quint8 flags = 0;
    for (qsizetype k = 0; k < 4 && group + k < n; ++k) {
      const ushort u = name[group + k].unicode();
      const int shift = 6 - int(k) * 2;
      if (u < 0x100) {
        out.append(char(u));
      } else {
        flags |= quint8(2 << shift);
        out.append(char(u & 0xff));
        out.append(char(u >> 8));
      }
    }
    out[flagsAt] = char(flags);
  }
  return out;
}

// RAR 4 block header CRC: the low 16 bits of the CRC32 of the header after its CRC field.
QByteArray rarBlock(const QByteArray& afterCrc) {
  QByteArray block;
  put16(block, comic_archive::crc32Of(afterCrc) & 0xffff);
  block.append(afterCrc);
  return block;
}
}  // namespace

quint32 comic_archive::crc32Of(const QByteArray& data) {
  uLong crc = crc32(0L, Z_NULL, 0);
  const auto* bytes = reinterpret_cast<const Bytef*>(data.constData());
  qint64 left = data.size();
  while (left > 0) {
    const uInt chunk = uInt(std::min<qint64>(left, 1 << 30));
    crc = crc32(crc, bytes, chunk);
    bytes += chunk;
    left -= chunk;
  }
  return quint32(crc);
}

ComicArchiveWriter::ComicArchiveWriter(Format format, const QString& path) : m_format(format), m_path(path) {}

ComicArchiveWriter::~ComicArchiveWriter() {
  if (m_open)
    abort();
}

bool ComicArchiveWriter::writeRaw(const QByteArray& bytes, QString* error) {
  if (m_file.write(bytes) != bytes.size()) {
    if (error)
      *error = QStringLiteral("Could not write %1: %2").arg(m_file.fileName(), m_file.errorString());
    return false;
  }
  return true;
}

void ComicArchiveWriter::discardTemporaryFile() {
  // cancelWriting() only marks the file as failed; the commit() that follows removes the
  // temporary file and leaves any archive at the target path alone.
  m_file.cancelWriting();
  m_file.commit();
}

bool ComicArchiveWriter::open(QString* error) {
  m_file.setFileName(m_path);
  // Never write in place: a folder without room for the temporary file must fail the export
  // and leave the previous archive whole.
  m_file.setDirectWriteFallback(false);
  if (!m_file.open(QIODevice::WriteOnly)) {
    if (error)
      *error = QStringLiteral("Could not create %1: %2").arg(m_file.fileName(), m_file.errorString());
    return false;
  }
  m_open = true;
  m_zipEntries.clear();
  if (m_format == RAR4) {
    // Marker block, then the main archive header (type 0x73, no flags, 13 bytes).
    QByteArray head("Rar!\x1a\x07\x00", 7);
    QByteArray main;
    main.append(char(0x73));
    put16(main, 0x0000);  // flags
    put16(main, 13);      // header size
    put16(main, 0);       // reserved
    put32(main, 0);       // reserved
    head.append(rarBlock(main));
    return writeRaw(head, error);
  }
  return true;
}

bool ComicArchiveWriter::addFile(const QString& nameInArchive, const QString& sourcePath, QString* error) {
  QFile source(sourcePath);
  if (!source.open(QIODevice::ReadOnly)) {
    if (error)
      *error = QStringLiteral("Could not read %1: %2").arg(sourcePath, source.errorString());
    return false;
  }
  const QByteArray data = source.readAll();
  if (data.size() != source.size()) {
    if (error)
      *error = QStringLiteral("Could not read all of %1").arg(sourcePath);
    return false;
  }
  return addData(nameInArchive, data, QFileInfo(sourcePath).lastModified(), error);
}

bool ComicArchiveWriter::addData(const QString& nameInArchive,
                                 const QByteArray& data,
                                 const QDateTime& modified,
                                 QString* error) {
  if (!m_open) {
    if (error)
      *error = QStringLiteral("The archive is not open");
    return false;
  }
  if (quint64(data.size()) >= 0xffffffffULL || quint64(m_file.pos()) + quint64(data.size()) >= 0xffffffffULL) {
    if (error)
      *error = QStringLiteral("The comic book file would be larger than 4 GB, which this writer does not support");
    return false;
  }
  const quint32 crc = comic_archive::crc32Of(data);
  quint16 dosTime = 0, dosDate = 0;
  dosDateTime(modified, &dosTime, &dosDate);

  if (m_format == RAR4) {
    // Backslash is RAR's path separator; comic pages sit in the archive's root anyway.
    QString name = nameInArchive;
    name.replace(QLatin1Char('/'), QLatin1Char('\\'));
    const bool unicode = !isAscii(name);
    const QByteArray nameBytes = unicode ? rarUnicodeName(name) : name.toLatin1();
    quint16 flags = 0x8000;  // LONG_BLOCK: the packed size follows the header (always set for files)
    if (unicode)
      flags |= 0x0200;  // LHD_UNICODE: an ASCII name, a zero byte, the encoded Unicode name
    QByteArray header;
    header.append(char(0x74));
    put16(header, flags);
    put16(header, quint32(32 + nameBytes.size()));  // header size
    put32(header, quint32(data.size()));            // packed size
    put32(header, quint32(data.size()));            // unpacked size
    header.append(char(2));                         // host OS: Win32
    put32(header, crc);
    put32(header, (quint32(dosDate) << 16) | dosTime);
    header.append(char(29));    // version needed to extract (2.9)
    header.append(char(0x30));  // method: store
    put16(header, quint32(nameBytes.size()));
    put32(header, 0x20);  // attributes: archive
    header.append(nameBytes);
    return writeRaw(rarBlock(header), error) && writeRaw(data, error);
  }

  ZipEntry entry;
  entry.name = nameInArchive.toUtf8();
  entry.crc = crc;
  entry.size = quint32(data.size());
  entry.offset = quint32(m_file.pos());
  entry.time = dosTime;
  entry.date = dosDate;
  QByteArray local;
  put32(local, 0x04034b50);
  put16(local, 20);      // version needed
  put16(local, 0x0800);  // names in UTF-8
  put16(local, 0);       // method: store
  put16(local, entry.time);
  put16(local, entry.date);
  put32(local, entry.crc);
  put32(local, entry.size);
  put32(local, entry.size);
  put16(local, quint32(entry.name.size()));
  put16(local, 0);  // extra field length
  local.append(entry.name);
  if (!writeRaw(local, error) || !writeRaw(data, error))
    return false;
  m_zipEntries.push_back(entry);
  return true;
}

bool ComicArchiveWriter::finish(QString* error) {
  if (!m_open) {
    if (error)
      *error = QStringLiteral("The archive is not open");
    return false;
  }
  bool ok = true;
  if (m_format == RAR4) {
    // End of archive block (type 0x7B), with the "skip if unknown" flag RAR itself writes.
    QByteArray end;
    end.append(char(0x7b));
    put16(end, 0x4000);
    put16(end, 7);
    ok = writeRaw(rarBlock(end), error);
  } else {
    if (m_zipEntries.size() > 0xffff) {
      if (error)
        *error = QStringLiteral("Too many files for a ZIP archive without ZIP64");
      ok = false;
    }
    const quint32 directoryStart = quint32(m_file.pos());
    QByteArray directory;
    for (const ZipEntry& e : m_zipEntries) {
      put32(directory, 0x02014b50);
      // Made by: Unix, version 2.0. Info-ZIP unzip 6.0 as on Ubuntu 22.04 ignores the UTF-8 flag of entries made on
      // MS-DOS and reads their names in a DOS code page, which garbles names with an en dash or an umlaut.
      put16(directory, (3 << 8) | 20);
      put16(directory, 20);  // needed
      put16(directory, 0x0800);
      put16(directory, 0);
      put16(directory, e.time);
      put16(directory, e.date);
      put32(directory, e.crc);
      put32(directory, e.size);
      put32(directory, e.size);
      put16(directory, quint32(e.name.size()));
      put16(directory, 0);     // extra
      put16(directory, 0);     // comment
      put16(directory, 0);     // disk
      put16(directory, 0);     // internal attributes
      // External attributes: a regular file, rw-r--r--, for the Unix host above; the low byte keeps the MS-DOS
      // archive attribute, as Info-ZIP's own zip does.
      put32(directory, (0100644u << 16) | 0x20);
      put32(directory, e.offset);
      directory.append(e.name);
    }
    QByteArray end;
    put32(end, 0x06054b50);
    put16(end, 0);
    put16(end, 0);
    put16(end, quint32(m_zipEntries.size()));
    put16(end, quint32(m_zipEntries.size()));
    put32(end, quint32(directory.size()));
    put32(end, directoryStart);
    put16(end, 0);
    ok = ok && writeRaw(directory + end, error);
  }
  m_open = false;
  if (!ok) {
    discardTemporaryFile();
    return false;
  }
  // commit() flushes to disk and then replaces the old archive in one step; on failure it
  // removes its temporary file and leaves the old archive alone.
  if (!m_file.commit()) {
    if (error)
      *error = QStringLiteral("Could not write %1: %2").arg(m_path, m_file.errorString());
    return false;
  }
  return true;
}

void ComicArchiveWriter::abort() {
  if (m_open) {
    discardTemporaryFile();
    m_open = false;
  }
}
