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
//   - A newline ends the line (\n, \r\n or \r); an empty line stays empty.
//   - A UTF-8 byte-order mark at the start of the file is skipped.
//
// Plain C++ only: tests on the computer with a fake font.

#pragma once

#include <cstddef>
#include <cstdint>

#include "ByteReader.h"
#include "GlyphCache.h"

namespace tome {

// One line: draw the bytes [start, end). Trailing spaces and the newline are
// not included.
struct LineSpan {
  uint32_t start = 0;
  uint32_t end = 0;
};

constexpr int kMaxLinesPerPage = 64;

struct Page {
  uint32_t start = 0;  // where this page was laid out from
  uint32_t next = 0;   // where the next page starts (== limit at the end)
  int lineCount = 0;
  LineSpan lines[kMaxLinesPerPage];
};

class PageLayout {
 public:
  // The text area: `width` px wide, `height` px tall. Lines are spaced by the
  // font's line height; as many as fit go on a page (at least one).
  PageLayout(int width, int height) : width_(width), height_(height) {}

  // Lays out the page that starts at byte `start`, using bytes up to `limit`
  // (the end of the section or file), measured in the font `glyphs`.
  // Returns false if nothing could be read.
  bool layout(GlyphCache& glyphs, ByteReader& book, uint32_t start, uint32_t limit, Page& page);

  int linesPerPage(const GlyphCache& glyphs) const;

  // The most bytes one page may use. Far more than a page holds at any
  // readable size (Japanese at 16 px: ~1,500 characters = ~4.5 KB).
  static constexpr size_t kWindowBytes = 16 * 1024;

 private:
  static int advanceOf(GlyphCache& glyphs, uint32_t codepoint);

  int width_;
  int height_;
  uint8_t window_[kWindowBytes + 1];  // the bytes being laid out, + a 0 at the end
};

// Line-breaking rules, exposed for tests.
bool isCjk(uint32_t codepoint);
bool canBreakBetween(uint32_t before, uint32_t after);

}  // namespace tome
