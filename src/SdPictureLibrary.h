// SdPictureLibrary: the picture picker's view of the reader. Pictures are the
// .bmp files in /tome/images/home and /tome/images/sleep on the SD card; using one copies it into flash
// (PictureStore). main.cpp passes the built-in pictures, and a function to
// call after a change (it reloads Home's picture).
//
// Device only. Called from loop() only.

#pragma once

#include "PictureLibrary.h"
#include "PictureStore.h"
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

 private:
  // "/tome/images/<home|sleep>/<name>"
  static void pathOf(PictureKind kind, const char* name, char* out, size_t size);

  SdFileSource& card_;
  PictureStore& store_;
  Bitmap homeBuiltIn_;
  Bitmap sleepBuiltIn_;
  void (*changed_)(PictureKind);
};

}  // namespace tome
