// LibraryStub: a stand-in Library for testing the reader on the device
// (Flyleaf, before step 4's real book list).
//
// Finds the first .txt in /tome/books (A-Z) and shows its name and the font
// the reader will use; a tap anywhere below the title opens it in the
// reading screen. Back (arrow, swipe, Left button) returns Home as usual.
//
// Device only. Replaced by the real Library in step 4.

#pragma once

#include "DirListing.h"
#include "GlyphCache.h"
#include "ReadingScreen.h"
#include "Screen.h"
#include "SdByteReader.h"
#include "SdFileSource.h"
#include "SystemStatus.h"

namespace tome {

class LibraryStub : public Screen {
 public:
  // Loads the reader's font the first time (a card font, or the built-in
  // fallback) and returns it; sets `name` to show which.
  using FontLoader = GlyphCache* (*)(const char*& name);

  LibraryStub(const SystemStatus& status, SdFileSource& card, DirListing& listing, SdByteReader& book,
              ReadingScreen& reader, ScreenId readerId, FontLoader loadFont);

  bool hasBackButton() const override { return true; }
  void onEnter() override;
  Response onEvent(const InputEvent& event) override;
  void draw(Canvas& canvas) override;

 private:
  const SystemStatus& status_;
  SdFileSource& card_;
  DirListing& listing_;
  SdByteReader& book_;
  ReadingScreen& reader_;
  ScreenId readerId_;
  FontLoader loadFont_;
  char bookName_[DirEntry::kNameMax] = "";
  char path_[200] = "";
  const char* fontName_ = "";
  const char* problem_ = nullptr;  // why there's nothing to open (nullptr = fine)
};

}  // namespace tome
