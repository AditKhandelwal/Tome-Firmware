// BitmapGlyphSource: serves one of Tome's built-in bitmap fonts (Font.h,
// made by tools/fontconvert.py) through the GlyphSource interface.
//
// Used for the reader's fallback when the card has no font (Latin letters
// only: the built-in fonts are ASCII), and in computer tests, so screen
// previews show real-looking text without FreeType.
//
// Plain C++ only.

#pragma once

#include "Font.h"
#include "GlyphSource.h"

namespace tome {

class BitmapGlyphSource : public GlyphSource {
 public:
  explicit BitmapGlyphSource(const Font& font);

  int ascender() const override { return font_.ascender; }
  int lineHeight() const override { return font_.lineHeight; }
  int maxGlyphWidth() const override { return maxWidth_; }
  int maxGlyphHeight() const override { return maxHeight_; }
  Result render(uint32_t codepoint, GlyphMetrics& metrics, uint8_t* bits, size_t capacity) override;

 private:
  const Font& font_;
  int maxWidth_ = 1;
  int maxHeight_ = 1;
};

}  // namespace tome
