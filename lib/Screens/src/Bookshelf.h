// Bookshelf: the books on the card and what Tome remembers about them, as
// the Library and Home see them.
//
// On the reader it's src/SdBookshelf (the /tome/books folder, the state
// files in /tome/.state, opening a book in the reading screen). In tests
// it's a fake with made-up books, so the screens test on the computer.
//
// Plain C++ only.

#pragma once

#include <cstdint>

#include "CoverImage.h"

namespace tome {

class Bookshelf {
 public:
  enum class Status : uint8_t {
    Ok,
    NoCard,     // nothing answered in the slot
    CardError,  // a card is there but can't be read
    NoFolder,   // no /tome/books folder on the card
  };

  virtual ~Bookshelf() = default;

  // Read the books folder and the recent list again. Books then come in the
  // Library's order: recently opened first, then A-Z.
  virtual Status refresh() = 0;
  virtual int count() const = 0;

  // The name to show for book i (the file name without ".txt"; any language).
  virtual const char* title(int i) = 0;
  // How far through book i, 0-100, or -1 if it was never opened.
  virtual int percent(int i) = 0;

  // Open book i in the reading screen at its saved place, and make it the
  // current book. False if it couldn't be opened (the card changed?).
  virtual bool open(int i) = 0;

  // The current book (the last one opened) for Home's Continue reading card:
  // its title, or nullptr if there's none. openCurrent() opens it at its
  // saved place; false if it's gone (deleted, other card).
  virtual const char* currentTitle() = 0;
  virtual bool openCurrent() = 0;
  // How far through the current book, 0-100 (-1 if unknown), and the chapter
  // it's at (nullptr for books without chapters, like .txt).
  virtual int currentPercent() = 0;
  virtual const char* currentChapter() = 0;
  // The current book's author(s), "" if unknown (.txt).
  virtual const char* currentAuthor() { return ""; }
  // The current book's small cover for Home (kHomeCoverWidth x
  // kHomeCoverHeight, already black and white; kept in flash, no card read),
  // or nullptr: Home draws the empty frame.
  virtual const Bitmap* currentCover() { return nullptr; }

  // Book i's cover, if one has been made (a quick read). `out` stays valid
  // until the next cover() / makeCover(). False: draw the placeholder.
  virtual bool cover(int i, GrayImage& out) {
    (void)i;
    (void)out;
    return false;
  }
  // Makes book i's cover (slow: ~1 s). False if it has none it can use.
  virtual bool makeCover(int i) {
    (void)i;
    return false;
  }
};

}  // namespace tome
