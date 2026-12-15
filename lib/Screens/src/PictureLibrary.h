// PictureLibrary: what the picture picker needs from the outside world.
//
// On the reader (src/SdPictureLibrary) the pictures are 1-bit BMP files in
// /tome/images on the SD card, and choosing one copies it into flash
// (PictureStore). In tests it's a fake, so the picker's list, preview and
// Use / Cancel test on the computer.
//
// Plain C++ only.

#pragma once

#include <cstddef>

#include "Bitmap.h"
#include "DirListing.h"
#include "FileSource.h"
#include "PictureKind.h"

namespace tome {

class PictureLibrary {
 public:
  virtual ~PictureLibrary() = default;

  // The .bmp files in this kind's folder (pictureFolder), A-Z (cleared first).
  virtual FileSource::Status list(PictureKind kind, DirListing& out) = 0;

  // Why `name` can't be used as this kind's picture ("Wrong size", "Not black
  // and white"...), or nullptr if it can. Reads only the file's header.
  virtual const char* problem(PictureKind kind, const char* name) = 0;

  // Read picture `name` into `bits` (pictureBytes(kind) bytes) for the
  // preview. False if it can't be read.
  virtual bool load(PictureKind kind, const char* name, uint8_t* bits, Bitmap& out) = 0;

  // The picture built into the firmware for this kind.
  virtual Bitmap builtIn(PictureKind kind) = 0;

  // Make `name` this kind's picture. nullptr if it worked, else why not.
  virtual const char* use(PictureKind kind, const char* name) = 0;
  virtual void useBuiltIn(PictureKind kind) = 0;

  // The file name of the picture in use, "" for the built-in one.
  virtual void current(PictureKind kind, char* out, size_t size) = 0;
};

}  // namespace tome
