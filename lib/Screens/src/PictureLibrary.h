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

  // --- Sleep: a book's cover instead of a picture (DESIGN.md "Sleep cover") ---
  // Picking a picture or the built-in one (use / useBuiltIn) ends it.
  enum class SleepCover : uint8_t {
    None,     // the sleep picture
    Current,  // the cover of the book read last (follows it)
    Pinned,   // one chosen book's cover
  };
  // What sleep shows; for Pinned, `pinnedName` gets the book's file name.
  virtual SleepCover sleepCover(char* pinnedName, size_t size) {
    if (size > 0) pinnedName[0] = '\0';
    return SleepCover::None;
  }
  // The books that can be pinned, in the Library's order. listBooks()
  // re-reads them and returns how many (0: none, or no card).
  virtual int listBooks() { return 0; }
  virtual const char* bookTitle(int i) {
    (void)i;
    return "";
  }
  virtual const char* bookName(int i) {  // its file name
    (void)i;
    return "";
  }
  // The sleep cover of book `bookName` (nullptr = the current book), made if
  // needed (~1-1.5 s), into `bits` (pictureBytes(Sleep)). False if it has
  // no cover that can be used.
  virtual bool loadCover(const char* bookName, uint8_t* bits, Bitmap& out) {
    (void)bookName;
    (void)bits;
    (void)out;
    return false;
  }
  // Sleep shows book `bookName`'s cover (pinned), or nullptr: the current book's.
  virtual void useCover(const char* bookName) { (void)bookName; }
};

}  // namespace tome
