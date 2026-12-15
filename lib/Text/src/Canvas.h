// Canvas: draws pixels and text into a 1-bit framebuffer.
//
// The framebuffer is just bytes: 1 bit per pixel, 8 pixels per byte, rows
// left to right from the highest bit (0x80). A 0 bit is black and a 1 bit is
// white, matching what FreeInk sends to the panel.
//
// The X4 Pro panel is physically 800 x 480 (landscape). Tome is held in
// portrait, so callers draw in *logical* coordinates (480 x 800, origin at the
// top-left as you hold it) and the Canvas maps them onto the physical panel.
//
// Plain C++ only: no Arduino or FreeInk includes, so this builds and tests on
// the computer too.

#pragma once

#include <cstdint>

#include "Bitmap.h"
#include "Font.h"
#include "GlyphCache.h"

namespace tome {

class Canvas {
 public:
  // How the logical picture sits on the physical panel.
  enum class Rotation {
    Landscape,        // no rotation: logical = physical
    Portrait,         // logical picture turned 90 degrees one way
    PortraitFlipped,  // ...or the other way (which one is upright is checked on the device)
  };

  // buffer must hold physicalWidth * physicalHeight / 8 bytes, and
  // physicalWidth must be a multiple of 8. The Canvas doesn't own the buffer.
  Canvas(uint8_t* buffer, int physicalWidth, int physicalHeight, Rotation rotation);

  // Size in logical coordinates (480 x 800 in portrait).
  int width() const { return width_; }
  int height() const { return height_; }

  // Fill the whole screen white (or black).
  void clear(bool black = false);

  // Set one pixel. Positions outside the screen are ignored, so text that runs
  // off the edge is cut off instead of writing past the end of the buffer.
  void setPixel(int x, int y, bool black);
  bool isBlack(int x, int y) const;  // false outside the screen

  // Draw text with its baseline at y, starting at x. Characters the font
  // doesn't have are drawn as '?'. Returns the x where the next character
  // would go.
  int drawText(const Font& font, int x, int baselineY, const char* text);

  // Width in pixels that drawText would use for this text.
  static int textWidth(const Font& font, const char* text);

  // The same for UTF-8 text in a font from the card (any language the font
  // covers), through the glyph cache. Characters the font doesn't have are
  // drawn as '?'.
  int drawText(GlyphCache& glyphs, int x, int baselineY, const char* utf8);
  static int textWidth(GlyphCache& glyphs, const char* utf8);

  // Draw a 1-bit picture with its top-left corner at (x, y). Only its ink
  // pixels are drawn (the rest leaves what is already there); parts off the
  // screen are cut off.
  void drawBitmap(const Bitmap& bitmap, int x, int y);

  // Fill a w x h rectangle with its top-left corner at (x, y). Parts off the
  // screen are cut off; a zero or negative size draws nothing.
  void fillRect(int x, int y, int w, int h, bool black = true);

  // A rectangle's outline, `thickness` pixels wide, drawn inside its w x h.
  void drawRect(int x, int y, int w, int h, int thickness = 1);

  // The same outline, dashed: `dash` pixels drawn, `dash` pixels left white,
  // repeating along each side from its top or left end, so every corner is
  // drawn. Used for "coming later" tiles.
  void drawDashedRect(int x, int y, int w, int h, int thickness = 1, int dash = 8);

  // Swap black and white inside a w x h rectangle (cut off at the screen's
  // edges). Draw a button normally, then invert it, to get white-on-black.
  void invertRect(int x, int y, int w, int h);

 private:
  void drawGlyph(const Font& font, const Glyph& glyph, int penX, int baselineY);
  // Draws a 1-bit picture (Font.h packing) of w x h with its top-left at (left, top).
  void drawPackedBits(const uint8_t* bits, int w, int h, int left, int top);

  // Logical (x, y) -> index of the byte and the bit within it.
  bool locate(int x, int y, int& byteIndex, uint8_t& mask) const;

  uint8_t* buffer_;
  int physicalWidth_;
  int physicalHeight_;
  Rotation rotation_;
  int width_;
  int height_;
};

}  // namespace tome
