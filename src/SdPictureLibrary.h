// SdPictureLibrary: the picture picker's view of the reader. Pictures are the
// .bmp files in /tome/images/home and /tome/images/sleep on the SD card; using one copies it into flash
// (PictureStore). main.cpp passes the built-in pictures, and a function to
// call after a change (it reloads Home's picture).
//
// Device only. Called from loop() only.

#pragma once

#include "CoverMaker.h"
#include "EpubBook.h"
#include "PictureLibrary.h"
#include "PictureStore.h"
#include "SdBookshelf.h"
#include "SdFileSource.h"

namespace tome {

class SdPictureLibrary : public PictureLibrary {
 public:
  SdPictureLibrary(SdFileSource& card, PictureStore& store, Bitmap homeBuiltIn, Bitmap sleepBuiltIn,
                   void (*changed)(PictureKind))
      : card_(card), store_(store), homeBuiltIn_(homeBuiltIn), sleepBuiltIn_(sleepBuiltIn), changed_(changed) {}

  FileSource::Status list(PictureKind kind, DirListing& out) override;
  const char* problem(PictureKind kind, const char* name) override;
  bool load(PictureKind kind, const char* name, uint8_t* bits, Bitmap& out) override;
  Bitmap builtIn(PictureKind kind) override { return kind == PictureKind::Home ? homeBuiltIn_ : sleepBuiltIn_; }
  const char* use(PictureKind kind, const char* name) override;
  void useBuiltIn(PictureKind kind) override;
  void current(PictureKind kind, char* out, size_t size) override { store_.current(kind, out, size); }

  // Sleep covers: the books come from `shelf`, covers are made by `maker`
  // with its own EPUB `book`.
  void setBooks(SdBookshelf* shelf, CoverMaker* maker, EpubBook* book) {
    shelf_ = shelf;
    maker_ = maker;
    book_ = book;
  }
  SleepCover sleepCover(char* pinnedName, size_t size) override { return store_.sleepCover(pinnedName, size); }
  int listBooks() override;
  const char* bookTitle(int i) override;
  const char* bookName(int i) override;
  bool loadCover(const char* bookName, uint8_t* bits, Bitmap& out) override;
  void useCover(const char* bookName) override;

  // For the sleep screen: what it should show, into `bits` (pictureBytes(Sleep)).
  // False: the sleep picture. A pinned book that's gone falls back to the
  // current book's cover.
  bool sleepScreen(uint8_t* bits, Bitmap& out);

 private:
  // "/tome/images/<home|sleep>/<name>"
  static void pathOf(PictureKind kind, const char* name, char* out, size_t size);

  SdFileSource& card_;
  PictureStore& store_;
  Bitmap homeBuiltIn_;
  Bitmap sleepBuiltIn_;
  void (*changed_)(PictureKind);
  SdBookshelf* shelf_ = nullptr;
  CoverMaker* maker_ = nullptr;
  EpubBook* book_ = nullptr;
  uint8_t* coverFile_ = nullptr;  // the flash file (kSleepCoverFileMax, PSRAM, made on first use)
};

}  // namespace tome
