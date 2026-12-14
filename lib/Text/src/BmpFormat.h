// BmpFormat: reading 1-bit BMP files, the format of Tome's pictures on the SD
// card (/tome/images, made by tools/imageconvert.py --bmp).
//
// A BMP file is a small header, a 2-colour palette, then the pixel rows. Two
// differences from Tome's Bitmap packing (Bitmap.h) are handled here:
// - rows are usually stored bottom-up (the last screen row first), and each
//   row is padded to a multiple of 4 bytes;
// - either palette entry may be black: Pillow writes 0 = black, other tools
//   0 = white. Whichever entry is darker counts as ink.
//
// The caller reads the file: first parseBmpHeader on its first bytes, then one
// stored row at a time (rowOffset), converted with convertBmpRow. So a picture
// never has to be in memory twice.
//
// Plain C++ only: builds and tests on the computer.

#pragma once

#include <cstddef>
#include <cstdint>

namespace tome {

enum class BmpError : uint8_t {
  Ok,
  NotBmp,      // doesn't start with "BM", or the header is cut short
  NotOneBit,   // a colour or greyscale BMP: convert it with imageconvert.py --bmp
  Compressed,  // 1-bit BMPs are never compressed by normal tools
  BadSize,     // width or height 0, or bigger than the screen (480 x 800)
};

struct BmpInfo {
  int width = 0;
  int height = 0;
  uint32_t dataOffset = 0;  // where the pixel rows start in the file
  int storedRowBytes = 0;   // bytes per row in the file (padded to 4)
  bool bottomUp = true;     // the usual BMP order: the file's first row is the bottom one
  bool inkIsOne = false;    // true if bit value 1 means black

  // Bytes per row in Tome's Bitmap packing (padded to 1 byte, not 4).
  int bitmapRowBytes() const { return (width + 7) / 8; }
  // Where screen row y (0 = top) starts in the file.
  uint32_t rowOffset(int y) const;
};

// The first bytes of the file this needs: the 14-byte file header, the
// largest common info header (124 bytes, BMP v5) and the 8-byte palette.
// A smaller file is fine: pass what you have.
constexpr size_t kBmpHeaderMax = 14 + 124 + 8;

BmpError parseBmpHeader(const uint8_t* data, size_t len, BmpInfo& out);

// One stored row (info.storedRowBytes bytes) -> one Bitmap row
// (info.bitmapRowBytes() bytes, 1 = ink, unused low bits of the last byte 0).
void convertBmpRow(const BmpInfo& info, const uint8_t* stored, uint8_t* out);

// "Not a 1-bit BMP" etc., for the picker.
const char* bmpErrorText(BmpError error);

}  // namespace tome
