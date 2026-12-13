#ifndef SCANTAILOR_CORE_COMICARCHIVE_H_
#define SCANTAILOR_CORE_COMICARCHIVE_H_

#include <QByteArray>
#include <QDateTime>
#include <QSaveFile>
#include <QString>
#include <vector>

/**
 * Writes a comic book archive whose files are stored without compression: CBR as a RAR 4.x
 * archive (the RAR 2.9 format) or CBZ as a ZIP archive.
 *
 * The RAR writer follows RARLAB's published format description (technote.txt). It uses no RARLAB
 * code and no RAR compression: every file is stored (method 0x30), which is what comic pages in
 * JPG need anyway. Non-ASCII names are written in the UTF-8 form unrar reads (the Unicode flag
 * with no encoded part after the name).
 *
 * The archive is written to a uniquely named temporary file in the same folder and replaces <path>
 * only when finish() has flushed it to disk (QSaveFile). An archive that already exists at <path>
 * therefore survives every failure, and so does any other file next to it; abort() or a failed
 * finish() removes the temporary file.
 */
class ComicArchiveWriter {
 public:
  enum Format { RAR4, ZIP };

  ComicArchiveWriter(Format format, const QString& path);
  ~ComicArchiveWriter();

  bool open(QString* error);
  bool addFile(const QString& nameInArchive, const QString& sourcePath, QString* error);
  bool addData(const QString& nameInArchive, const QByteArray& data, const QDateTime& modified, QString* error);
  bool finish(QString* error);
  void abort();

 private:
  struct ZipEntry {
    QByteArray name;
    quint32 crc = 0, size = 0, offset = 0;
    quint16 time = 0, date = 0;
  };

  bool writeRaw(const QByteArray& bytes, QString* error);
  void discardTemporaryFile();

  Format m_format;
  QString m_path;
  QSaveFile m_file;
  bool m_open = false;
  std::vector<ZipEntry> m_zipEntries;
};

namespace comic_archive {
quint32 crc32Of(const QByteArray& data);
}

#endif  // SCANTAILOR_CORE_COMICARCHIVE_H_
