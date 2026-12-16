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
#include "Bookmarks.h"
#include "ChapterSource.h"
#include "ReadingMenu.h"
#include "Screen.h"
#include "SystemStatus.h"

namespace tome {

// Saves the open book's marks after a change (main.cpp: the card).
class BookmarkSaver {
 public:
  virtual ~BookmarkSaver() = default;
  virtual void saveBookmarks() = 0;
};

class ReadingScreen : public Screen {
 public:
  // The text area: 24 px side margins, footer at the bottom.
  static constexpr int kMarginX = 24;
  static constexpr int kTextTop = 28;
  static constexpr int kFooterHeight = 52;
  static constexpr int kBottomMargin = 20;  // under the text when the footer is off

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

  // Where the reader is: saved per book. Normally the first byte of the page
  // shown. While text settings are being changed it's the anchor instead:
  // the first byte of the page before the FIRST change, kept until the next
  // page turn. Every re-layout shows the page holding it, so 30 -> 22 -> 30 px
  // comes back to the very same page instead of drifting earlier.
  uint32_t position() const { return anchored_ ? anchor_ : laidOut_ ? pager_.position() : startAt_; }
  const Page& page() const { return pager_.page(); }
  const BookPager& pager() const { return pager_; }
  // 0-100 through the whole book (an EPUB: all chapters, by their sizes).
  int bookPercent() const;

  // The book's table of contents (Contents screen). None for a .txt.
  bool hasContents() const { return chapters_ != nullptr && chapters_->contentsCount() > 0; }
  const ChapterSource* chapters() const { return chapters_; }
  // The entry you're reading in: the last one whose place is on the page
  // shown or before it (in this chapter, by its id; else the last of an
  // earlier chapter).
  // -1 if none is.
  int currentContentsEntry() const;
  // Jumps to entry i: its chapter, at its id (the chapter's start if the id
  // isn't found). False if it points nowhere or can't be read.
  bool goToContents(int i);
  // The Contents screen to open from the menu (set by main.cpp).
  void setContentsScreen(ScreenId id) { contentsId_ = id; }

  // Bookmarks: the open book's list (main.cpp loads it with the book) and
  // who saves it. A page is marked if a mark's byte is on it; a ribbon then
  // shows top-right. Tapping that corner adds / removes the mark.
  static constexpr int kMarkCorner = 80;  // px square, top-right
  void setBookmarks(Bookmarks* marks, BookmarkSaver* saver) {
    marks_ = marks;
    saver_ = saver;
  }
  const Bookmarks* bookmarks() const { return marks_; }
  bool pageMarked() const;
  // Marks the page shown (or unmarks it: every mark on it). False if it can't.
  bool toggleMark();
  // Deletes mark i and saves.
  void removeBookmark(int i);
  // Jumps to mark i, like a Contents entry.
  bool goToBookmark(int i);
  void setBookmarksScreen(ScreenId id) { bookmarksId_ = id; }

  // The reading menu (middle tap). While it's open the screen counts as a
  // menu, so the Back gestures (edge swipe, Left button) close it.
  bool menuOpen() const { return menuOpen_; }
  void setMenuFonts(GlyphCache* title, GlyphCache* small) { menu_.setFonts(title, small); }
  ReadingMenu::Panel menuPanel() const { return panel_; }

  // The Text panel changes `text` (main.cpp's settings, saved by it) and
  // asks `loader` for the font in the new size / weight, then lays the page
  // out again from the same place. Without a loader the panel still opens
  // but changes nothing.
  void setTextSettings(TextSettings* text, TextFontLoader* loader) {
    text_ = text;
    loader_ = loader;
  }
  // The Settings panel changes `reading` (main.cpp's, saved through the
  // loader's readingChanged). Without it: the defaults (no footer, a full
  // refresh every 20 turns, Right = next, the corner marks).
  void setReadingSettings(ReadingSettings* reading) { reading_ = reading; }

  bool isMenu() const override { return menuOpen_; }
  bool handleBack() override;
  // The menu shows the time and battery: keep them current while it's open.
  bool redrawsForStatus() const override { return menuOpen_; }
  void onEnter() override;
  void onExit() override { menuOpen_ = false; }  // (the panel resets when it next opens)
  Response onEvent(const InputEvent& event) override;
  void draw(Canvas& canvas) override;

  // Which part of the screen a tap at x is in.
  enum class Zone { Previous, Middle, Next };
  static Zone zoneAt(int x, int screenWidth);

 private:
  Response turn(bool forward);
  Response menuEvent(const InputEvent& event);
  ReadingMenu::Info menuInfo() const;
  Response changeText(const ReadingMenu::Tap& tap);
  Response changeReading(const ReadingMenu::Tap& tap);
  void relayout(GlyphCache* glyphs);
  ReadingSettings reading() const { return reading_ != nullptr ? *reading_ : ReadingSettings{}; }
  int textHeight() const;
  int marginX() const { return text_ != nullptr ? text_->marginPx() : kMarginX; }
  void openPager();
  void drawLine(Canvas& canvas, const LineSpan& line, int baseline);
  void drawFooter(Canvas& canvas);
  void drawRibbon(Canvas& canvas);
  bool jumpTo(int chapter, uint32_t position);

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
  ScreenId contentsId_ = 0;
  ScreenId bookmarksId_ = 0;
  Bookmarks* marks_ = nullptr;
  BookmarkSaver* saver_ = nullptr;
  ReadingMenu menu_;
  bool menuOpen_ = false;
  ReadingMenu::Panel panel_ = ReadingMenu::Panel::Main;
  bool anchored_ = false;  // see position()
  uint32_t anchor_ = 0;
  TextSettings* text_ = nullptr;
  TextFontLoader* loader_ = nullptr;
  ReadingSettings* reading_ = nullptr;
};

}  // namespace tome
