#include "PageLayout.h"

#include "Utf8.h"

namespace tome {

namespace {

bool isSpace(uint32_t cp) { return cp == ' ' || cp == '\t'; }

// Kinsoku: characters that may not start a line (closing punctuation, small
// kana, the long-vowel mark) and that may not end one (opening brackets).
bool noBreakBefore(uint32_t cp) {
  switch (cp) {
    case 0x3001: case 0x3002:  // 、。
    case 0xFF0C: case 0xFF0E:  // ，．
    case 0x300D: case 0x300F:  // 」』
    case 0xFF09: case 0x3009: case 0x300B: case 0x3011:  // ）〉》】
    case 0xFF01: case 0xFF1F:  // ！？
    case 0x30FC:  // ー
    case 0x2026:  // …
    case 0x3041: case 0x3043: case 0x3045: case 0x3047: case 0x3049:  // ぁぃぅぇぉ
    case 0x3063: case 0x3083: case 0x3085: case 0x3087:              // っゃゅょ
    case 0x30A1: case 0x30A3: case 0x30A5: case 0x30A7: case 0x30A9:  // ァィゥェォ
    case 0x30C3: case 0x30E3: case 0x30E5: case 0x30E7:              // ッャュョ
      return true;
    default:
      return false;
  }
}

bool noBreakAfter(uint32_t cp) {
  switch (cp) {
    case 0x300C: case 0x300E:  // 「『
    case 0xFF08: case 0x3008: case 0x300A: case 0x3010:  // （〈《【
      return true;
    default:
      return false;
  }
}

// Byte-order mark: some editors put EF BB BF at the start of UTF-8 files.
bool startsWithBom(const uint8_t* p, size_t length) {
  return length >= 3 && p[0] == 0xEF && p[1] == 0xBB && p[2] == 0xBF;
}

}  // namespace

bool isCjk(uint32_t cp) {
  return (cp >= 0x2E80 && cp <= 0x9FFF)     // CJK punctuation, kana, kanji
         || (cp >= 0xF900 && cp <= 0xFAFF)  // more kanji
         || (cp >= 0xFF00 && cp <= 0xFFEF)  // full-width forms
         || (cp >= 0x20000 && cp <= 0x3FFFF);  // rare kanji
}

bool canBreakBetween(uint32_t before, uint32_t after) {
  if (!isCjk(before) && !isCjk(after)) return false;  // Latin breaks only at spaces
  return !noBreakBefore(after) && !noBreakAfter(before);
}

PageLayout::PageLayout(GlyphCache& glyphs, int width, int height)
    : glyphs_(glyphs), width_(width), height_(height) {}

int PageLayout::linesPerPage() const {
  const int lineHeight = glyphs_.lineHeight() > 0 ? glyphs_.lineHeight() : 1;
  int lines = height_ / lineHeight;
  if (lines < 1) lines = 1;
  if (lines > kMaxLinesPerPage) lines = kMaxLinesPerPage;
  return lines;
}

int PageLayout::advanceOf(uint32_t cp) {
  if (cp == '\t') cp = ' ';
  const GlyphCache::Entry* e = glyphs_.find(cp);
  if (e == nullptr) e = glyphs_.find('?');  // drawn as '?' (Canvas does the same)
  return e ? e->metrics.advance : 0;
}

bool PageLayout::layout(ByteReader& book, uint32_t start, uint32_t limit, Page& page) {
  page = Page{};
  page.start = page.next = start;
  if (limit > book.size()) limit = book.size();
  if (start >= limit) return true;  // nothing left: an empty page

  // Read the bytes this page could use.
  size_t want = limit - start;
  const bool cutShort = want > kWindowBytes;  // more text follows the window
  if (cutShort) want = kWindowBytes;
  size_t length = book.read(start, window_, want);
  if (length == 0) return false;
  if (cutShort && length == want) {
    // Don't end the window in the middle of a character: back up over the
    // follow-on bytes (10xxxxxx) and the first byte of the cut character.
    size_t end = length;
    while (end > 0 && (window_[end - 1] & 0xC0) == 0x80) --end;
    if (end > 0 && window_[end - 1] >= 0xC0) --end;
    length = end;
  }
  for (size_t i = 0; i < length; ++i) {
    if (window_[i] == 0) window_[i] = ' ';  // a 0 byte would end the text early
  }
  window_[length] = 0;
  const bool moreAfterWindow = start + length < limit;

  size_t lineStart = (start == 0 && startsWithBom(window_, length)) ? 3 : 0;
  const int maxLines = linesPerPage();
  while (page.lineCount < maxLines && lineStart < length) {
    // Fill one line. A "break" is a place the line may end: lineEnd = where
    // its drawn text stops, nextStart = where the next line begins.
    size_t pos = lineStart;
    size_t breakEnd = 0, breakNext = 0;
    bool haveBreak = false;
    size_t spacesFrom = 0;  // where the current run of spaces began
    bool inSpaces = false;
    uint32_t previous = 0;
    int x = 0;
    size_t lineEnd = length, nextStart = length;
    bool newline = false;
    bool hitWindowEnd = true;

    while (pos < length) {
      const char* p = reinterpret_cast<const char*>(window_ + pos);
      const uint32_t cp = nextCodepoint(p);
      const size_t after = reinterpret_cast<const uint8_t*>(p) - window_;

      if (cp == '\n' || cp == '\r') {
        lineEnd = inSpaces ? spacesFrom : pos;
        nextStart = (cp == '\r' && window_[after] == '\n') ? after + 1 : after;
        newline = true;
        hitWindowEnd = false;
        break;
      }
      if (isSpace(cp)) {
        // Spaces never push a line over: they hang off its end.
        if (!inSpaces) spacesFrom = pos;
        inSpaces = true;
        x += advanceOf(cp);
        previous = cp;
        pos = after;
        continue;
      }
      if (inSpaces && pos > lineStart) {  // a word starts after spaces
        haveBreak = true, breakEnd = spacesFrom, breakNext = pos;
      } else if (pos > lineStart && canBreakBetween(previous, cp)) {
        haveBreak = true, breakEnd = breakNext = pos;
      }
      inSpaces = false;

      const int advance = advanceOf(cp);
      if (x + advance > width_ && pos > lineStart) {
        if (haveBreak && breakNext > lineStart) {  // end at the last break
          lineEnd = breakEnd, nextStart = breakNext;
        } else {
          lineEnd = nextStart = pos;  // one long word: split it here
        }
        hitWindowEnd = false;
        break;
      }
      x += advance;
      previous = cp;
      pos = after;
    }
    if (hitWindowEnd) lineEnd = inSpaces ? spacesFrom : length;

    // A line cut off by the end of the window (not the end of the text) isn't
    // finished: leave it for the next page, unless it's the only line.
    if (hitWindowEnd && moreAfterWindow && page.lineCount > 0) break;

    page.lines[page.lineCount++] = {start + static_cast<uint32_t>(lineStart), start + static_cast<uint32_t>(lineEnd)};
    // Wrapped lines drop the spaces they broke at; after a newline,
    // leading spaces (indentation) are kept.
    if (!newline) {
      while (nextStart < length && isSpace(window_[nextStart])) ++nextStart;
    }
    lineStart = nextStart;
  }
  page.next = start + static_cast<uint32_t>(lineStart);
  return true;
}

}  // namespace tome
