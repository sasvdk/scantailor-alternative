// SPDX-License-Identifier: GPL-3.0-or-later

#include "PictureReadability.h"

#include <QFile>
#include <QImage>
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <vector>

#include "ImageLoader.h"
#include "TiffFileOpen.h"

extern "C" {
#include <jpeglib.h>
// After jpeglib.h: the warning codes (JWRN_JPEG_EOF).
#include <jerror.h>
}

namespace {
struct JpegCheckErrors {
  jpeg_error_mgr manager{};
  jmp_buf jump{};
  bool endedEarly = false;
};

void jpegFailed(j_common_ptr cinfo) {
  longjmp(reinterpret_cast<JpegCheckErrors*>(cinfo->err)->jump, 1);
}

void jpegMessage(j_common_ptr cinfo, int level) {
  // libjpeg only warns when the data stops before the end, and fills the rest with gray.
  if (level < 0 && cinfo->err->msg_code == JWRN_JPEG_EOF)
    reinterpret_cast<JpegCheckErrors*>(cinfo->err)->endedEarly = true;
}

// No C++ objects with destructors live between setjmp and longjmp here: libjpeg owns the row.
bool jpegReadable(const QByteArray& data) {
  JpegCheckErrors errors;
  jpeg_decompress_struct cinfo{};
  cinfo.err = jpeg_std_error(&errors.manager);
  errors.manager.error_exit = &jpegFailed;
  errors.manager.emit_message = &jpegMessage;
  if (setjmp(errors.jump)) {
    jpeg_destroy_decompress(&cinfo);
    return false;
  }
  jpeg_create_decompress(&cinfo);
  jpeg_mem_src(&cinfo, reinterpret_cast<const unsigned char*>(data.constData()),
               static_cast<unsigned long>(data.size()));
  jpeg_read_header(&cinfo, TRUE);
  // An eighth of the size: libjpeg still reads all of the data, but decodes far less.
  cinfo.scale_num = 1;
  cinfo.scale_denom = 8;
  jpeg_start_decompress(&cinfo);
  const JDIMENSION stride = cinfo.output_width * JDIMENSION(cinfo.output_components);
  JSAMPARRAY row = (*cinfo.mem->alloc_sarray)(reinterpret_cast<j_common_ptr>(&cinfo), JPOOL_IMAGE, stride, 1);
  while (cinfo.output_scanline < cinfo.output_height && !errors.endedEarly) {
    jpeg_read_scanlines(&cinfo, row, 1);
  }
  if (!errors.endedEarly) {
    jpeg_finish_decompress(&cinfo);
  }
  jpeg_destroy_decompress(&cinfo);
  return !errors.endedEarly;
}
// The TIFF reader goes on past a strip it cannot read and fills it with gray, so every strip or
// tile is read here; a file cut short fails on the first one that lies past its end.
bool tiffReadable(const QString& path) {
  TIFF* tif = openTiffFileForReading(path);
  if (!tif)
    return false;
  const bool tiled = TIFFIsTiled(tif) != 0;
  const tmsize_t pieceSize = tiled ? TIFFTileSize(tif) : TIFFStripSize(tif);
  const uint32_t pieces = tiled ? TIFFNumberOfTiles(tif) : TIFFNumberOfStrips(tif);
  bool readable = pieceSize > 0 && pieces > 0;
  std::vector<uint8_t> buffer(readable ? size_t(pieceSize) : 0);
  for (uint32_t piece = 0; readable && piece < pieces; ++piece) {
    const tmsize_t read = tiled ? TIFFReadEncodedTile(tif, piece, buffer.data(), pieceSize)
                                : TIFFReadEncodedStrip(tif, piece, buffer.data(), pieceSize);
    readable = read >= 0;
  }
  TIFFClose(tif);
  return readable;
}

bool startsWith(const QByteArray& data, const char* signature, int length) {
  return data.size() >= length && std::memcmp(data.constData(), signature, size_t(length)) == 0;
}
}  // namespace

bool pictureReadable(const QString& path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly) || file.size() == 0)
    return false;
  const QByteArray signature = file.peek(4);
  if (startsWith(signature, "\xff\xd8\xff", 3))
    return jpegReadable(file.readAll());
  if (startsWith(signature, "II*\0", 4) || startsWith(signature, "MM\0*", 4)) {
    file.close();
    return tiffReadable(path);
  }
  return !ImageLoader::load(file, 0).isNull();
}
