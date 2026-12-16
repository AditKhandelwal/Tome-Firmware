// LibraryScreen: Flyleaf's Library (the books in /tome/books).
//
// It opens on the FEATURED page (DESIGN.md, "Library"):
//
//   < Library                         ===
//   +--------+  NOW READING
//   | cover  |  Shadow Slave Vol3      (title, up to 3 lines)
//   |196x294 |  Guiltythree
//   |        |  Chapter 212: ...
//   |        |  [=====     ] 34%
//   +--------+  Tap to continue
//   ---------------------------------
//   Recent
//   [cover] [cover] [cover]            (132 x 198, % tag on each)
//   Title   Title   Title
//        Swipe up: all books (12)
//
// - Tap the big cover / its details: continue the current book. Tap a
//   Recent cover: open that book.
// - Covers come from the cache (Bookshelf::cover); a book without one gets
//   Tome's drawn placeholder, and its cover is made afterwards in idle() (one
//   per call, ~1 s each), then the page is drawn again.
// - Swipe up: every book, as the cover grid (or the list, if chosen).
//   Swipe down on its first page, or Back: the Featured page again.
//
// The grid (all books):
//   < Library                   1 / 2  ===
//   [cover] [cover] [cover]     120 x 180, % tag on each
//   Title   Title   Title       one line each
//   [cover] [cover] [cover]
//   ...                         3 x 3 a page
//
// - Same order as the list. Tap a cover (or its title): open that book.
// - Swipe up / down: next / previous page.
//
// The list (View: List, from the menu in step 4):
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

  // The card font for titles (nullptr = built-in, English only), and its
  // smaller copy for authors, chapters and titles under covers.
  void setTitleGlyphs(GlyphCache* glyphs) { titleGlyphs_ = glyphs; }
  void setSmallGlyphs(GlyphCache* glyphs) { smallGlyphs_ = glyphs; }
  // Memory to shrink a cover into: at least kCoverScratchBytes (PSRAM).
  // Without it covers are drawn as placeholders.
  static constexpr int kCoverScratchBytes = 132 * 198;
  void setCoverMemory(uint8_t* scratch) { coverScratch_ = scratch; }

  // Featured page areas (for taps and tests).
  struct Area {
    int x, y, w, h;
    bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  };
  static Area featuredArea();      // the big cover and its details
  static Area recentArea(int slot);  // a Recent cover and its title (slot 0-2)
  static Area gridArea(int slot);    // a grid cover and its title (slot 0-8)
  static constexpr int kGridColumns = 3;
  static constexpr int kGridRows = 3;
  static constexpr int kGridPerPage = kGridColumns * kGridRows;
  static int gridPageCount(int count) { return count <= 0 ? 1 : (count + kGridPerPage - 1) / kGridPerPage; }

  enum class View { Featured, Grid, List };
  View view() const { return view_; }
  // What swipe up shows: the cover grid (default) or the list.
  void setListView(bool list) { listView_ = list; }

  void onEnter() override;  // re-reads the folder
  Response onEvent(const InputEvent& event) override;
  bool handleBack() override;  // from the list: the Featured page
  Response idle() override;    // makes one missing cover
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

  // Featured page.
  bool hasFeatured() const;  // the first book has been opened: it's the current one
  int recentBook(int slot) const;  // book index in Recent slot, or -1
  void drawFeatured(Canvas& canvas);
  void drawGrid(Canvas& canvas);
  bool listView_ = false;
  void drawBookCover(Canvas& canvas, int book, int x, int y, int w, int h);
  Response openBook(int book);
  View view_ = View::Featured;
  GlyphCache* smallGlyphs_ = nullptr;
  uint8_t* coverScratch_ = nullptr;
  // Covers still to make (books drawn with a placeholder), and which books
  // have been tried since the Library was opened.
  static constexpr int kMaxPending = kGridPerPage;
  int pending_[kMaxPending] = {};
  int pendingCount_ = 0;
  bool madeAny_ = false;
  static constexpr int kTriedBooks = 1024;
  uint8_t tried_[kTriedBooks / 8] = {};
  bool tried(int book) const { return book >= kTriedBooks || (tried_[book / 8] >> (book % 8) & 1) != 0; }
  void markTried(int book) {
    if (book < kTriedBooks) tried_[book / 8] = static_cast<uint8_t>(tried_[book / 8] | 1 << (book % 8));
  }
};

}  // namespace tome
