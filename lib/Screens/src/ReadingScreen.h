// ReadingScreen: Flyleaf's reading page. Full-page book text with a small
// footer (the time on the left, how far through the book on the right).
//
// Controls:
//   next page:      Right button, tap the right part, or swipe left
//   previous page:  Left button, tap the left part, or swipe right (step 3)
//   tap the middle: back to the book list (the reader menu will open here)
// It isn't a menu (isMenu false), so swipes and the Left button reach it
// instead of meaning Back. Home works as everywhere.
//
// Page turns use the fast refresh; every 20th turn asks for a full refresh
// to clear the ghosting that slowly builds up.
//
// Plain C++ only: the book (ByteReader) and font (GlyphCache) come from
// main.cpp, so the screen tests on the computer with a string and a
// built-in font.

#pragma once

#include "ByteReader.h"
#include "GlyphCache.h"
#include "PageLayout.h"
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

  // The font to read in (nullptr = none, the screen says so). Re-lays out
  // the current page from the same position.
  void setGlyphs(GlyphCache* glyphs);

  // Opens `book` at byte `position`. The Library calls this before opening
  // the screen. `title` must stay valid while the book is open.
  void openBook(ByteReader* book, const char* title, uint32_t position);

  // Where the reader is (the first byte of the page shown): saved per book.
  uint32_t position() const { return page_.start; }
  const Page& page() const { return page_; }

  bool isMenu() const override { return false; }
  bool redrawsForStatus() const override { return false; }
  void onEnter() override;
  Response onEvent(const InputEvent& event) override;
  void draw(Canvas& canvas) override;

  // Which part of the screen a tap at x is in.
  enum class Zone { Previous, Middle, Next };
  static Zone zoneAt(int x, int screenWidth);

 private:
  Response nextPage();
  void layoutAt(uint32_t position);
  void drawLine(Canvas& canvas, const LineSpan& line, int baseline);
  void drawFooter(Canvas& canvas);

  const SystemStatus& status_;
  GlyphCache* glyphs_ = nullptr;
  ByteReader* book_ = nullptr;
  const char* title_ = "";
  PageLayout layout_;
  Page page_;
  bool laidOut_ = false;
  bool readFailed_ = false;
  int turnsSinceFull_ = 0;
};

}  // namespace tome
