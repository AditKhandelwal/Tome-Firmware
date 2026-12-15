#include "FontTest.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include <cstdio>
#include <cstring>

#include "FtGlyphSource.h"
#include "GlyphCache.h"
#include "Utf8.h"
#include "fonts/NotoSans24.h"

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
constexpr size_t kGlyphCacheBytes = 1024 * 1024;  // 1 MB of PSRAM

struct Memory {
  uint32_t internal;
  uint32_t psram;
};
Memory freeMemory() {
  return {static_cast<uint32_t>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
          static_cast<uint32_t>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM))};
}

// Width of the "word" starting at p: up to the next space for Latin, one
// character for Japanese (no spaces; lines may break between any two).
// Sets `end` to just past it.
int wordWidth(GlyphCache& glyphs, const char* p, bool japanese, const char*& end) {
  int width = 0;
  end = p;
  const char* q = p;
  while (true) {
    const char* before = q;
    const uint32_t cp = nextCodepoint(q);
    if (cp == 0 || cp == ' ') {
      end = before;
      break;
    }
    const GlyphCache::Entry* e = glyphs.find(cp);
    if (e != nullptr) width += e->metrics.advance;
    end = q;
    if (japanese) break;
  }
  return width;
}

// Lays out and draws `text` from baseline top+ascender down to `bottom`, with
// simple greedy wrapping. Returns the number of lines drawn.
int drawPage(Canvas& canvas, GlyphCache& glyphs, const char* text, bool japanese, int top, int bottom) {
  const int right = canvas.width() - kMarginX;
  const GlyphCache::Entry* space = glyphs.find(' ');
  const int spaceWidth = space ? space->metrics.advance : 0;
  int baseline = top + glyphs.ascender();
  int lines = 0;
  const char* p = text;
  char line[512];
  while (*p != '\0' && baseline <= bottom) {
    // Collect words while they fit.
    const char* lineStart = p;
    const char* lineEnd = p;
    int x = 0;
    while (*p != '\0') {
      const char* end;
      const int w = wordWidth(glyphs, p, japanese, end);
      const int gap = (x > 0 && !japanese) ? spaceWidth : 0;
      if (x > 0 && kMarginX + x + gap + w > right) break;
      x += gap + w;
      lineEnd = end;
      p = end;
      while (*p == ' ') ++p;  // the space goes with the line break
    }
    if (lineEnd == lineStart) {  // a single word wider than the line: skip it
      const char* end;
      wordWidth(glyphs, p, japanese, end);
      p = end;
      continue;
    }
    size_t n = static_cast<size_t>(lineEnd - lineStart);
    if (n >= sizeof(line)) n = sizeof(line) - 1;
    memcpy(line, lineStart, n);
    line[n] = '\0';
    canvas.drawText(glyphs, kMarginX, baseline, line);
    baseline += glyphs.lineHeight();
    ++lines;
  }
  return lines;
}

}  // namespace

bool runFontTest(const char* line, Canvas& canvas, SdFileSource& card) {
  char path[100] = "", sample[8] = "latin";
  int size = 30, weight = 400, cut = 50;
  if (sscanf(line, "FONTTEST %99s %d %7s %d %d", path, &size, sample, &weight, &cut) < 1 || size < 8 ||
      size > 120 || weight < 100 || weight > 900 || cut < 1 || cut > 99) {
    Serial.println("ERR want: FONTTEST /path/font.ttf SIZE latin|jp [WEIGHT 100-900] [CUT% 1-99]");
    return false;
  }
  const bool japanese = strcmp(sample, "jp") == 0;
  if (card.mount() != FileSource::Status::Ok) {
    Serial.println("ERR FONTTEST: no SD card");
    return false;
  }

  static uint8_t* cacheMemory = static_cast<uint8_t*>(heap_caps_malloc(kGlyphCacheBytes, MALLOC_CAP_SPIRAM));
  if (cacheMemory == nullptr) {
    Serial.println("ERR FONTTEST: no PSRAM for the glyph cache");
    return false;
  }

  const Memory before = freeMemory();
  static FtGlyphSource source;  // kept: its read cache is allocated once
  uint32_t start = millis();
  if (!source.open(path, size, weight, cut)) return false;
  const uint32_t openMs = millis() - start;
  const uint32_t openReads = source.readStats().cardReads, openBytes = source.readStats().bytes;
  const Memory afterOpen = freeMemory();

  GlyphCache glyphs(source, cacheMemory, kGlyphCacheBytes);  // empty: fresh for this font
  const char* text = japanese ? kJapanese : kLatin;
  uint32_t passMs[3] = {};
  int lines = 0;
  for (int pass = 0; pass < 3; ++pass) {
    canvas.clear();
    start = millis();
    lines = drawPage(canvas, glyphs, text, japanese, kTop, canvas.height() - 80);
    passMs[pass] = millis() - start;
    if (pass == 0) Serial.printf("FONTTEST pass 1: %lu characters drawn by FreeType\n",
                                 static_cast<unsigned long>(glyphs.stats().misses));
  }
  const Memory afterPage = freeMemory();

  char result[96];
  snprintf(result, sizeof(result), "%d px w%d cut %d%%: %lu / %lu / %lu ms", size, weight, cut,
           static_cast<unsigned long>(passMs[0]), static_cast<unsigned long>(passMs[1]),
           static_cast<unsigned long>(passMs[2]));
  canvas.drawText(fonts::NotoSans24, kMarginX, canvas.height() - 24, result);

  const GlyphCache::Stats& gs = glyphs.stats();
  const FtGlyphSource::ReadStats& rs = source.readStats();
  Serial.printf("FONTTEST %s (%lu KB) %d px %s, weight %d, cut %d%%\n", path,
                static_cast<unsigned long>(source.fileSize() / 1024), size, japanese ? "jp" : "latin", weight, cut);
  Serial.printf("FONTTEST open: %lu ms, %lu block reads, %lu bytes from the card\n", static_cast<unsigned long>(openMs),
                static_cast<unsigned long>(openReads), static_cast<unsigned long>(openBytes));
  Serial.printf("FONTTEST page: %d lines; pass 1 (empty cache) %lu ms, pass 2 %lu ms, pass 3 %lu ms\n", lines,
                static_cast<unsigned long>(passMs[0]), static_cast<unsigned long>(passMs[1]),
                static_cast<unsigned long>(passMs[2]));
  Serial.printf("FONTTEST glyph cache: %d slots (%lu bytes each), %d used; %lu hits, %lu misses, %lu evictions, "
                "%lu too big\n",
                glyphs.slots(),
                static_cast<unsigned long>(GlyphCache::bytesPerSlot(source.maxGlyphWidth(), source.maxGlyphHeight())),
                glyphs.slotsUsed(), static_cast<unsigned long>(gs.hits), static_cast<unsigned long>(gs.misses),
                static_cast<unsigned long>(gs.evictions), static_cast<unsigned long>(gs.tooBig));
  Serial.printf("FONTTEST card: %lu FreeType reads -> %lu block reads, %lu KB, %lu ms reading the card\n",
                static_cast<unsigned long>(rs.requests), static_cast<unsigned long>(rs.cardReads),
                static_cast<unsigned long>(rs.bytes / 1024), static_cast<unsigned long>(rs.micros / 1000));
  Serial.printf("FONTTEST memory used (not counting the 1 MB glyph cache): internal %ld KB, PSRAM %ld KB (after "
                "open) / %ld KB, %ld KB (after page)\n",
                static_cast<long>(before.internal - afterOpen.internal) / 1024,
                static_cast<long>(before.psram - afterOpen.psram) / 1024,
                static_cast<long>(before.internal - afterPage.internal) / 1024,
                static_cast<long>(before.psram - afterPage.psram) / 1024);
  source.close();
  return true;
}

}  // namespace tome
