// FtGlyphSource: draws characters of a .ttf/.otf font on the SD card with
// FreeType (FreeInk's FtFont), as 1-bit pictures for the glyph cache.
//
// - The font file is never loaded whole (fonts can be 13 MB+). FreeType reads
//   it in tiny pieces (~28 bytes each, measured), so a 128 KB read cache in
//   PSRAM fetches the file in 4 KB blocks and serves FreeType from those:
//   15,069 FreeType reads became 69 card reads on a Literata page.
// - FreeType draws each character in grey (anti-aliased); Tome then turns it
//   black wherever the grey is at least `cut` percent. A lower cut keeps thin
//   strokes (Japanese Mincho fonts need it); 50% is the usual middle.
//
// Device only (uses FreeInk and the SD card).

#pragma once

#include <FtFont.h>
#include <SDCardManager.h>

#include <cstdint>

#include "GlyphSource.h"

namespace tome {

class FtGlyphSource : public GlyphSource {
 public:
  FtGlyphSource() = default;
  ~FtGlyphSource() override { close(); }
  FtGlyphSource(const FtGlyphSource&) = delete;
  FtGlyphSource& operator=(const FtGlyphSource&) = delete;

  // Opens the font at `path` on the (mounted) card. sizePx = font size in
  // pixels; weight 100-900 (only variable fonts change; 400 = regular);
  // cutPercent 1-99. Returns false and logs the reason if it can't.
  bool open(const char* path, int sizePx, int weight, int cutPercent);
  void close();
  bool isOpen() const { return open_; }

  int ascender() const override { return ascender_; }
  int lineHeight() const override { return lineHeight_; }
  int maxGlyphWidth() const override { return maxGlyph_; }
  int maxGlyphHeight() const override { return maxGlyph_; }
  Result render(uint32_t codepoint, GlyphMetrics& metrics, uint8_t* bits, size_t capacity) override;

  // Card counters since open(), for test logs.
  struct ReadStats {
    uint32_t requests = 0;   // FreeType's reads
    uint32_t cardReads = 0;  // 4 KB block reads from the card
    uint32_t bytes = 0;      // bytes read from the card
    uint32_t micros = 0;     // time spent reading the card
  };
  const ReadStats& readStats() const { return stats_; }
  uint32_t fileSize() const { return fileSize_; }

 private:
  static constexpr uint32_t kBlockSize = 4096;
  static constexpr int kBlocks = 32;  // 128 KB
  struct Block {
    uint32_t index;    // which 4 KB of the file (UINT32_MAX = empty)
    uint32_t lastUse;  // for "least recently used"
    uint32_t length;   // bytes held (less than 4 KB only at the end of the file)
    uint8_t data[kBlockSize];
  };

  // FreeType calls this (through initStream) to read the font file.
  static unsigned long readFont(void* self, unsigned long offset, unsigned char* buffer, unsigned long count);
  const Block* blockFor(uint32_t index);

  freeink::font::FtFont font_;
  FsFile file_;
  Block* blocks_ = nullptr;  // allocated in PSRAM on the first open, then kept
  uint32_t useClock_ = 0;
  uint32_t fileSize_ = 0;
  ReadStats stats_;
  bool open_ = false;

  uint32_t size26_ = 0;  // font size in FreeType's 1/64 pixel units
  uint8_t threshold_ = 128;
  int ascender_ = 0;
  int lineHeight_ = 0;
  int maxGlyph_ = 0;
};

}  // namespace tome
