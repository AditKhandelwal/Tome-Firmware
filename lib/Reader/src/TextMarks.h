// TextMarks: the one-byte marks inside Tome's "marked text" (see
// lib/Epub/HtmlToText.h, which writes them from EPUB chapters). They are
// ASCII control characters, which never appear in book text, so a .txt book
// is marked text with no marks.
//
// The layout steps over them (no width, never drawn); '\n' and the line
// break end a line.
//
// Plain C++ only.

#pragma once

#include <cstdint>

namespace tome {
namespace mark {

constexpr char kBoldOn = 0x01;
constexpr char kBoldOff = 0x02;
constexpr char kItalicOn = 0x03;
constexpr char kItalicOff = 0x04;
constexpr char kHeading = 0x05;     // at a paragraph's start: a heading
constexpr char kSceneBreak = 0x07;  // alone on a line: a scene break
constexpr char kLineBreak = 0x0B;   // a line break inside a paragraph

// Ends a line: '\n', '\r' (old Mac files) or the line break mark.
inline bool endsLine(uint32_t c) { return c == '\n' || c == '\r' || c == static_cast<uint32_t>(kLineBreak); }

// Takes no room and isn't drawn: the marks, other control characters, and
// the soft hyphen (U+00AD, a hint where a word may be hyphenated: used once
// hyphenation comes).
inline bool isInvisible(uint32_t c) { return (c < 0x20 && c != '\t' && !endsLine(c)) || c == 0xAD; }

}  // namespace mark
}  // namespace tome
