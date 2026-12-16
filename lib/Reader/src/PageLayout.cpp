#include "PageLayout.h"

#include "TextMarks.h"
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

int PageLayout::lineStep(const GlyphCache& glyphs) const {
  const int lineHeight = glyphs.lineHeight() > 0 ? glyphs.lineHeight() : 1;
  const int step = (lineHeight * spacing_ + 50) / 100;
  return step > 0 ? step : 1;
}

// The indent for a line starting at book offset `at` (see setParagraphIndent).
int PageLayout::indentFor(const TextSpan& text, uint32_t at) const {
  if (indent_ <= 0 || at == 0) return 0;  // off, or the very start of the text
  const uint8_t* b = text.bytes;
  const uint32_t i = at - text.base;  // index in the span
  if (i > 0 && b[i - 1] != '\n' && b[i - 1] != '\r') return 0;  // not a paragraph's first line
  const uint8_t first = b[i];
  if (first == '\n' || first == static_cast<uint8_t>(mark::kHeading) ||
      first == static_cast<uint8_t>(mark::kSceneBreak)) {
    return 0;  // an empty line, a heading, a scene break
  }
  if (i < 2) return indent_;  // the paragraph before isn't in memory: indent
  if (b[i - 2] == '\n') return 0;  // after an empty line
  // The paragraph before: is it a heading or a scene break?
  uint32_t j = i - 2;
  while (j > 0 && b[j - 1] != '\n') --j;
  if (j == 0 && text.base != 0) return indent_;  // its start isn't in memory
  const uint8_t before = b[j];
  if (before == static_cast<uint8_t>(mark::kHeading) || before == static_cast<uint8_t>(mark::kSceneBreak)) return 0;
  return indent_;
}

int PageLayout::advanceOf(GlyphCache& glyphs, uint32_t cp) {
  if (cp == '\t') cp = ' ';
  const GlyphCache::Entry* e = glyphs.find(cp);
  if (e == nullptr) e = glyphs.find('?');  // drawn as '?' (Canvas does the same)
  return e ? e->metrics.advance : 0;
}

bool PageLayout::layout(GlyphCache& glyphs, const TextSpan& text, uint32_t start, Page& page) {
  page = Page{};
  page.start = page.next = start;
  const uint32_t end = text.base + text.length;
  if (start < text.base || start >= end) return start == end;  // at the very end: an empty page

  // Work on the text from `start` on. It ends in a 0 byte (TextSpan's rule),
  // so the UTF-8 decoder can never read past it.
  const uint8_t* w = text.bytes + (start - text.base);
  const size_t length = end - start;

  size_t lineStart = (start == 0 && startsWithBom(w, length)) ? 3 : 0;
  // Lines go down the page at `y`: each takes `step`; a paragraph end adds
  // the gap. A line goes on the page if all of it fits (the first always does).
  const int step = lineStep(glyphs);
  int y = 0;
  while (page.lineCount < kMaxLinesPerPage && lineStart < length && (page.lineCount == 0 || y + step <= height_)) {
    // Fill one line. A "break" is a place the line may end: lineEnd = where
    // its drawn text stops, nextStart = where the next line begins.
    size_t pos = lineStart;
    size_t breakEnd = 0, breakNext = 0;
    bool haveBreak = false;
    size_t spacesFrom = 0;  // where the current run of spaces began
    bool inSpaces = false;
    uint32_t previous = 0;
    const int indent = indentFor(text, start + static_cast<uint32_t>(lineStart));
    int x = indent;
    size_t lineEnd = length, nextStart = length;
    bool newline = false;
    bool paragraphEnd = false;  // ended by '\n' / '\r' (not a line break mark)
    bool hitTextEnd = true;

    while (pos < length) {
      const char* p = reinterpret_cast<const char*>(w + pos);
      const uint32_t cp = nextCodepoint(p);
      const size_t after = reinterpret_cast<const uint8_t*>(p) - w;

      if (mark::endsLine(cp)) {
        lineEnd = inSpaces ? spacesFrom : pos;
        nextStart = (cp == '\r' && w[after] == '\n') ? after + 1 : after;
        newline = true;
        paragraphEnd = cp == '\n' || cp == '\r';
        hitTextEnd = false;
        break;
      }
      if (mark::isInvisible(cp)) {
        // A style mark: no width. After spaces it belongs to the next word
        // ("a [b]bold": a break here keeps [b] with "bold").
        if (inSpaces && pos > lineStart) haveBreak = true, breakEnd = spacesFrom, breakNext = pos;
        inSpaces = false;
        pos = after;
        continue;
      }
      if (isSpace(cp)) {
        // Spaces never push a line over: they hang off its end.
        if (!inSpaces) spacesFrom = pos;
        inSpaces = true;
        x += advanceOf(glyphs, cp);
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

      const int advance = advanceOf(glyphs, cp);
      if (x + advance > width_ && pos > lineStart) {
        if (haveBreak && breakNext > lineStart) {  // end at the last break
          lineEnd = breakEnd, nextStart = breakNext;
        } else {
          lineEnd = nextStart = pos;  // one long word: split it here
        }
        hitTextEnd = false;
        break;
      }
      x += advance;
      previous = cp;
      pos = after;
    }
    if (hitTextEnd) lineEnd = inSpaces ? spacesFrom : length;

    page.lines[page.lineCount++] = {start + static_cast<uint32_t>(lineStart), start + static_cast<uint32_t>(lineEnd),
                                    static_cast<int16_t>(indent), static_cast<int16_t>(y)};
    y += step + (paragraphEnd ? gap_ : 0);
    // Wrapped lines drop the spaces they broke at; after a newline,
    // leading spaces (indentation) are kept.
    if (!newline) {
      while (nextStart < length && isSpace(w[nextStart])) ++nextStart;
    }
    lineStart = nextStart;
  }
  page.next = start + static_cast<uint32_t>(lineStart);
  return true;
}

}  // namespace tome
