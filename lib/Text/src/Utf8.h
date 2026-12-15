// UTF-8 decoding: turns the bytes of a string into Unicode code points.
//
// Book text is UTF-8: ASCII letters are one byte, accented letters two bytes,
// curly quotes and Japanese three, emoji four. The first byte says how many
// follow (110xxxxx = 1 more, 1110xxxx = 2, 11110xxx = 3), and every following
// byte looks like 10xxxxxx; the x bits joined together are the code point.
//
// Plain C++ only: no Arduino or FreeInk includes, so this builds and tests on
// the computer too.

#pragma once

#include <cstdint>

namespace tome {

constexpr uint32_t kReplacementChar = 0xFFFD;  // shown for broken bytes

// Reads one code point at p and moves p past it. Returns 0 at the end of the
// string (and leaves p there). Broken bytes (a stray follow-on byte, a cut-off
// sequence, an overlong or out-of-range value) give kReplacementChar and skip
// only the bad byte, so the text after them still decodes.
uint32_t nextCodepoint(const char*& p);

}  // namespace tome
