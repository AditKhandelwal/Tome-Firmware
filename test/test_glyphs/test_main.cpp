// Tests for UTF-8 decoding, the glyph cache and Canvas's UTF-8 drawText,
// using a fake GlyphSource that draws solid boxes.

#include <unity.h>

#include <cstring>
#include <vector>

#include "Canvas.h"
#include "GlyphCache.h"
#include "Utf8.h"

using namespace tome;

// ---------------------------------------------------------------- UTF-8

namespace {

// Decodes all of `text`; returns how many code points, filling out[].
int decodeAll(const char* text, uint32_t* out, int max) {
  int n = 0;
  const char* p = text;
  while (n < max) {
    const uint32_t cp = nextCodepoint(p);
    if (cp == 0) break;
    out[n++] = cp;
  }
  return n;
}

}  // namespace

void test_utf8_ascii() {
  uint32_t cps[8];
  TEST_ASSERT_EQUAL(3, decodeAll("Hi!", cps, 8));
  TEST_ASSERT_EQUAL_HEX32('H', cps[0]);
  TEST_ASSERT_EQUAL_HEX32('!', cps[2]);
}

void test_utf8_multibyte() {
  uint32_t cps[8];
  // é (2 bytes), em dash (3), 猫 (3), emoji U+1F600 (4)
  TEST_ASSERT_EQUAL(4, decodeAll("\xC3\xA9\xE2\x80\x94\xE7\x8C\xAB\xF0\x9F\x98\x80", cps, 8));
  TEST_ASSERT_EQUAL_HEX32(0xE9, cps[0]);
  TEST_ASSERT_EQUAL_HEX32(0x2014, cps[1]);
  TEST_ASSERT_EQUAL_HEX32(0x732B, cps[2]);
  TEST_ASSERT_EQUAL_HEX32(0x1F600, cps[3]);
}

void test_utf8_broken_bytes_become_replacement_and_text_continues() {
  uint32_t cps[8];
  // stray follow-on byte, then 'a'
  TEST_ASSERT_EQUAL(2, decodeAll("\x80" "a", cps, 8));
  TEST_ASSERT_EQUAL_HEX32(kReplacementChar, cps[0]);
  TEST_ASSERT_EQUAL_HEX32('a', cps[1]);
  // 3-byte sequence cut off by 'b': one replacement for the first byte, then
  // the stray follow-on byte, then 'b'
  TEST_ASSERT_EQUAL(3, decodeAll("\xE7\x8C" "b", cps, 8));
  TEST_ASSERT_EQUAL_HEX32(kReplacementChar, cps[0]);
  TEST_ASSERT_EQUAL_HEX32(kReplacementChar, cps[1]);
  TEST_ASSERT_EQUAL_HEX32('b', cps[2]);
  // overlong '/' (C0 AF) and a UTF-16 surrogate half (ED A0 80) aren't characters
  TEST_ASSERT_EQUAL_HEX32(kReplacementChar, (decodeAll("\xC0\xAF", cps, 8), cps[0]));
  TEST_ASSERT_EQUAL_HEX32(kReplacementChar, (decodeAll("\xED\xA0\x80", cps, 8), cps[0]));
}

void test_utf8_cut_off_at_end_of_string_does_not_read_past_it() {
  const char text[] = "\xE7\x8C";  // 2 of 3 bytes, then the terminating 0
  const char* p = text;
  TEST_ASSERT_EQUAL_HEX32(kReplacementChar, nextCodepoint(p));
  TEST_ASSERT_EQUAL_HEX32(kReplacementChar, nextCodepoint(p));
  TEST_ASSERT_EQUAL_HEX32(0, nextCodepoint(p));
  TEST_ASSERT_EQUAL_PTR(text + 2, p);  // stays at the end
  TEST_ASSERT_EQUAL_HEX32(0, nextCodepoint(p));
}

// ---------------------------------------------------------------- fake source

namespace {

// Draws every character as a solid box. Width depends on the code point so
// tests can tell characters apart. 'Z' is missing; 'W' is too big.
class FakeSource : public GlyphSource {
 public:
  int renders = 0;

  int ascender() const override { return 8; }
  int lineHeight() const override { return 12; }
  int maxGlyphWidth() const override { return 16; }
  int maxGlyphHeight() const override { return 10; }

  static int widthOf(uint32_t cp) { return cp == 'W' ? 40 : 3 + static_cast<int>(cp % 5); }

  Result render(uint32_t cp, GlyphMetrics& m, uint8_t* bits, size_t capacity) override {
    ++renders;
    if (cp == 'Z') return Result::Missing;
    m.width = static_cast<int16_t>(widthOf(cp));
    m.height = 8;
    m.left = 1;
    m.top = 8;  // box sits on the baseline
    m.advance = static_cast<int16_t>(m.width + 2);
    const size_t need = glyphBytes(m.width, m.height);
    if (need > capacity) return Result::TooBig;
    std::memset(bits, 0, need);
    const int rowBytes = (m.width + 7) / 8;
    for (int r = 0; r < m.height; ++r)
      for (int c = 0; c < m.width; ++c) bits[r * rowBytes + c / 8] |= 0x80 >> (c % 8);
    return Result::Ok;
  }
};

// Storage for exactly `slots` slots of the fake's size.
std::vector<uint64_t> storageFor(int slots) {  // uint64_t: aligned like malloc
  const size_t bytes = GlyphCache::bytesPerSlot(16, 10) * slots;
  return std::vector<uint64_t>((bytes + 7) / 8);
}
uint8_t* bytesOf(std::vector<uint64_t>& v) { return reinterpret_cast<uint8_t*>(v.data()); }

}  // namespace

// ---------------------------------------------------------------- cache

void test_cache_draws_once_then_reuses() {
  FakeSource source;
  auto mem = storageFor(4);
  GlyphCache cache(source, bytesOf(mem), mem.size() * 8);
  TEST_ASSERT_EQUAL(4, cache.slots());

  const GlyphCache::Entry* a = cache.find('a');
  TEST_ASSERT_NOT_NULL(a);
  TEST_ASSERT_EQUAL(FakeSource::widthOf('a'), a->metrics.width);
  TEST_ASSERT_NOT_NULL(a->bits);
  TEST_ASSERT_EQUAL_HEX8(0x80, a->bits[0] & 0x80);  // top-left pixel is ink
  TEST_ASSERT_EQUAL(1, source.renders);

  cache.find('a');
  cache.find('a');
  TEST_ASSERT_EQUAL(1, source.renders);
  TEST_ASSERT_EQUAL(2, cache.stats().hits);
  TEST_ASSERT_EQUAL(1, cache.stats().misses);
}

void test_cache_remembers_missing_characters() {
  FakeSource source;
  auto mem = storageFor(4);
  GlyphCache cache(source, bytesOf(mem), mem.size() * 8);
  TEST_ASSERT_NULL(cache.find('Z'));
  TEST_ASSERT_NULL(cache.find('Z'));
  TEST_ASSERT_EQUAL(1, source.renders);
}

void test_cache_too_big_keeps_advance_but_no_picture() {
  FakeSource source;
  auto mem = storageFor(4);
  GlyphCache cache(source, bytesOf(mem), mem.size() * 8);
  const GlyphCache::Entry* w = cache.find('W');
  TEST_ASSERT_NOT_NULL(w);
  TEST_ASSERT_NULL(w->bits);
  TEST_ASSERT_EQUAL(42, w->metrics.advance);
  TEST_ASSERT_EQUAL(1, cache.stats().tooBig);
}

void test_cache_draws_over_least_recently_used() {
  FakeSource source;
  auto mem = storageFor(3);
  GlyphCache cache(source, bytesOf(mem), mem.size() * 8);
  TEST_ASSERT_EQUAL(3, cache.slots());
  cache.find('a');
  cache.find('b');
  cache.find('c');
  cache.find('a');  // a is now the most recent, b the least
  cache.find('d');  // full: b goes
  TEST_ASSERT_EQUAL(1, cache.stats().evictions);
  TEST_ASSERT_EQUAL(4, source.renders);

  cache.find('a');
  cache.find('c');
  TEST_ASSERT_EQUAL(4, source.renders);  // both still there
  cache.find('b');
  TEST_ASSERT_EQUAL(5, source.renders);  // b had to be drawn again
}

void test_cache_stays_correct_under_heavy_reuse() {
  // Many characters through few slots: every answer must still match what
  // the source draws for that character (no mix-ups between slots/buckets).
  FakeSource source;
  auto mem = storageFor(7);
  GlyphCache cache(source, bytesOf(mem), mem.size() * 8);
  for (int round = 0; round < 50; ++round) {
    for (uint32_t cp = 0x3040 + (round % 3); cp < 0x3040 + 20; cp += 1 + round % 4) {
      const GlyphCache::Entry* e = cache.find(cp);
      TEST_ASSERT_NOT_NULL(e);
      TEST_ASSERT_EQUAL(FakeSource::widthOf(cp), e->metrics.width);
    }
  }
  TEST_ASSERT_EQUAL(7, cache.slotsUsed());
  TEST_ASSERT_GREATER_THAN(0, cache.stats().evictions);
}

void test_cache_clear_forgets_everything() {
  FakeSource source;
  auto mem = storageFor(4);
  GlyphCache cache(source, bytesOf(mem), mem.size() * 8);
  cache.find('a');
  cache.clear();
  TEST_ASSERT_EQUAL(0, cache.slotsUsed());
  cache.find('a');
  TEST_ASSERT_EQUAL(2, source.renders);
}

void test_cache_with_too_little_memory_finds_nothing() {
  FakeSource source;
  uint64_t tiny[2];
  GlyphCache cache(source, reinterpret_cast<uint8_t*>(tiny), sizeof(tiny));
  TEST_ASSERT_EQUAL(0, cache.slots());
  TEST_ASSERT_NULL(cache.find('a'));
}

// ---------------------------------------------------------------- Canvas

void test_canvas_draws_utf8_through_cache() {
  FakeSource source;
  auto mem = storageFor(16);
  GlyphCache cache(source, bytesOf(mem), mem.size() * 8);
  std::vector<uint8_t> fb(800 * 480 / 8, 0xFF);
  Canvas canvas(fb.data(), 800, 480, Canvas::Rotation::Landscape);

  const char* text = "a\xE7\x8C\xAB";  // "a猫"
  const int end = canvas.drawText(cache, 10, 50, text);
  const int wa = FakeSource::widthOf('a'), wcat = FakeSource::widthOf(0x732B);
  TEST_ASSERT_EQUAL(10 + (wa + 2) + (wcat + 2), end);
  TEST_ASSERT_EQUAL(end - 10, Canvas::textWidth(cache, text));

  // 'a' box: x from 11 (pen 10 + left 1), rows 42..49 (top 8 above baseline 50)
  TEST_ASSERT_TRUE(canvas.isBlack(11, 42));
  TEST_ASSERT_TRUE(canvas.isBlack(11 + wa - 1, 49));
  TEST_ASSERT_FALSE(canvas.isBlack(10, 45));       // left bearing stays white
  TEST_ASSERT_FALSE(canvas.isBlack(11, 50));       // nothing below the baseline
  TEST_ASSERT_FALSE(canvas.isBlack(11 + wa, 45));  // gap between characters
  // 猫 box starts at the next pen position + left
  TEST_ASSERT_TRUE(canvas.isBlack(10 + wa + 2 + 1, 45));
}

void test_canvas_missing_character_draws_question_mark() {
  FakeSource source;
  auto mem = storageFor(16);
  GlyphCache cache(source, bytesOf(mem), mem.size() * 8);
  TEST_ASSERT_EQUAL(Canvas::textWidth(cache, "?"), Canvas::textWidth(cache, "Z"));
}

void setUp() {}
void tearDown() {}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_utf8_ascii);
  RUN_TEST(test_utf8_multibyte);
  RUN_TEST(test_utf8_broken_bytes_become_replacement_and_text_continues);
  RUN_TEST(test_utf8_cut_off_at_end_of_string_does_not_read_past_it);
  RUN_TEST(test_cache_draws_once_then_reuses);
  RUN_TEST(test_cache_remembers_missing_characters);
  RUN_TEST(test_cache_too_big_keeps_advance_but_no_picture);
  RUN_TEST(test_cache_draws_over_least_recently_used);
  RUN_TEST(test_cache_stays_correct_under_heavy_reuse);
  RUN_TEST(test_cache_clear_forgets_everything);
  RUN_TEST(test_cache_with_too_little_memory_finds_nothing);
  RUN_TEST(test_canvas_draws_utf8_through_cache);
  RUN_TEST(test_canvas_missing_character_draws_question_mark);
  return UNITY_END();
}
