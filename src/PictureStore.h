// PictureStore: the chosen Home and sleep pictures, kept in the reader's own
// flash (LittleFS on the 3.4 MB "spiffs" partition, unused until now).
//
// Choosing a picture copies its BMP from the SD card into flash, so boot and
// sleep never have to mount the card (~0.4 s), and the picture still shows
// with the card taken out. A copy is written to a temporary file and then
// renamed over the old one, so a power cut mid-copy leaves the old picture.
// No stored picture (or a broken one) = the built-in picture.
//
// Device only (LittleFS, SdFat). Called from loop() only.

#pragma once

#include <cstddef>
#include <cstdint>

#include "Bitmap.h"
#include "PictureKind.h"
#include "SdFileSource.h"

namespace tome {

class PictureStore {
 public:
  // Mount the flash file system. The first time ever the partition is blank,
  // so it is formatted (once). False if that fails: then only built-ins show.
  bool begin();

  // Copy the BMP at sdPath (on the card) in as this kind's picture.
  // Returns nullptr if it worked, otherwise why not (for the log / picker).
  const char* use(PictureKind kind, const char* sdPath, SdFileSource& card);

  // Back to the built-in picture (deletes the stored copy).
  void useBuiltIn(PictureKind kind);

  // Read this kind's stored picture into `bits` (pictureBytes(kind) bytes)
  // and point `out` at it. False if there's none (use the built-in).
  bool load(PictureKind kind, uint8_t* bits, Bitmap& out);

  // The card file name (no folder) of the stored picture, "" if built-in.
  void current(PictureKind kind, char* out, size_t size);

  // For the picker, straight from the card (the card must be mounted):
  // why sdPath can't be this kind's picture (nullptr = it can), and reading
  // it for the preview.
  static const char* problemOnCard(PictureKind kind, const char* sdPath);
  static bool loadFromCard(PictureKind kind, const char* sdPath, uint8_t* bits, Bitmap& out);

  // Home's small cover of the current book (/bookcover.bin, a CoverImage.h
  // "THC1" file, ~1.2 KB). Saved tmp-then-rename; load returns the bytes
  // read (0 = none).
  bool saveBookCover(const uint8_t* data, size_t length);
  size_t loadBookCover(uint8_t* out, size_t room);
  void removeBookCover();

 private:
  bool mounted_ = false;
};

}  // namespace tome
