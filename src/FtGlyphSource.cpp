#include "FtGlyphSource.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include <cstring>

namespace tome {

bool FtGlyphSource::open(const char* path, int sizePx, int weight, int cutPercent) {
  close();
  if (blocks_ == nullptr) {
    blocks_ = static_cast<Block*>(heap_caps_malloc(kBlocks * sizeof(Block), MALLOC_CAP_SPIRAM));
    if (blocks_ == nullptr) {
      Serial.println("ERR font: no PSRAM for the read cache");
      return false;
    }
  }
  for (int i = 0; i < kBlocks; ++i) blocks_[i].index = UINT32_MAX;
  useClock_ = 0;
  stats_ = ReadStats{};

  file_ = SDCardManager::getInstance().open(path);
  if (!file_) {
    Serial.printf("ERR font: can't open %s\n", path);
    return false;
  }
  fileSize_ = static_cast<uint32_t>(file_.fileSize());
  if (!font_.initStream(readFont, this, fileSize_, static_cast<uint16_t>(sizePx), weight)) {
    Serial.printf("ERR font: FreeType can't open %s (stage %d, error %d)\n", path,
                  static_cast<int>(font_.lastInitFailure()), font_.lastInitError());
    file_.close();
    return false;
  }
  freeink::font::FtFont::RenderOptions options;
  options.monochrome = false;  // grey, cut to 1-bit by us (see the header)
  font_.setRenderOptions(options);

  size26_ = static_cast<uint32_t>(sizePx) << 6;
  threshold_ = static_cast<uint8_t>(cutPercent * 255 / 100);
  freeink::font::FtFont::LineMetrics lm{};
  font_.lineMetrics26_6(size26_, lm);
  ascender_ = static_cast<int>((lm.ascender26_6 + 32) >> 6);
  lineHeight_ = static_cast<int>((lm.height26_6 + 32) >> 6);
  // Room for 1.5x the font size each way: letters and kanji are about 1x.
  // A rare bigger glyph is counted as "too big" in the cache's stats.
  maxGlyph_ = sizePx * 3 / 2 + 4;
  open_ = true;
  return true;
}

void FtGlyphSource::close() {
  if (!open_) return;
  font_.deinit();
  file_.close();
  open_ = false;
}

GlyphSource::Result FtGlyphSource::render(uint32_t codepoint, GlyphMetrics& m, uint8_t* bits, size_t capacity) {
  if (!open_) return Result::Missing;
  const freeink::font::GlyphBitmap* g = font_.rasterize26_6(codepoint, size26_);
  if (g == nullptr) return Result::Missing;
  m.width = static_cast<int16_t>(g->width);
  m.height = static_cast<int16_t>(g->height);
  m.left = g->xoff;
  m.top = static_cast<int16_t>(-g->yoff);  // FreeInk: offset down from the baseline
  m.advance = g->advance;
  const size_t need = glyphBytes(g->width, g->height);
  if (need > capacity) return Result::TooBig;

  // Grey -> 1-bit: ink wherever the grey reaches the cut.
  std::memset(bits, 0, need);
  const int rowBytes = (g->width + 7) / 8;
  for (int r = 0; r < g->height; ++r) {
    const uint8_t* grey = g->pixels + r * g->width;
    uint8_t* out = bits + r * rowBytes;
    for (int c = 0; c < g->width; ++c) {
      if (grey[c] >= threshold_) out[c / 8] |= 0x80 >> (c % 8);
    }
  }
  return Result::Ok;
}

const FtGlyphSource::Block* FtGlyphSource::blockFor(uint32_t index) {
  // Already read? Otherwise use an empty block or the least recently used one.
  Block* victim = &blocks_[0];
  for (int i = 0; i < kBlocks; ++i) {
    Block& b = blocks_[i];
    if (b.index == index) {
      b.lastUse = ++useClock_;
      return &b;
    }
    if (b.index == UINT32_MAX || b.lastUse < victim->lastUse) victim = &b;
    if (victim->index == UINT32_MAX) break;
  }
  const uint32_t start = micros();
  victim->index = UINT32_MAX;
  victim->length = 0;
  if (file_.seekSet(index * kBlockSize)) {
    const int n = file_.read(victim->data, kBlockSize);
    if (n > 0) {
      victim->index = index;
      victim->length = static_cast<uint32_t>(n);
    }
  }
  ++stats_.cardReads;
  stats_.bytes += victim->length;
  stats_.micros += micros() - start;
  victim->lastUse = ++useClock_;
  return victim->index == index ? victim : nullptr;
}

unsigned long FtGlyphSource::readFont(void* self, unsigned long offset, unsigned char* buffer, unsigned long count) {
  auto& s = *static_cast<FtGlyphSource*>(self);
  ++s.stats_.requests;
  unsigned long done = 0;
  while (done < count) {
    const Block* b = s.blockFor((offset + done) / kBlockSize);
    if (b == nullptr) break;
    const uint32_t at = (offset + done) % kBlockSize;
    if (at >= b->length) break;  // past the end of the file
    uint32_t n = b->length - at;
    if (n > count - done) n = count - done;
    memcpy(buffer + done, b->data + at, n);
    done += n;
  }
  return done;
}

}  // namespace tome
