// PageLayout: works out which text goes on one page, starting from a byte
// position in a book.
//
// A page is a list of lines, and each line is a range of bytes in the file
// (nothing is copied or stored). Drawing reads those bytes again and draws
// them with Canvas::drawText. Because a page is described by byte positions,
// a saved reading position (a byte offset) stays meaningful when the font or
// size changes: the pages are just laid out again from there.
//
// Line breaking, greedy (fill each line as far as it goes):
//   - Latin text breaks after spaces; spaces at the end of a line hang off
//     it and spaces at the start of a wrapped line are dropped.
//   - Japanese and Chinese have no spaces, so a line may break between any
//     two of those characters, except that closing punctuation (。、」 ...)
//     never starts a line and opening brackets (「『 ...) never end one
//     (the Japanese rule called kinsoku).
//   - A word wider than the whole line is split between characters.
//   - A newline ends the line (\n, \r\n or \r, or the line-break mark);
//     an empty line stays empty.
//   - Marks (bold, italic, heading ... see TextMarks.h) and soft hyphens take
//     no room.
//   - A UTF-8 byte-order mark at the start of the file is skipped.
//
// It works on text already in memory (a section of the book, see
// BookPager), so laying out a page never touches the card.
//
// Plain C++ only: tests on the computer with a fake font.

#pragma once

#include <cstddef>
#include <cstdint>

#include "GlyphCache.h"

namespace tome {

// One line: draw the bytes [start, end). Trailing spaces and the newline are
// not included.
struct LineSpan {
  uint32_t start = 0;
  uint32_t end = 0;
  int16_t indent = 0;  // px from the left edge (a paragraph's first line)
  int16_t y = 0;       // px from the top of the text area to the top of this line
};

// Text in memory: `length` bytes that are the book's bytes from offset
// `base` on. bytes[length] must be 0, and there must be no other 0 bytes
// (BookPager turns them into spaces), so decoding can't run past the end.
struct TextSpan {
  const uint8_t* bytes = nullptr;
  uint32_t base = 0;
  uint32_t length = 0;
};

constexpr int kMaxLinesPerPage = 64;

struct Page {
  uint32_t start = 0;  // where this page was laid out from
  uint32_t next = 0;   // where the next page starts (== the text's end on the last page)
  int lineCount = 0;
  LineSpan lines[kMaxLinesPerPage];
};

class PageLayout {
 public:
  // The text area: `width` px wide, `height` px tall. Lines are spaced by the
  // font's line height (times the line spacing); as many as fit go on a page
  // (at least one).
  PageLayout(int width, int height) : width_(width), height_(height) {}
  void setSize(int width, int height) {
    width_ = width;
    height_ = height;
  }
  int width() const { return width_; }

  // Line spacing in percent of the font's line height (100 = as the font
  // says), and extra px after each paragraph (a '\n'; not after a line
  // break). Defaults: 100, 0.
  void setSpacing(int lineSpacingPercent, int paragraphGap) {
    spacing_ = lineSpacingPercent < 50 ? 50 : lineSpacingPercent;
    gap_ = paragraphGap < 0 ? 0 : paragraphGap;
  }
  // Px from one line's top to the next one's (within a paragraph).
  int lineStep(const GlyphCache& glyphs) const;

  // Lays out the page that starts at book offset `start` (inside `text`),
  // using text up to the span's end, measured in the font `glyphs`. Returns
  // false if `start` isn't inside the span.
  bool layout(GlyphCache& glyphs, const TextSpan& text, uint32_t start, Page& page);

  // First-line indent for paragraphs, in px (0 = none, as for .txt books).
  // Not indented, as in printed books: the first paragraph of the text, and
  // one right after a heading, a scene break or an empty line; headings and
  // scene breaks themselves; lines after a line break.
  void setParagraphIndent(int px) { indent_ = px; }
  int paragraphIndent() const { return indent_; }

 private:
  static int advanceOf(GlyphCache& glyphs, uint32_t codepoint);

  int indentFor(const TextSpan& text, uint32_t at) const;

  int width_;
  int height_;
  int indent_ = 0;
  int spacing_ = 100;
  int gap_ = 0;
};

// Line-breaking rules, exposed for tests.
bool isCjk(uint32_t codepoint);
bool canBreakBetween(uint32_t before, uint32_t after);

}  // namespace tome
