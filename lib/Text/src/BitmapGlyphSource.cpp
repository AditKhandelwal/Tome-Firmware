#include "BitmapGlyphSource.h"

#include <cstring>

namespace tome {

BitmapGlyphSource::BitmapGlyphSource(const Font& font) : font_(font) {
  for (int c = font.firstChar; c <= font.lastChar; ++c) {
    const Glyph& g = font.glyphs[c - font.firstChar];
    if (g.width > maxWidth_) maxWidth_ = g.width;
    if (g.height > maxHeight_) maxHeight_ = g.height;
  }
}

GlyphSource::Result BitmapGlyphSource::render(uint32_t codepoint, GlyphMetrics& m, uint8_t* bits, size_t capacity) {
  if (codepoint > 0x7F) return Result::Missing;  // the built-in fonts are ASCII
  const Glyph* g = font_.find(static_cast<char>(codepoint));
  if (g == nullptr) return Result::Missing;
  m.width = g->width;
  m.height = g->height;
  m.left = g->left;
  m.top = g->top;
  m.advance = g->advance;
  const size_t need = glyphBytes(g->width, g->height);
  if (need > capacity) return Result::TooBig;
  std::memcpy(bits, font_.bitmap + g->offset, need);  // same packing: a straight copy
  return Result::Ok;
}

}  // namespace tome
