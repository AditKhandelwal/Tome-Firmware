// HtmlToText: turns one chapter's (X)HTML into Tome's "marked text", the
// form the page layout reads for every book.
//
// Marked text is plain UTF-8 plus a few one-byte marks (ASCII control
// characters, which never appear in book text):
//
//   '\n'  end of a paragraph
//   0x0B  line break inside a paragraph (<br>)
//   0x01 / 0x02  bold on / off
//   0x03 / 0x04  italic on / off
//   0x05  at a paragraph's start: this paragraph is a heading
//   0x07  alone on a line: a scene break (<hr>)
//
// Rule: styles never cross a paragraph end. Every paragraph closes what it
// opened and the next one re-opens it, so the layout can start at any
// paragraph without looking back.
//
// Why a converted text and not pages: a reading position is then (chapter,
// byte in this text), which doesn't depend on the font, size or margins.
// Change the text size and the place is kept; the pages are laid out again.
//
// What becomes what:
//   p div h1-h6 li blockquote tr pre ...  paragraphs (h1-h6 marked heading)
//   b strong / i em cite                   bold / italic
//   br / hr                                line break / scene break
//   li                                     "- " or "1. " in front
//   pre                                    spaces and line breaks kept
//   head style script title svg, rt rp (ruby readings), [hidden]: dropped
//   img                                    nothing yet (pictures: later)
// Whitespace runs become one space; empty <p> spacers become one empty line
// (never two in a row). &nbsp; and soft hyphens are kept for the layout.
// No CSS (yet): styling comes from tags only.
//
// Every element's id="..." is recorded with its byte position (anchors), so
// a contents entry like "ch3.xhtml#part2" can jump to the right spot.
//
// Plain C++ only.

#pragma once

#include <cstddef>
#include <cstdint>

#include "Arena.h"
#include "TextMarks.h"  // the marks (lib/Reader: the layout reads them)

namespace tome {


struct HtmlAnchor {
  const char* id;
  uint32_t offset;  // byte in the converted text
};

struct ConvertedText {
  uint32_t length = 0;      // bytes written (out[length] is 0)
  bool truncated = false;   // `out` was too small: the text was cut
  HtmlAnchor* anchors = nullptr;
  int anchorCount = 0;
  bool anchorsDropped = false;  // more ids than kMaxAnchors, or no room
};

constexpr int kMaxAnchors = 1024;

// Converts `html` into `out` (outSize bytes, including the final 0). Anchor
// ids go into `anchorArena` (may be null: no anchors kept). The converted
// text is usually smaller than the HTML; give it html length + a little.
ConvertedText htmlToText(const char* html, size_t length, char* out, size_t outSize, Arena* anchorArena);

// The room to give htmlToText for an HTML file of `length` bytes: list
// numbers ("12. " for "<li>") can make a little more text than there was HTML.
inline size_t convertedRoom(size_t length) { return length + length / 4 + 64; }

}  // namespace tome
