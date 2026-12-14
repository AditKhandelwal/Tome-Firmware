// Bitmap: a 1-bit picture made on the computer by tools/imageconvert.py.
//
// Same packing as font glyphs: rows top to bottom, each row padded to whole
// bytes, pixels left to right from the highest bit (0x80), and 1 means ink.

#pragma once

#include <cstdint>

namespace tome {

struct Bitmap {
  int width;
  int height;
  const uint8_t* bits;  // height * ((width + 7) / 8) bytes
};

}  // namespace tome
