#include "Canvas.h"

#include <cstring>

#include "Utf8.h"

namespace tome {

namespace {

const Glyph* findOrFallback(const Font& font, char c) {
  const Glyph* glyph = font.find(c);
  return glyph ? glyph : font.find('?');
}

const GlyphCache::Entry* findOrFallback(GlyphCache& glyphs, uint32_t codepoint) {
  const GlyphCache::Entry* entry = glyphs.find(codepoint);
  return entry ? entry : glyphs.find('?');
}

// Control characters (the reader's style marks, see lib/Reader TextMarks.h)
// and soft hyphens are never drawn: without this they'd show as '?'.
bool isInvisible(uint32_t codepoint) { return (codepoint < 0x20 && codepoint != '\t') || codepoint == 0xAD; }

}  // namespace

Canvas::Canvas(uint8_t* buffer, int physicalWidth, int physicalHeight, Rotation rotation)
    : buffer_(buffer),
      physicalWidth_(physicalWidth),
      physicalHeight_(physicalHeight),
      rotation_(rotation) {
  // Turning the picture 90 degrees swaps width and height.
  if (rotation == Rotation::Landscape) {
    width_ = physicalWidth;
    height_ = physicalHeight;
  } else {
    width_ = physicalHeight;
    height_ = physicalWidth;
  }
}

void Canvas::clear(bool black) {
  // White is all 1 bits (0xFF), black is all 0 bits.
  std::memset(buffer_, black ? 0x00 : 0xFF, physicalWidth_ * physicalHeight_ / 8);
}

bool Canvas::locate(int x, int y, int& byteIndex, uint8_t& mask) const {
  if (x < 0 || y < 0 || x >= width_ || y >= height_) return false;

  // Map logical (x, y) to physical (px, py).
  int px = x;
  int py = y;
  switch (rotation_) {
    case Rotation::Landscape:
      break;
    case Rotation::Portrait:
      // Logical top edge runs down the physical right edge.
      px = physicalWidth_ - 1 - y;
      py = x;
      break;
    case Rotation::PortraitFlipped:
      // Logical top edge runs up the physical left edge.
      px = y;
      py = physicalHeight_ - 1 - x;
      break;
  }

  const int bytesPerRow = physicalWidth_ / 8;
  byteIndex = py * bytesPerRow + px / 8;
  mask = static_cast<uint8_t>(0x80 >> (px % 8));
  return true;
}

void Canvas::setPixel(int x, int y, bool black) {
  int byteIndex;
  uint8_t mask;
  if (!locate(x, y, byteIndex, mask)) return;

  if (black) {
    buffer_[byteIndex] &= static_cast<uint8_t>(~mask);  // clear the bit -> black
  } else {
    buffer_[byteIndex] |= mask;  // set the bit -> white
  }
}

void Canvas::fillRect(int x, int y, int w, int h, bool black) {
  // Cut the rectangle to the screen first, so the loops only visit real pixels.
  int x0 = x < 0 ? 0 : x;
  int y0 = y < 0 ? 0 : y;
  int x1 = x + w > width_ ? width_ : x + w;  // one past the right edge
  int y1 = y + h > height_ ? height_ : y + h;
  for (int py = y0; py < y1; ++py) {
    for (int px = x0; px < x1; ++px) setPixel(px, py, black);
  }
}

void Canvas::drawRect(int x, int y, int w, int h, int thickness) {
  if (w <= 0 || h <= 0 || thickness <= 0) return;
  if (thickness * 2 >= w || thickness * 2 >= h) {  // too thick to have a hole: solid
    fillRect(x, y, w, h);
    return;
  }
  fillRect(x, y, w, thickness);                               // top
  fillRect(x, y + h - thickness, w, thickness);               // bottom
  fillRect(x, y + thickness, thickness, h - 2 * thickness);   // left
  fillRect(x + w - thickness, y + thickness, thickness, h - 2 * thickness);  // right
}

void Canvas::drawDashedRect(int x, int y, int w, int h, int thickness, int dash) {
  if (w <= 0 || h <= 0 || thickness <= 0 || dash <= 0) return;
  // Along the top and bottom: a dash every 2 * dash pixels, the last one cut
  // short at the corner.
  for (int i = 0; i < w; i += 2 * dash) {
    const int len = (w - i < dash) ? w - i : dash;
    fillRect(x + i, y, len, thickness);
    fillRect(x + i, y + h - thickness, len, thickness);
  }
  // Down the left and right sides, the same way.
  for (int i = 0; i < h; i += 2 * dash) {
    const int len = (h - i < dash) ? h - i : dash;
    fillRect(x, y + i, thickness, len);
    fillRect(x + w - thickness, y + i, thickness, len);
  }
}

void Canvas::invertRect(int x, int y, int w, int h) {
  // Pixel by pixel: simple, and a button is only a few thousand pixels.
  for (int py = y; py < y + h; ++py) {
    for (int px = x; px < x + w; ++px) setPixel(px, py, !isBlack(px, py));
  }
}

bool Canvas::isBlack(int x, int y) const {
  int byteIndex;
  uint8_t mask;
  if (!locate(x, y, byteIndex, mask)) return false;
  return (buffer_[byteIndex] & mask) == 0;
}

void Canvas::drawGlyph(const Font& font, const Glyph& glyph, int penX, int baselineY) {
  // Top-left corner of the glyph's image on the canvas.
  drawPackedBits(font.bitmap + glyph.offset, glyph.width, glyph.height, penX + glyph.left, baselineY - glyph.top);
}

void Canvas::drawPackedBits(const uint8_t* bits, int w, int h, int left, int top) {
  const int bytesPerRow = (w + 7) / 8;
  for (int row = 0; row < h; ++row) {
    for (int col = 0; col < w; ++col) {
      const uint8_t byte = bits[row * bytesPerRow + col / 8];
      const bool ink = byte & (0x80 >> (col % 8));
      // Only draw ink. Paper pixels are left alone, so letters can overlap
      // slightly (as some italic or kerned pairs do) without erasing each other.
      if (ink) setPixel(left + col, top + row, true);
    }
  }
}

int Canvas::drawText(GlyphCache& glyphs, int x, int baselineY, const char* utf8) {
  int penX = x;
  const char* p = utf8;
  while (uint32_t codepoint = nextCodepoint(p)) {
    if (isInvisible(codepoint)) continue;
    if (codepoint == '\t') codepoint = ' ';
    const GlyphCache::Entry* entry = findOrFallback(glyphs, codepoint);
    if (entry == nullptr) continue;  // font has no '?' either
    const GlyphMetrics& m = entry->metrics;
    if (entry->bits != nullptr) drawPackedBits(entry->bits, m.width, m.height, penX + m.left, baselineY - m.top);
    penX += m.advance;
  }
  return penX;
}

int Canvas::textWidth(GlyphCache& glyphs, const char* utf8) {
  int width = 0;
  const char* p = utf8;
  while (uint32_t codepoint = nextCodepoint(p)) {
    if (isInvisible(codepoint)) continue;
    if (codepoint == '\t') codepoint = ' ';
    const GlyphCache::Entry* entry = findOrFallback(glyphs, codepoint);
    if (entry != nullptr) width += entry->metrics.advance;
  }
  return width;
}

int Canvas::drawText(const Font& font, int x, int baselineY, const char* text) {
  int penX = x;
  for (const char* p = text; *p != '\0'; ++p) {
    const Glyph* glyph = findOrFallback(font, *p);
    if (glyph == nullptr) continue;  // font has no '?' either
    drawGlyph(font, *glyph, penX, baselineY);
    penX += glyph->advance;
  }
  return penX;
}

void Canvas::drawBitmap(const Bitmap& bitmap, int x, int y) {
  const int rowBytes = (bitmap.width + 7) / 8;
  for (int row = 0; row < bitmap.height; ++row) {
    const uint8_t* line = bitmap.bits + row * rowBytes;
    for (int col = 0; col < bitmap.width; ++col) {
      if (line[col / 8] & (0x80 >> (col % 8))) setPixel(x + col, y + row, true);
    }
  }
}

int Canvas::textWidth(const Font& font, const char* text) {
  int width = 0;
  for (const char* p = text; *p != '\0'; ++p) {
    const Glyph* glyph = findOrFallback(font, *p);
    if (glyph != nullptr) width += glyph->advance;
  }
  return width;
}

}  // namespace tome
