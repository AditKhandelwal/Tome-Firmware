#include "BmpFormat.h"

namespace tome {

namespace {

// BMP numbers are little-endian: the lowest byte first.
uint32_t u32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24; }
uint16_t u16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | p[1] << 8); }

constexpr int kMaxWidth = 480;
constexpr int kMaxHeight = 800;

// Brightness of a palette entry (stored blue, green, red, unused).
int brightness(const uint8_t* entry) { return entry[0] + entry[1] + entry[2]; }

}  // namespace

uint32_t BmpInfo::rowOffset(int y) const {
  const int stored = bottomUp ? height - 1 - y : y;
  return dataOffset + static_cast<uint32_t>(stored) * static_cast<uint32_t>(storedRowBytes);
}

BmpError parseBmpHeader(const uint8_t* data, size_t len, BmpInfo& out) {
  if (len < 14 + 40 || data[0] != 'B' || data[1] != 'M') return BmpError::NotBmp;
  const uint32_t infoSize = u32(data + 14);
  if (infoSize < 40) return BmpError::NotBmp;  // the old 12-byte OS/2 header: not supported
  if (u16(data + 28) != 1) return BmpError::NotOneBit;
  if (u32(data + 30) != 0) return BmpError::Compressed;

  const int32_t width = static_cast<int32_t>(u32(data + 18));
  const int32_t height = static_cast<int32_t>(u32(data + 22));  // negative = stored top-down
  const int32_t rows = height < 0 ? -height : height;
  if (width <= 0 || width > kMaxWidth || rows == 0 || rows > kMaxHeight) return BmpError::BadSize;

  // The palette follows the info header: entry 0, then entry 1, 4 bytes each.
  const size_t palette = 14 + infoSize;
  if (len < palette + 8) return BmpError::NotBmp;

  out.width = width;
  out.height = rows;
  out.bottomUp = height > 0;
  out.dataOffset = u32(data + 10);
  out.storedRowBytes = ((width + 31) / 32) * 4;
  out.inkIsOne = brightness(data + palette + 4) < brightness(data + palette);
  return BmpError::Ok;
}

void convertBmpRow(const BmpInfo& info, const uint8_t* stored, uint8_t* out) {
  const int bytes = info.bitmapRowBytes();
  for (int i = 0; i < bytes; ++i) out[i] = info.inkIsOne ? stored[i] : static_cast<uint8_t>(~stored[i]);
  // Clear the bits past the right edge, so they never draw as ink.
  const int extra = bytes * 8 - info.width;
  if (extra > 0) out[bytes - 1] &= static_cast<uint8_t>(0xFF << extra);
}

const char* bmpErrorText(BmpError error) {
  switch (error) {
    case BmpError::Ok:         return "OK";
    case BmpError::NotBmp:     return "Not a BMP file";
    case BmpError::NotOneBit:  return "Not black and white";
    case BmpError::Compressed: return "Compressed BMP";
    case BmpError::BadSize:    return "Too big for the screen";
  }
  return "Can't be read";
}

}  // namespace tome
