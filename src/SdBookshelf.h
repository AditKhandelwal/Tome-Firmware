// SdBookshelf: the Library's books on the SD card (Bookshelf).
//
// - Books: the .txt files in /tome/books, recently opened first, then A-Z.
// - Per book: /tome/.state/<id>.book (BookState: position, size, title,
//   first/last opened), written after every page turn through a temporary
//   file and FreeInk's replaceFile, so a power cut leaves the old or the new
//   version, never half of one.
// - Recent list: /tome/.state/recent. /tome/.state is marked hidden.
// - The current book's file name and title are also kept in NVS (the
//   device's settings store, ~1 ms), so Home can show it at boot without
//   mounting the card (~390 ms).
//
// Device only. Called from loop() only.

#pragma once

#include "Bookshelf.h"
#include "BookState.h"
#include "DirListing.h"
#include "GlyphCache.h"
#include "ReadingScreen.h"
#include "RecentBooks.h"
#include "Bookmarks.h"
#include "CoverMaker.h"
#include "EpubBook.h"
#include "SdByteReader.h"
#include "PictureStore.h"
#include "SdFileSource.h"
#include "SystemStatus.h"

namespace tome {

class SdBookshelf : public Bookshelf {
 public:
  // Loads the reader's fonts the first time (see main.cpp) and returns the
  // reading font.
  using FontLoader = GlyphCache* (*)();

  SdBookshelf(const SystemStatus& status, SdFileSource& card, DirListing& listing, SdByteReader& book,
              ReadingScreen& reader, FontLoader loadFont)
      : status_(status), card_(card), listing_(listing), book_(book), reader_(reader), loadFont_(loadFont) {}

  // Reads the current book's name and title from NVS (at boot).
  void loadCurrent();

  // Covers: made by `maker`, with `book` as its own EPUB (so making a cover
  // or reading a title never closes the book being read). `flash` keeps
  // Home's small copy of the current book's cover.
  void setCovers(CoverMaker* maker, EpubBook* book, PictureStore* flash) {
    covers_ = maker;
    coverBook_ = book;
    flash_ = flash;
  }

  Status refresh() override;
  int count() const override { return listing_.count(); }
  const char* title(int i) override;  // valid until the next call
  int percent(int i) override;
  bool open(int i) override;
  const char* currentTitle() override { return currentTitle_[0] ? currentTitle_ : nullptr; }
  bool openCurrent() override;
  int currentPercent() override { return currentPercent_; }
  const char* currentChapter() override { return currentChapter_[0] ? currentChapter_ : nullptr; }
  const char* currentAuthor() override { return currentAuthor_; }
  bool cover(int i, GrayImage& out) override;
  bool makeCover(int i) override;
  const Bitmap* currentCover() override;
  // File names (no folder): Library row i's, and the current book's ("" = none).
  const char* fileName(int i) const { return listing_.at(order_[i]).name; }
  const char* currentName() const { return currentName_; }
  static constexpr const char* kFolder = "/tome/books";

  // After a page turn: save the reader's position if it moved.
  void savePosition(uint32_t position, int chapter, int bookPercent);

  // The open book's bookmarks (PSRAM, made on the first call; nullptr if
  // there's no room). Change them, then saveMarks().
  Bookmarks* marks();
  bool saveMarks();

  // The reader now shows something else (a test command): stop saving
  // positions into the current book until one is opened again.
  void detach() {
    bookOpen_ = false;
    if (marks_ != nullptr) marks_->clear();  // not the test text's marks
  }

 private:
  bool openByName(const char* name);
  bool rowId(int i, char* id, uint32_t* size);
  bool rowState(int i, char* id, BookState& state, uint32_t* size);
  void rowPath(int i, char* out, size_t size) const;
  bool readState(const char* id, BookState& out);
  bool writeState(const char* id, const BookState& state);
  void loadRecent();
  void saveRecent();
  bool writeSafely(const char* path, const uint8_t* data, size_t length);
  bool ensureStateFolder();
  uint32_t now() const;
  void rememberPercent();

  const SystemStatus& status_;
  SdFileSource& card_;
  DirListing& listing_;
  SdByteReader& book_;
  ReadingScreen& reader_;
  FontLoader loadFont_;

  int order_[1000] = {};      // listing index for each Library row
  int8_t percents_[1000] = {};  // per Library row: -2 = not read yet
  RecentBooks recent_;
  bool recentLoaded_ = false;
  bool stateFolderReady_ = false;

  // The open (current) book.
  char currentName_[DirEntry::kNameMax] = "";
  char currentTitle_[BookState::kTitleMax + 1] = "";
  char currentChapter_[BookState::kTitleMax + 1] = "";
  char currentAuthor_[BookState::kTitleMax + 1] = "";  // EPUB: its creators; "" = unknown  // EPUB: the chapter's contents name; "" = none
  void rememberChapter();
  char currentId_[kBookIdChars] = "";
  int currentPercent_ = -1;  // kept in NVS too, so Home has it at boot
  BookState state_;
  bool bookOpen_ = false;
  EpubBook epub_;
  Bookmarks* marks_ = nullptr;      // ~14 KB, PSRAM
  uint8_t* marksBytes_ = nullptr;   // the file, read or written (kBookmarksMaxBytes, PSRAM)
  void loadMarks();
  static constexpr int kTitleCacheRows = 1000;
  static constexpr size_t kTitleRoom = BookState::kTitleMax + 1;
  char* titles_ = nullptr;  // EPUB titles per Library row (PSRAM, made on first use)
  CoverMaker* covers_ = nullptr;
  EpubBook* coverBook_ = nullptr;

  // Home's small cover (flash copy). Read from flash the first time Home
  // asks; remade when a different book is opened.
  PictureStore* flash_ = nullptr;
  bool allocateHomeCover();
  void loadHomeCover();
  void updateHomeCover(const char* path);
  uint8_t* homeFile_ = nullptr;  // the flash file, then the bits point into it (PSRAM)
  uint8_t* homeGray_ = nullptr;  // the cover shrunk to Home's size, before dithering (PSRAM)
  uint8_t* homeBits_ = nullptr;
  Bitmap homeCover_{};
  char homeCoverName_[DirEntry::kNameMax] = "";  // the book it belongs to; "" = none
  bool homeCoverLoaded_ = false;
};

}  // namespace tome
