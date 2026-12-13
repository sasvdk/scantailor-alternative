// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_TIFFFILEOPEN_H_
#define SCANTAILOR_CORE_TIFFFILEOPEN_H_

#include <tiffio.h>

#include <QFile>
#include <QString>

// Opens the TIFF file at a path for reading and returns null when that fails. libtiff takes a wide-character path
// only on Windows (TIFFOpenW); elsewhere the file name goes in the encoding of the file system.
inline TIFF* openTiffFileForReading(const QString& path) {
#ifdef Q_OS_WIN
  return TIFFOpenW(reinterpret_cast<const wchar_t*>(path.utf16()), "r");
#else
  return TIFFOpen(QFile::encodeName(path).constData(), "r");
#endif
}

#endif
