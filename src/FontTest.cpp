#include "FontTest.h"

#include <Arduino.h>
#include <FtFont.h>
#include <SDCardManager.h>
#include <esp_heap_caps.h>

#include <cstdio>
#include <cstring>

namespace tome {

namespace {

// Sample text. Latin: written for this test, with the characters books use
// (curly quotes, dashes, an ellipsis, accents). Japanese: the opening of
// Natsume Soseki's "I Am a Cat" (1905, public domain).
const char kLatin[] =
    "\xE2\x80\x9CIt was a dark and stormy night\xE2\x80\x94or so they said,\xE2\x80\x9D Sunny muttered, "
    "glancing at the sky. The caf\xC3\xA9 across the square had closed hours ago; only its sign still "
    "flickered\xE2\x80\xA6 He didn\xE2\x80\x99t mind the rain. What he minded was the waiting: the long, "
    "slow minutes before the bell, when nothing moved and everything listened. Somewhere a door creaked. "
    "\xE2\x80\x98Not yet,\xE2\x80\x99 he told himself, and pulled his coat tighter. Five, four, three\xE2\x80\x93"
    "two\xE2\x80\x93one. The bell rang out across the empty streets, and the city, at last, began to wake.";
const char kJapanese[] =
    "\xE5\x90\xBE\xE8\xBC\xA9\xE3\x81\xAF\xE7\x8C\xAB\xE3\x81\xA7\xE3\x81\x82\xE3\x82\x8B\xE3\x80\x82"
    "\xE5\x90\x8D\xE5\x89\x8D\xE3\x81\xAF\xE3\x81\xBE\xE3\x81\xA0\xE7\x84\xA1\xE3\x81\x84\xE3\x80\x82"
    "\xE3\x81\xA9\xE3\x81\x93\xE3\x81\xA7\xE7\x94\x9F\xE3\x82\x8C\xE3\x81\x9F\xE3\x81\x8B\xE3\x81\xA8"
    "\xE3\x82\x93\xE3\x81\xA8\xE8\xA6\x8B\xE5\xBD\x93\xE3\x81\x8C\xE3\x81\xA4\xE3\x81\x8B\xE3\x81\xAC"
    "\xE3\x80\x82\xE4\xBD\x95\xE3\x81\xA7\xE3\x82\x82\xE8\x96\x84\xE6\x9A\x97\xE3\x81\x84\xE3\x81\x98"
    "\xE3\x82\x81\xE3\x81\x98\xE3\x82\x81\xE3\x81\x97\xE3\x81\x9F\xE6\x89\x80\xE3\x81\xA7\xE3\x83\x8B"
    "\xE3\x83\xA3\xE3\x83\xBC\xE3\x83\x8B\xE3\x83\xA3\xE3\x83\xBC\xE6\xB3\xA3\xE3\x81\x84\xE3\x81\xA6"
    "\xE3\x81\x84\xE3\x81\x9F\xE4\xBA\x8B\xE3\x81\xA0\xE3\x81\x91\xE3\x81\xAF\xE8\xA8\x98\xE6\x86\xB6"
    "\xE3\x81\x97\xE3\x81\xA6\xE3\x81\x84\xE3\x82\x8B\xE3\x80\x82\xE5\x90\xBE\xE8\xBC\xA9\xE3\x81\xAF"
    "\xE3\x81\x93\xE3\x81\x93\xE3\x81\xA7\xE5\xA7\x8B\xE3\x82\x81\xE3\x81\xA6\xE4\xBA\xBA\xE9\x96\x93"
    "\xE3\x81\xA8\xE3\x81\x84\xE3\x81\x86\xE3\x82\x82\xE3\x81\xAE\xE3\x82\x92\xE8\xA6\x8B\xE3\x81\x9F"
    "\xE3\x80\x82";

constexpr int kMarginX = 24;
constexpr int kTop = 40;
constexpr int kMaxCodepoints = 1200;

// A read cache between FreeType and the card. FreeType asks for tiny pieces
// (~28 bytes on average, measured); each card read costs a fixed overhead, so
// the file is read in 4 KB blocks and FreeType is served from memory. The
// least recently used block is replaced when all are full.
constexpr uint32_t kBlockSize = 4096;
constexpr int kBlocks = 32;  // 128 KB, in PSRAM
struct Block {
  uint32_t index;     // which 4 KB of the file (UINT32_MAX = empty)
  uint32_t lastUse;   // for "least recently used"
  uint32_t length;    // bytes held (less than 4 KB only at the end of the file)
  uint8_t data[kBlockSize];
};

// The font file on the card, read in pieces by FreeType. Counts what it reads.
struct Source {
  FsFile file;
  Block* blocks = nullptr;
  uint32_t useClock = 0;
  uint32_t requests = 0;    // FreeType's reads
  uint32_t cardReads = 0;   // 4 KB block reads from the card
  uint32_t bytes = 0;       // bytes read from the card
  uint32_t micros = 0;      // time spent reading the card
};

const Block* blockFor(Source& s, uint32_t index) {
  Block* victim = &s.blocks[0];
  for (int i = 0; i < kBlocks; ++i) {
    Block& b = s.blocks[i];
    if (b.index == index) {
      b.lastUse = ++s.useClock;
      return &b;
    }
    if (b.index == UINT32_MAX || b.lastUse < victim->lastUse) victim = &b;
    if (victim->index == UINT32_MAX) break;  // an empty slot: take it
  }
  const uint32_t start = micros();
  victim->index = UINT32_MAX;
  victim->length = 0;
  if (s.file.seekSet(index * kBlockSize)) {
    const int n = s.file.read(victim->data, kBlockSize);
    if (n > 0) {
      victim->index = index;
      victim->length = static_cast<uint32_t>(n);
    }
  }
  ++s.cardReads;
  s.bytes += victim->length;
  s.micros += micros() - start;
  victim->lastUse = ++s.useClock;
  return victim->index == index ? victim : nullptr;
}

unsigned long readFont(void* ctx, unsigned long offset, unsigned char* buffer, unsigned long count) {
  Source& s = *static_cast<Source*>(ctx);
  ++s.requests;
  unsigned long done = 0;
  while (done < count) {
    const Block* b = blockFor(s, (offset + done) / kBlockSize);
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

// UTF-8 -> code points. Bad bytes become U+FFFD.
int decodeUtf8(const char* text, uint32_t* out, int max) {
  int n = 0;
  const auto* p = reinterpret_cast<const uint8_t*>(text);
  while (*p && n < max) {
    uint32_t cp;
    int extra;
    if (*p < 0x80) { cp = *p; extra = 0; }
    else if ((*p & 0xE0) == 0xC0) { cp = *p & 0x1F; extra = 1; }
    else if ((*p & 0xF0) == 0xE0) { cp = *p & 0x0F; extra = 2; }
    else if ((*p & 0xF8) == 0xF0) { cp = *p & 0x07; extra = 3; }
    else { out[n++] = 0xFFFD; ++p; continue; }
    ++p;
    for (int i = 0; i < extra; ++i, ++p) {
      if ((*p & 0xC0) != 0x80) { cp = 0xFFFD; break; }
      cp = (cp << 6) | (*p & 0x3F);
    }
    out[n++] = cp;
  }
  return n;
}

struct Memory {
  uint32_t internal;
  uint32_t psram;
};
Memory freeMemory() {
  return {static_cast<uint32_t>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
          static_cast<uint32_t>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM))};
}

}  // namespace

bool runFontTest(const char* line, Canvas& canvas, SdFileSource& card) {
  char path[160] = "", mode[8] = "mono", sample[8] = "latin";
  int size = 30, weight = 400, cut = 50;
  if (sscanf(line, "FONTTEST %159s %d %7s %7s %d %d", path, &size, mode, sample, &weight, &cut) < 1 || size < 8 ||
      size > 120 || weight < 100 || weight > 900 || cut < 1 || cut > 99) {
    Serial.println("ERR want: FONTTEST /path/font.ttf SIZE mono|aa|both latin|jp [WEIGHT 100-900] [CUT% 1-99]");
    return false;
  }
  const uint8_t threshold = static_cast<uint8_t>(cut * 255 / 100);  // grey at or above this = black
  const bool both = strcmp(mode, "both") == 0;  // top half mono, bottom half aa
  const bool mono = strcmp(mode, "mono") == 0 || both;
  const bool japanese = strcmp(sample, "jp") == 0;
  if (card.mount() != FileSource::Status::Ok) {
    Serial.println("ERR FONTTEST: no SD card");
    return false;
  }

  const Memory before = freeMemory();
  static Source source;  // must outlive the face (FreeType reads through it)
  static Block* blocks =
      static_cast<Block*>(heap_caps_malloc(kBlocks * sizeof(Block), MALLOC_CAP_SPIRAM));  // once, kept
  if (blocks == nullptr) {
    Serial.println("ERR FONTTEST: no PSRAM for the read cache");
    return false;
  }
  for (int i = 0; i < kBlocks; ++i) blocks[i].index = UINT32_MAX;
  source = Source{};
  source.blocks = blocks;
  source.file = SDCardManager::getInstance().open(path);
  if (!source.file) {
    Serial.printf("ERR FONTTEST: can't open %s\n", path);
    return false;
  }
  const uint32_t fileSize = static_cast<uint32_t>(source.file.fileSize());

  freeink::font::FtFont font;
  uint32_t start = millis();
  if (!font.initStream(readFont, &source, fileSize, static_cast<uint16_t>(size), weight)) {
    Serial.printf("ERR FONTTEST: FreeType can't open it (stage %d, error %d)\n",
                  static_cast<int>(font.lastInitFailure()), font.lastInitError());
    source.file.close();
    return false;
  }
  freeink::font::FtFont::RenderOptions options;
  options.monochrome = mono;
  if (!font.setRenderOptions(options)) Serial.println("FONTTEST warning: this build lacks a module for that mode");
  const uint32_t initMs = millis() - start;
  const uint32_t initReads = source.cardReads, initBytes = source.bytes;
  const Memory afterInit = freeMemory();

  static uint32_t text[kMaxCodepoints];
  const int count = decodeUtf8(japanese ? kJapanese : kLatin, text, kMaxCodepoints);
  const uint32_t size26 = static_cast<uint32_t>(size) << 6;
  freeink::font::FtFont::LineMetrics lm{};
  font.lineMetrics26_6(size26, lm);
  const int lineHeight = static_cast<int>((lm.height26_6 + 32) >> 6);
  const int ascent = static_cast<int>((lm.ascender26_6 + 32) >> 6);

  // Draw the page twice: the first pass is a fresh face (every glyph's outline
  // read from the card), the second shows the cost once FreeType has the
  // tables it needs. FreeType itself keeps no finished bitmaps: every glyph is
  // drawn from its outline each time (our own cache would avoid that).
  uint32_t passMs[2] = {};
  uint32_t slowestUs = 0;
  int glyphs = 0, missing = 0, lines = 0;
  const int right = canvas.width() - kMarginX;
  // Draw the sample from baseline top+ascent down to `bottom` (stops there).
  auto drawSample = [&](int top, int bottom, bool firstPass) {
    glyphs = missing = lines = 0;
    int x = kMarginX;
    int baseline = top + ascent;
    // Simple greedy wrapping: at the start of each word, measure it; move it
    // to the next line if it doesn't fit. Japanese has no spaces, so there
    // each character is its own "word" and lines break anywhere.
    for (int i = 0; i < count; ++i) {
      const uint32_t cp = text[i];
      const bool wordStart = cp != ' ' && (i == 0 || text[i - 1] == ' ' || japanese);
      if (wordStart && x > kMarginX) {
        int32_t width26 = 0;
        for (int j = i; j < count && text[j] != ' ' && (j == i || !japanese); ++j) {
          freeink::font::FtFont::GlyphMetrics m;
          if (font.metrics26_6(text[j], size26, m)) width26 += m.advance26_6;
        }
        if (x + ((width26 + 32) >> 6) > right) {
          x = kMarginX;
          baseline += lineHeight;
          ++lines;
          if (baseline > bottom) break;
        }
      }
      const uint32_t g0 = micros();
      const freeink::font::GlyphBitmap* g = font.rasterize26_6(cp, size26);
      const uint32_t took = micros() - g0;
      if (took > slowestUs) slowestUs = took;
      if (g == nullptr) {
        if (missing == 0 && firstPass) {
          Serial.printf("FONTTEST first missing: U+%04lX glyph id %lu, stage %d, FreeType error %d\n",
                        static_cast<unsigned long>(cp), static_cast<unsigned long>(font.glyphId(cp)),
                        static_cast<int>(font.lastGlyphFailure()), font.lastGlyphError());
        }
        ++missing;
        continue;
      }
      ++glyphs;
      if (cp == ' ' && x == kMarginX) continue;  // no space at the start of a line
      for (int r = 0; r < g->height; ++r) {
        for (int c = 0; c < g->width; ++c) {
          if (g->pixels[r * g->width + c] >= threshold) canvas.setPixel(x + g->xoff + c, baseline + g->yoff + r, true);
        }
      }
      x += g->advance;
    }
  };
  for (int pass = 0; pass < 2; ++pass) {
    canvas.clear();
    start = millis();
    drawSample(kTop, canvas.height() - 120, pass == 0);  // keep room for the results
    passMs[pass] = millis() - start;
  }
  if (both) {
    // Side by side (well, top and bottom): the same text in each mode, with a
    // 2 px line between them. Labels are drawn with the UI font afterwards.
    canvas.clear();
    const int middle = canvas.height() / 2;
    options.monochrome = true;
    font.setRenderOptions(options);
    drawSample(kTop + 4, middle - 30, false);
    canvas.fillRect(0, middle - 2, canvas.width(), 2);
    options.monochrome = false;
    font.setRenderOptions(options);
    drawSample(middle + 16, canvas.height() - 30, false);
  }
  const Memory afterPage = freeMemory();

  // Results at the bottom of the page, in the same font (so it's a test too);
  // labels on the comparison page instead.
  char result[96];
  snprintf(result, sizeof(result), "%d px %s w%d cut %d%%: page %lu / %lu ms", size, mono ? "mono" : "aa", weight,
           cut, static_cast<unsigned long>(passMs[0]), static_cast<unsigned long>(passMs[1]));
  if (both) snprintf(result, sizeof(result), "top: mono    bottom: aa (cut at %d%%)", cut);
  int x = kMarginX;
  const int y = canvas.height() - 8;
  for (const char* p = result; *p; ++p) {
    const freeink::font::GlyphBitmap* g = font.rasterize26_6(static_cast<uint8_t>(*p), 22 << 6);
    if (g == nullptr) continue;
    for (int r = 0; r < g->height; ++r)
      for (int c = 0; c < g->width; ++c)
        if (g->pixels[r * g->width + c] >= threshold) canvas.setPixel(x + g->xoff + c, y + g->yoff + r, true);
    x += g->advance;
  }

  Serial.printf("FONTTEST %s (%lu KB) %d px %s %s, weight %d, cut %d%%\n", path,
                static_cast<unsigned long>(fileSize / 1024), size, both ? "both" : mono ? "mono" : "aa",
                japanese ? "jp" : "latin", weight, cut);
  Serial.printf("FONTTEST open: %lu ms, %lu block reads, %lu bytes from the card\n", static_cast<unsigned long>(initMs),
                static_cast<unsigned long>(initReads), static_cast<unsigned long>(initBytes));
  Serial.printf("FONTTEST page: %d glyphs (%d missing), %d lines; pass 1 %lu ms, pass 2 %lu ms; slowest glyph %lu us\n",
                glyphs, missing, lines + 1, static_cast<unsigned long>(passMs[0]),
                static_cast<unsigned long>(passMs[1]), static_cast<unsigned long>(slowestUs));
  Serial.printf("FONTTEST card: %lu FreeType reads -> %lu block reads, %lu KB, %lu ms reading the card (all passes)\n",
                static_cast<unsigned long>(source.requests), static_cast<unsigned long>(source.cardReads),
                static_cast<unsigned long>(source.bytes / 1024), static_cast<unsigned long>(source.micros / 1000));
  Serial.printf("FONTTEST memory used: internal %ld KB, PSRAM %ld KB (after open) / %ld KB, %ld KB (after page)\n",
                static_cast<long>(before.internal - afterInit.internal) / 1024,
                static_cast<long>(before.psram - afterInit.psram) / 1024,
                static_cast<long>(before.internal - afterPage.internal) / 1024,
                static_cast<long>(before.psram - afterPage.psram) / 1024);
  font.deinit();
  source.file.close();
  return true;
}

}  // namespace tome
