// GlyphSource: something that can draw any character of one font, at one
// size, as a 1-bit picture.
//
// On the device this is FreeType reading a .ttf from the card
// (src/FtGlyphSource). In computer tests it's a fake that draws boxes. The
// glyph cache (GlyphCache.h) sits in front of it, so each character is drawn
// by the source once and then reused.
//
// Plain C++ only: no Arduino or FreeInk includes, so this builds and tests on
// the computer too.

#pragma once

#include <cstddef>
#include <cstdint>

namespace tome {

// One character's size and placement, in pixels. Same meaning as Glyph in
// Font.h (see the drawing there): `top` is from the baseline up to the
// picture's top edge, positive above the baseline.
struct GlyphMetrics {
  int16_t width = 0;
  int16_t height = 0;
  int16_t left = 0;     // pen x -> picture's left edge
  int16_t top = 0;      // baseline -> picture's top edge (positive = above)
  int16_t advance = 0;  // pen moves this far right after the character
};

// Bytes in a 1-bit picture: each row starts on a new byte.
constexpr size_t glyphBytes(int width, int height) {
  return static_cast<size_t>((width + 7) / 8) * static_cast<size_t>(height);
}

class GlyphSource {
 public:
  enum class Result {
    Ok,       // metrics and picture filled in
    Missing,  // the font has no such character
    TooBig,   // metrics filled in, but the picture needs more than `capacity`
  };

  virtual ~GlyphSource() = default;

  // Line spacing for this font and size, in pixels.
  virtual int ascender() const = 0;   // baseline -> top of the tallest letters
  virtual int lineHeight() const = 0; // baseline to baseline

  // The biggest picture the cache should make room for. A rare bigger one
  // still gets its metrics (TooBig), so the text after it lines up.
  virtual int maxGlyphWidth() const = 0;
  virtual int maxGlyphHeight() const = 0;

  // Draw `codepoint` into `bits` (capacity bytes): rows start on a new byte,
  // bits go left to right from 0x80, 1 = ink (the same packing as Font.h).
  virtual Result render(uint32_t codepoint, GlyphMetrics& metrics, uint8_t* bits, size_t capacity) = 0;
};

}  // namespace tome
