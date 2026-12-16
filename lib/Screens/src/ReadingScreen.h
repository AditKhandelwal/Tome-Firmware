// ReadingScreen: Flyleaf's reading page. Full-page book text with a small
// footer (the time on the left, how far through the book on the right).
//
// Controls:
//   next page:      Right button, tap the right part, or swipe left
//   previous page:  Left button, tap the left part, or swipe right
//   tap the middle: back to the book list (the reader menu will open here)
// It isn't a menu (isMenu false), so swipes and the Left button reach it
// instead of meaning Back. Home works as everywhere.
//
// Page turns use the fast refresh; every 20th turn asks for a full refresh
// to clear the ghosting that slowly builds up.
//
// The paging itself (sections, page starts) is BookPager's job; this screen
// draws the page and turns input into page turns.
//
// Plain C++ only: the book (ByteReader), font (GlyphCache) and section memory
// come from main.cpp, so the screen tests on the computer with a string and
// a built-in font.

#pragma once

#include "ByteReader.h"
#include "GlyphCache.h"
#include "BookPager.h"
#include "ChapterSource.h"
#include "ReadingMenu.h"
#include "Screen.h"
#include "SystemStatus.h"

namespace tome {

class ReadingScreen : public Screen {
 public:
  // The text area: 24 px side margins, footer at the bottom.
  static constexpr int kMarginX = 24;
  static constexpr int kTextTop = 28;
  static constexpr int kFooterHeight = 52;
  static constexpr int kFullRefreshEvery = 20;  // page turns

  explicit ReadingScreen(const SystemStatus& status);

  // Memory for the current section (BookPager::kMemoryBytes). Set once.
  void setSectionMemory(uint8_t* memory, size_t capacity) { pager_.setMemory(memory, capacity); }

  // The font to read in (nullptr = none, the screen says so). Re-lays out
  // the current page from the same position.
  void setGlyphs(GlyphCache* glyphs);

  // Opens `book` at byte `position`. The Library calls this before opening
  // the screen. `title` must stay valid while the book is open.
  void openBook(ByteReader* book, const char* title, uint32_t position);

  // Opens a book of chapters (an EPUB) at `chapter`, byte `position` in its
  // text. Page turns then run on into the next / previous chapter (empty
  // ones are skipped). False if that chapter can't be read.
  bool openChapters(ChapterSource* chapters, const char* title, int chapter, uint32_t position);
  int chapter() const { return chapter_; }

  // Indent each paragraph's first line (EPUBs: yes, .txt: no). About one
  // "M" wide in the reading font. Set before openBook().
  void setIndentParagraphs(bool on) { indentParagraphs_ = on; }

  // Where the reader is (the first byte of the page shown): saved per book.
  uint32_t position() const { return laidOut_ ? pager_.position() : startAt_; }
  const Page& page() const { return pager_.page(); }
  const BookPager& pager() const { return pager_; }
  // 0-100 through the whole book (an EPUB: all chapters, by their sizes).
  int bookPercent() const;

  // The reading menu (middle tap). While it's open the screen counts as a
  // menu, so the Back gestures (edge swipe, Left button) close it.
  bool menuOpen() const { return menuOpen_; }
  void setMenuFonts(GlyphCache* title, GlyphCache* small) { menu_.setFonts(title, small); }

  bool isMenu() const override { return menuOpen_; }
  bool handleBack() override;
  // The menu shows the time and battery: keep them current while it's open.
  bool redrawsForStatus() const override { return menuOpen_; }
  void onEnter() override;
  void onExit() override { menuOpen_ = false; }
  Response onEvent(const InputEvent& event) override;
  void draw(Canvas& canvas) override;

  // Which part of the screen a tap at x is in.
  enum class Zone { Previous, Middle, Next };
  static Zone zoneAt(int x, int screenWidth);

 private:
  Response turn(bool forward);
  Response menuEvent(const InputEvent& event);
  ReadingMenu::Info menuInfo() const;
  void openPager();
  void drawLine(Canvas& canvas, const LineSpan& line, int baseline);
  void drawFooter(Canvas& canvas);

  const SystemStatus& status_;
  GlyphCache* glyphs_ = nullptr;
  Response changeChapter(bool forward);

  ByteReader* book_ = nullptr;
  ChapterSource* chapters_ = nullptr;  // null for a single-file book (.txt)
  int chapter_ = 0;
  const char* title_ = "";
  BookPager pager_;
  bool indentParagraphs_ = false;
  uint32_t startAt_ = 0;  // where to open (before the first layout)
  bool laidOut_ = false;
  bool readFailed_ = false;
  int turnsSinceFull_ = 0;
  ReadingMenu menu_;
  bool menuOpen_ = false;
};

}  // namespace tome
