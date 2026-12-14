// Tests for Canvas: pixel mapping, rotation and text drawing.
// Run on the computer with: pio test -e native

#include <unity.h>

#include <cstring>

#include "BmpFormat.h"
#include "Canvas.h"
#include "fonts/NotoSerif32.h"
#include "fonts/NotoSerifDigits96.h"

using tome::Canvas;
using tome::fonts::NotoSerif32;

namespace {

constexpr int kPhysW = 800;
constexpr int kPhysH = 480;
uint8_t buffer[kPhysW * kPhysH / 8];

bool glyphBit(const tome::Glyph& g, int col, int row) {
  const int bytesPerRow = (g.width + 7) / 8;
  const uint8_t byte = NotoSerif32.bitmap[g.offset + row * bytesPerRow + col / 8];
  return byte & (0x80 >> (col % 8));
}

}  // namespace

void setUp() { std::memset(buffer, 0xAA, sizeof(buffer)); }  // junk, so clear() is really tested
void tearDown() {}

// --- clearing and single pixels ---------------------------------------------

void test_clear_makes_every_byte_white() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::Landscape);
  canvas.clear();
  for (uint8_t b : buffer) TEST_ASSERT_EQUAL_HEX8(0xFF, b);
}

void test_set_pixel_clears_one_bit_landscape() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::Landscape);
  canvas.clear();
  canvas.setPixel(0, 0, true);
  TEST_ASSERT_EQUAL_HEX8(0x7F, buffer[0]);  // top bit = leftmost pixel = black
  canvas.setPixel(9, 1, true);              // row 1 starts at byte 100; x=9 is byte 1, bit 0x40
  TEST_ASSERT_EQUAL_HEX8(0xBF, buffer[100 + 1]);
  TEST_ASSERT_TRUE(canvas.isBlack(9, 1));
  canvas.setPixel(9, 1, false);
  TEST_ASSERT_FALSE(canvas.isBlack(9, 1));
}

void test_pixels_outside_screen_are_ignored() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::Portrait);
  canvas.clear();
  canvas.setPixel(-1, 0, true);
  canvas.setPixel(0, -1, true);
  canvas.setPixel(480, 0, true);
  canvas.setPixel(0, 800, true);
  for (uint8_t b : buffer) TEST_ASSERT_EQUAL_HEX8(0xFF, b);
  TEST_ASSERT_FALSE(canvas.isBlack(-1, 0));
}

// --- rotation ----------------------------------------------------------------

void test_portrait_swaps_width_and_height() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::Portrait);
  TEST_ASSERT_EQUAL(480, canvas.width());
  TEST_ASSERT_EQUAL(800, canvas.height());
}

void test_portrait_top_left_is_physical_top_right() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::Portrait);
  canvas.clear();
  canvas.setPixel(0, 0, true);
  // Physical (799, 0): byte 99 of row 0, lowest bit.
  TEST_ASSERT_EQUAL_HEX8(0xFE, buffer[99]);
}

void test_portrait_flipped_top_left_is_physical_bottom_left() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::PortraitFlipped);
  canvas.clear();
  canvas.setPixel(0, 0, true);
  // Physical (0, 479): first byte of the last row, highest bit.
  TEST_ASSERT_EQUAL_HEX8(0x7F, buffer[479 * 100]);
}

// --- text --------------------------------------------------------------------

void test_draw_text_copies_glyph_pixels_exactly() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::Portrait);
  canvas.clear();
  const int x = 40, baseline = 100;
  canvas.drawText(NotoSerif32, x, baseline, "g");

  // Every pixel of the 'g' image must match, at the place left/top say.
  const tome::Glyph& g = *NotoSerif32.find('g');
  for (int row = 0; row < g.height; ++row) {
    for (int col = 0; col < g.width; ++col) {
      TEST_ASSERT_EQUAL_MESSAGE(glyphBit(g, col, row),
                                canvas.isBlack(x + g.left + col, baseline - g.top + row),
                                "pixel differs from glyph image");
    }
  }
}

void test_descender_goes_below_baseline() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::Portrait);
  canvas.clear();
  canvas.drawText(NotoSerif32, 40, 100, "g");
  bool inkBelow = false;
  for (int y = 101; y < 120; ++y)
    for (int x = 40; x < 70; ++x) inkBelow |= canvas.isBlack(x, y);
  TEST_ASSERT_TRUE(inkBelow);
}

void test_draw_text_returns_next_pen_position() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::Portrait);
  canvas.clear();
  const int advanceA = NotoSerif32.find('A')->advance;
  TEST_ASSERT_EQUAL(10 + 2 * advanceA, canvas.drawText(NotoSerif32, 10, 50, "AA"));
  TEST_ASSERT_EQUAL(2 * advanceA, Canvas::textWidth(NotoSerif32, "AA"));
}

void test_unknown_character_is_drawn_as_question_mark() {
  TEST_ASSERT_NULL(NotoSerif32.find('\x01'));
  TEST_ASSERT_EQUAL(Canvas::textWidth(NotoSerif32, "?"), Canvas::textWidth(NotoSerif32, "\x01"));
}

void test_digits_only_font_skips_other_characters() {
  // The clock font holds only '0'..':' and no '?', so anything else is
  // skipped (takes no space) instead of crashing or drawing garbage.
  using tome::fonts::NotoSerifDigits96;
  TEST_ASSERT_NOT_NULL(NotoSerifDigits96.find('0'));
  TEST_ASSERT_NOT_NULL(NotoSerifDigits96.find(':'));
  TEST_ASSERT_NULL(NotoSerifDigits96.find('/'));  // just before '0'
  TEST_ASSERT_NULL(NotoSerifDigits96.find(';'));  // just after ':'
  TEST_ASSERT_EQUAL(0, Canvas::textWidth(NotoSerifDigits96, "PM"));
  TEST_ASSERT_EQUAL(Canvas::textWidth(NotoSerifDigits96, "21:30"),
                    Canvas::textWidth(NotoSerifDigits96, "21:30 PM"));

  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::PortraitFlipped);
  canvas.clear();
  const int end = canvas.drawText(NotoSerifDigits96, 0, 120, "21:30");
  TEST_ASSERT_EQUAL(Canvas::textWidth(NotoSerifDigits96, "21:30"), end);
}

void test_text_off_the_right_edge_does_not_wrap_around() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::Portrait);
  canvas.clear();
  canvas.drawText(NotoSerif32, 465, 100, "WWWW");  // mostly past x = 480

  bool inkOnScreen = false;
  for (int y = 60; y < 110; ++y) inkOnScreen |= canvas.isBlack(470, y);
  TEST_ASSERT_TRUE_MESSAGE(inkOnScreen, "the visible part of the first W should be drawn");

  // A missing bounds check would spill the rest onto the left edge.
  for (int y = 0; y < 800; ++y)
    for (int x = 0; x < 100; ++x) TEST_ASSERT_FALSE(canvas.isBlack(x, y));
}

// A 10 x 2 picture: row 0 = ink at columns 0 and 9 (crosses a byte), row 1 = none.
const uint8_t kTinyBits[] = {0x80, 0x40, 0x00, 0x00};
const tome::Bitmap kTiny = {10, 2, kTinyBits};

void test_draw_bitmap_places_ink_pixels() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::PortraitFlipped);
  canvas.clear();
  canvas.drawBitmap(kTiny, 100, 200);
  TEST_ASSERT_TRUE(canvas.isBlack(100, 200));
  TEST_ASSERT_TRUE(canvas.isBlack(109, 200));  // 10th pixel, from the second byte
  for (int x = 101; x < 109; ++x) TEST_ASSERT_FALSE(canvas.isBlack(x, 200));
  for (int x = 100; x < 110; ++x) TEST_ASSERT_FALSE(canvas.isBlack(x, 201));
}

void test_draw_bitmap_leaves_background_and_clips() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::PortraitFlipped);
  canvas.clear();
  canvas.setPixel(101, 200, true);  // already black: a 0 bit must not erase it
  canvas.drawBitmap(kTiny, 100, 200);
  TEST_ASSERT_TRUE(canvas.isBlack(101, 200));
  canvas.drawBitmap(kTiny, 475, 799);  // mostly off the bottom-right corner
  TEST_ASSERT_TRUE(canvas.isBlack(475, 799));
}

void test_fill_rect_covers_exactly_its_area() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::PortraitFlipped);
  canvas.clear();
  canvas.fillRect(10, 20, 5, 3);
  TEST_ASSERT_TRUE(canvas.isBlack(10, 20));   // top-left
  TEST_ASSERT_TRUE(canvas.isBlack(14, 22));   // bottom-right
  TEST_ASSERT_FALSE(canvas.isBlack(15, 22));  // one right of it
  TEST_ASSERT_FALSE(canvas.isBlack(14, 23));  // one below it
  TEST_ASSERT_FALSE(canvas.isBlack(9, 20));   // one left of it
  canvas.fillRect(11, 21, 2, 1, false);       // white fill erases
  TEST_ASSERT_FALSE(canvas.isBlack(11, 21));
}

void test_fill_rect_clips_and_ignores_empty() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::PortraitFlipped);
  canvas.clear();
  canvas.fillRect(-10, -10, 15, 15);    // hangs off the top-left corner
  TEST_ASSERT_TRUE(canvas.isBlack(0, 0));
  TEST_ASSERT_TRUE(canvas.isBlack(4, 4));
  TEST_ASSERT_FALSE(canvas.isBlack(5, 5));
  canvas.fillRect(470, 790, 100, 100);  // hangs off the bottom-right corner
  TEST_ASSERT_TRUE(canvas.isBlack(479, 799));
  canvas.fillRect(100, 100, 0, 50);     // zero width: nothing
  canvas.fillRect(100, 100, -5, 50);    // negative: nothing
  TEST_ASSERT_FALSE(canvas.isBlack(100, 100));
}

void test_draw_rect_outline() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::PortraitFlipped);
  canvas.clear();
  canvas.drawRect(100, 100, 20, 10, 2);
  TEST_ASSERT_TRUE(canvas.isBlack(100, 100));   // corner
  TEST_ASSERT_TRUE(canvas.isBlack(101, 105));   // left side, 2 px thick
  TEST_ASSERT_FALSE(canvas.isBlack(102, 105));  // inside
  TEST_ASSERT_TRUE(canvas.isBlack(119, 109));   // bottom-right corner
  TEST_ASSERT_FALSE(canvas.isBlack(120, 109));  // just outside
  TEST_ASSERT_FALSE(canvas.isBlack(110, 104));  // middle stays white
  canvas.drawRect(200, 200, 4, 4, 2);           // too thick for a hole: solid
  TEST_ASSERT_TRUE(canvas.isBlack(201, 201));
}

void test_draw_dashed_rect() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::PortraitFlipped);
  canvas.clear();
  canvas.drawDashedRect(100, 100, 40, 30, 2, 8);  // dashes at 0-7, 16-23, 32-39 along the top
  TEST_ASSERT_TRUE(canvas.isBlack(100, 100));     // top-left corner
  TEST_ASSERT_TRUE(canvas.isBlack(107, 101));     // end of the first dash, 2 px thick
  TEST_ASSERT_FALSE(canvas.isBlack(108, 100));    // first gap
  TEST_ASSERT_TRUE(canvas.isBlack(116, 100));     // second dash
  TEST_ASSERT_TRUE(canvas.isBlack(139, 129));     // bottom-right corner
  TEST_ASSERT_TRUE(canvas.isBlack(100, 107));     // left side, first dash
  TEST_ASSERT_FALSE(canvas.isBlack(100, 110));    // left side, gap
  TEST_ASSERT_FALSE(canvas.isBlack(120, 115));    // middle stays white
  TEST_ASSERT_FALSE(canvas.isBlack(140, 100));    // nothing outside
}

void test_invert_rect() {
  Canvas canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::PortraitFlipped);
  canvas.clear();
  canvas.setPixel(105, 105, true);
  canvas.invertRect(100, 100, 10, 10);
  TEST_ASSERT_TRUE(canvas.isBlack(100, 100));   // white became black
  TEST_ASSERT_TRUE(canvas.isBlack(109, 109));
  TEST_ASSERT_FALSE(canvas.isBlack(105, 105));  // black became white
  TEST_ASSERT_FALSE(canvas.isBlack(110, 105));  // outside untouched
  canvas.invertRect(470, 790, 50, 50);          // off the corner: no crash, clipped
  TEST_ASSERT_TRUE(canvas.isBlack(479, 799));
}

// --- 1-bit BMP files ---

// A 10 x 3 picture saved by Pillow (what imageconvert.py --bmp writes):
// top row = first pixel black, middle row = last pixel black, bottom row all
// black. Pillow stores it bottom-up with palette entry 0 = black.
const uint8_t kPillowBmp[] = {
    0x42, 0x4D, 0x4A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3E, 0x00, 0x00, 0x00, 0x28, 0x00, 0x00, 0x00,
    0x0A, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x00,
    0x00, 0x00, 0xC4, 0x0E, 0x00, 0x00, 0xC4, 0x0E, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x80, 0x00, 0x00, 0x7F, 0xC0,
    0x00, 0x00};

// Read every row the way the device will: seek to rowOffset(y), convert.
void readBmp(const uint8_t* file, const tome::BmpInfo& info, uint8_t* out) {
  for (int y = 0; y < info.height; ++y)
    tome::convertBmpRow(info, file + info.rowOffset(y), out + y * info.bitmapRowBytes());
}

void test_bmp_from_pillow() {
  tome::BmpInfo info;
  TEST_ASSERT_EQUAL(tome::BmpError::Ok, tome::parseBmpHeader(kPillowBmp, sizeof(kPillowBmp), info));
  TEST_ASSERT_EQUAL(10, info.width);
  TEST_ASSERT_EQUAL(3, info.height);
  TEST_ASSERT_TRUE(info.bottomUp);
  TEST_ASSERT_FALSE(info.inkIsOne);  // Pillow: 0 = black
  TEST_ASSERT_EQUAL(4, info.storedRowBytes);
  TEST_ASSERT_EQUAL(2, info.bitmapRowBytes());
  uint8_t bits[6];
  readBmp(kPillowBmp, info, bits);
  const uint8_t expected[6] = {0x80, 0x00,   // top: first pixel
                               0x00, 0x40,   // middle: last (10th) pixel
                               0xFF, 0xC0};  // bottom: all 10, nothing past the edge
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, bits, 6);
}

// Build a BMP by hand: top-down (negative height), palette 0 = white.
void makeBmp(uint8_t* f, int width, int height, uint16_t bitsPerPixel = 1, uint32_t compression = 0) {
  memset(f, 0, 62);
  f[0] = 'B';
  f[1] = 'M';
  f[10] = 62;  // pixel data offset
  f[14] = 40;  // info header size
  const int32_t h = -height;
  memcpy(f + 18, &width, 4);  // the test machine is little-endian, like BMP
  memcpy(f + 22, &h, 4);
  f[26] = 1;
  memcpy(f + 28, &bitsPerPixel, 2);
  memcpy(f + 30, &compression, 4);
  memset(f + 54, 0xFF, 3);  // entry 0 white, entry 1 black (stays 0)
}

void test_bmp_top_down_with_white_zero() {
  uint8_t f[62 + 2 * 4] = {};
  makeBmp(f, 9, 2);
  f[62] = 0x80;      // row 0: first pixel ink (1 = black here)
  f[66 + 1] = 0x80;  // row 1: 9th pixel ink
  tome::BmpInfo info;
  TEST_ASSERT_EQUAL(tome::BmpError::Ok, tome::parseBmpHeader(f, sizeof(f), info));
  TEST_ASSERT_FALSE(info.bottomUp);
  TEST_ASSERT_TRUE(info.inkIsOne);
  uint8_t bits[4];
  readBmp(f, info, bits);
  const uint8_t expected[4] = {0x80, 0x00, 0x00, 0x80};
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, bits, 4);
}

void test_bmp_rejects_what_it_cant_draw() {
  uint8_t f[62] = {};
  tome::BmpInfo info;
  makeBmp(f, 10, 10, 24);
  TEST_ASSERT_EQUAL(tome::BmpError::NotOneBit, tome::parseBmpHeader(f, sizeof(f), info));
  makeBmp(f, 10, 10, 1, 1);
  TEST_ASSERT_EQUAL(tome::BmpError::Compressed, tome::parseBmpHeader(f, sizeof(f), info));
  makeBmp(f, 481, 10);
  TEST_ASSERT_EQUAL(tome::BmpError::BadSize, tome::parseBmpHeader(f, sizeof(f), info));
  makeBmp(f, 480, 801);
  TEST_ASSERT_EQUAL(tome::BmpError::BadSize, tome::parseBmpHeader(f, sizeof(f), info));
  makeBmp(f, 480, 800);
  TEST_ASSERT_EQUAL(tome::BmpError::Ok, tome::parseBmpHeader(f, sizeof(f), info));
  TEST_ASSERT_EQUAL(tome::BmpError::NotBmp, tome::parseBmpHeader(f, 40, info));  // cut short
  f[0] = 'P';
  TEST_ASSERT_EQUAL(tome::BmpError::NotBmp, tome::parseBmpHeader(f, sizeof(f), info));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_draw_bitmap_places_ink_pixels);
  RUN_TEST(test_draw_bitmap_leaves_background_and_clips);
  RUN_TEST(test_clear_makes_every_byte_white);
  RUN_TEST(test_set_pixel_clears_one_bit_landscape);
  RUN_TEST(test_pixels_outside_screen_are_ignored);
  RUN_TEST(test_portrait_swaps_width_and_height);
  RUN_TEST(test_portrait_top_left_is_physical_top_right);
  RUN_TEST(test_portrait_flipped_top_left_is_physical_bottom_left);
  RUN_TEST(test_draw_text_copies_glyph_pixels_exactly);
  RUN_TEST(test_descender_goes_below_baseline);
  RUN_TEST(test_draw_text_returns_next_pen_position);
  RUN_TEST(test_unknown_character_is_drawn_as_question_mark);
  RUN_TEST(test_text_off_the_right_edge_does_not_wrap_around);
  RUN_TEST(test_digits_only_font_skips_other_characters);
  RUN_TEST(test_fill_rect_covers_exactly_its_area);
  RUN_TEST(test_fill_rect_clips_and_ignores_empty);
  RUN_TEST(test_draw_rect_outline);
  RUN_TEST(test_draw_dashed_rect);
  RUN_TEST(test_invert_rect);
  RUN_TEST(test_bmp_from_pillow);
  RUN_TEST(test_bmp_top_down_with_white_zero);
  RUN_TEST(test_bmp_rejects_what_it_cant_draw);
  return UNITY_END();
}
