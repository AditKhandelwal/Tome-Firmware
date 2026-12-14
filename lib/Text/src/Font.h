// Font data format for Tome's bitmap fonts.
//
// Fonts are converted on the computer by tools/fontconvert.py, which renders
// every character of a .ttf into a small 1-bit image and writes a header in
// lib/Text/src/fonts/. The device never reads a .ttf file.
//
// Plain C++ only: no Arduino or FreeInk includes, so this builds and tests on
// the computer too.

#pragma once

#include <cstdint>

namespace tome {

// One character's image and placement.
//
//          left
//         |<->|
//    pen  .   +-------+  ^
//         .   | image |  | top  (distance from baseline up to image top)
//  base --.---+-------+--v------------  <- baseline
//         .   |  (g)  |   letters like g, p, y hang below the baseline
//         .   +-------+
//         |<-- advance -->|  next pen position
struct Glyph {
  uint8_t width;    // image width in pixels
  uint8_t height;   // image height in pixels
  int8_t left;      // pen x -> image left edge
  int8_t top;       // baseline -> image top edge (positive = above baseline)
  uint8_t advance;  // pen moves this far right after drawing
  uint16_t offset;  // index of this image's first byte in Font::bitmap
};

// A whole font at one size.
//
// Bitmap layout: images are stored one after another. Within an image, each
// row starts on a new byte; bits go left to right from the highest bit
// (0x80) down. A 1 bit means ink. Bytes per row = (width + 7) / 8.
struct Font {
  const Glyph* glyphs;    // one per character, firstChar..lastChar
  const uint8_t* bitmap;  // all images, packed as described above
  uint8_t firstChar;      // first character code covered (32 = space)
  uint8_t lastChar;       // last character code covered (126 = '~')
  uint8_t ascender;       // baseline -> top of the tallest letters
  uint8_t lineHeight;     // baseline-to-baseline distance between lines

  // Returns the glyph for c, or nullptr if this font doesn't have it.
  const Glyph* find(char c) const {
    const auto code = static_cast<uint8_t>(c);
    if (code < firstChar || code > lastChar) return nullptr;
    return &glyphs[code - firstChar];
  }
};

}  // namespace tome
