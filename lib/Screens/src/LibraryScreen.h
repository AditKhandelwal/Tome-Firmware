// LibraryScreen: Flyleaf's book list (the books in /tome/books).
//
//   < Library
//   Recently opened first
//   ---------------------------------
//   [book]  Shadow Slave            37%
//   [book]  Pride and Prejudice     New
//   ...      (8 rows a page)
//   ---------------------------------
//   Swipe up for more            1 / 2
//
// - Recently opened books first (newest first), then the rest A-Z.
// - Each row shows how far through you are, or "New".
// - Tap a book: it opens in the reader at your saved place.
// - Swipe up / down: next / previous page. Back (arrow, swipe): Home.
// - No card / card error / no folder / no books: a message instead.
//
// Titles are drawn in the card font (any language) when there is one, else
// in the built-in font (English only).
//
// Plain C++ only: tests on the computer with a fake Bookshelf.

#pragma once

#include "Bookshelf.h"
#include "GlyphCache.h"
#include "ListLayout.h"
#include "Screen.h"
#include "SystemStatus.h"

namespace tome {

class LibraryScreen : public Screen {
 public:
  LibraryScreen(const SystemStatus& status, Bookshelf& shelf, ScreenId readerId)
      : status_(status), shelf_(shelf), readerId_(readerId) {}

  // The card font for titles (nullptr = built-in, English only).
  void setTitleGlyphs(GlyphCache* glyphs) { titleGlyphs_ = glyphs; }

  void onEnter() override;  // re-reads the folder
  Response onEvent(const InputEvent& event) override;
  bool hasBackButton() const override { return true; }
  void draw(Canvas& canvas) override;

  static ListLayout layout(int count);

  // For tests.
  int page() const { return page_; }
  Bookshelf::Status lastStatus() const { return shelfStatus_; }
  bool openFailed() const { return openFailed_; }

 private:
  const SystemStatus& status_;
  Bookshelf& shelf_;
  ScreenId readerId_;
  GlyphCache* titleGlyphs_ = nullptr;
  Bookshelf::Status shelfStatus_ = Bookshelf::Status::Ok;
  int page_ = 0;
  bool openFailed_ = false;  // the last tap's book couldn't be opened
};

}  // namespace tome
