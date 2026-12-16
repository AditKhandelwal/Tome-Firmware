// Tests for lib/Covers: picture headers, shrink + crop, contrast, dither and
// the cover cache file.

#include <unity.h>

#include <cstring>
#include <string>
#include <vector>

#include "CoverImage.h"

using namespace tome;

namespace {

// The start of a JPEG: SOI, an APP0 segment, then a frame header (SOF).
std::vector<uint8_t> jpegStart(uint8_t sof, int width, int height) {
  std::vector<uint8_t> j = {0xFF, 0xD8,
                            0xFF, 0xE0, 0x00, 0x10, 'J', 'F', 'I', 'F', 0, 1, 1, 0, 0, 1, 0, 1, 0, 0,
                            0xFF, 0xFE, 0x00, 0x04, 'h', 'i',  // a comment
                            0xFF, sof, 0x00, 0x11, 8,
                            static_cast<uint8_t>(height >> 8), static_cast<uint8_t>(height),
                            static_cast<uint8_t>(width >> 8), static_cast<uint8_t>(width), 3};
  for (int i = 0; i < 9; ++i) j.push_back(1);
  return j;
}

struct Image {
  std::vector<uint8_t> bytes;
  GrayImage g;
  Image(int w, int h, uint8_t fill = 255) : bytes(static_cast<size_t>(w) * h, fill) {
    g.width = w;
    g.height = h;
    g.pixels = bytes.data();
  }
  uint8_t at(int x, int y) const { return bytes[static_cast<size_t>(y) * g.width + x]; }
};

struct Screen {
  std::vector<uint8_t> fb = std::vector<uint8_t>(800 * 480 / 8, 0xFF);
  Canvas canvas{fb.data(), 800, 480, Canvas::Rotation::Portrait};
  int blackIn(int x0, int y0, int x1, int y1) const {
    int n = 0;
    for (int y = y0; y < y1; ++y)
      for (int x = x0; x < x1; ++x) n += canvas.isBlack(x, y) ? 1 : 0;
    return n;
  }
};

}  // namespace

void test_picture_headers() {
  std::vector<uint8_t> j = jpegStart(0xC0, 1600, 2400);
  ImageInfo i = readImageInfo(j.data(), j.size());
  TEST_ASSERT_TRUE(ImageFormat::BaselineJpeg == i.kind);
  TEST_ASSERT_EQUAL(1600, i.width);
  TEST_ASSERT_EQUAL(2400, i.height);
  j = jpegStart(0xC2, 300, 400);
  i = readImageInfo(j.data(), j.size());
  TEST_ASSERT_TRUE(ImageFormat::ProgressiveJpeg == i.kind);
  TEST_ASSERT_EQUAL(300, i.width);
  j = jpegStart(0xC1, 10, 10);  // extended: the ROM decoder can't
  TEST_ASSERT_TRUE(ImageFormat::OtherJpeg == readImageInfo(j.data(), j.size()).kind);
  // Cut short before the frame header: a JPEG, but not one we know.
  TEST_ASSERT_TRUE(ImageFormat::OtherJpeg == readImageInfo(j.data(), 22).kind);

  const uint8_t png[24] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n', 0, 0, 0, 13, 'I', 'H', 'D', 'R',
                           0, 0, 0x02, 0x58, 0, 0, 0x03, 0x20};
  i = readImageInfo(png, sizeof(png));
  TEST_ASSERT_TRUE(ImageFormat::Png == i.kind);
  TEST_ASSERT_EQUAL(600, i.width);
  TEST_ASSERT_EQUAL(800, i.height);
  const uint8_t junk[4] = {'G', 'I', 'F', '8'};
  TEST_ASSERT_TRUE(ImageFormat::Unknown == readImageInfo(junk, sizeof(junk)).kind);
}

void test_fill_crop_keeps_the_middle() {
  // 30 x 30: a black left third, white middle, black right third. Filling a
  // 10 x 30 (taller) box keeps only the middle: all white.
  Image src(30, 30, 255);
  for (int y = 0; y < 30; ++y)
    for (int x = 0; x < 30; ++x)
      if (x < 10 || x >= 20) src.bytes[y * 30 + x] = 0;
  Image dst(10, 30);
  fillCrop(src.g, dst.g);
  for (int x = 0; x < 10; ++x) TEST_ASSERT_EQUAL(255, dst.at(x, 15));
  // Shrinking 4:1 averages: a 2 x 2 checker of 0 / 200 becomes 100.
  Image checker(4, 4);
  for (int i = 0; i < 16; ++i) checker.bytes[i] = ((i / 4 + i % 4) % 2) ? 200 : 0;
  Image one(2, 2);
  fillCrop(checker.g, one.g);
  TEST_ASSERT_EQUAL(100, one.at(0, 0));
  TEST_ASSERT_EQUAL(100, one.at(1, 1));
  // Stretching up (a small cover) fills every pixel.
  Image tiny(2, 3, 50);
  Image big(20, 30, 255);
  fillCrop(tiny.g, big.g);
  TEST_ASSERT_EQUAL(50, big.at(19, 29));
  TEST_ASSERT_EQUAL(50, big.at(0, 0));
}

// Enlarging blends between pixels: a black-to-white edge becomes a ramp
// (not a hard step), and flat areas stay flat.
void test_fill_crop_enlarges_smoothly() {
  Image src(4, 6, 255);
  for (int y = 0; y < 6; ++y) src.bytes[static_cast<size_t>(y) * 4 + 0] = src.bytes[static_cast<size_t>(y) * 4 + 1] = 0;
  Image dst(40, 60, 7);
  fillCrop(src.g, dst.g);
  TEST_ASSERT_EQUAL(0, dst.at(0, 30));    // inside the black half
  TEST_ASSERT_EQUAL(255, dst.at(39, 30)); // inside the white half
  int greys = 0;
  for (int x = 0; x < 40; ++x) {
    const uint8_t v = dst.at(x, 30);
    if (v > 20 && v < 235) ++greys;
    if (x > 0) TEST_ASSERT_TRUE(v >= dst.at(x - 1, 30));  // never goes back down
  }
  TEST_ASSERT_TRUE(greys >= 5);  // a ramp, ~1 source pixel wide
  for (int y = 0; y < 60; ++y) TEST_ASSERT_EQUAL(dst.at(5, 0), dst.at(5, y));  // columns don't change down
  // A shape that needs cropping: 2:3 into 3:5 cuts the sides, keeps the middle.
  Image wide(20, 30, 255);
  for (int y = 0; y < 30; ++y) wide.bytes[static_cast<size_t>(y) * 20 + 10] = 0;  // a line down the middle
  Image screen(48, 80, 7);
  fillCrop(wide.g, screen.g);
  TEST_ASSERT_TRUE(screen.at(24, 40) < 200 || screen.at(23, 40) < 200);  // still in the middle
  TEST_ASSERT_EQUAL(255, screen.at(0, 40));
}

void test_stretch_contrast() {
  Image img(100, 1);
  for (int i = 0; i < 100; ++i) img.bytes[i] = static_cast<uint8_t>(100 + i / 2);  // greys 100..149
  stretchContrast(img.g, 1);
  TEST_ASSERT_EQUAL(0, img.at(0, 0));
  TEST_ASSERT_EQUAL(255, img.at(99, 0));
  TEST_ASSERT_GREATER_THAN(100, img.at(50, 0));
  TEST_ASSERT_LESS_THAN(160, img.at(50, 0));
  Image flat(10, 10, 77);
  stretchContrast(flat.g, 1);
  TEST_ASSERT_EQUAL(77, flat.at(5, 5));  // nothing to stretch
}

void test_dither_greys() {
  Screen s;
  Image white(40, 40, 255), black(40, 40, 0), grey(40, 40, 128), dark(40, 40, 64);
  drawDithered(s.canvas, white.g, 0, 0);
  drawDithered(s.canvas, black.g, 50, 0);
  drawDithered(s.canvas, grey.g, 100, 0);
  drawDithered(s.canvas, dark.g, 150, 0);
  TEST_ASSERT_EQUAL(0, s.blackIn(0, 0, 40, 40));
  TEST_ASSERT_EQUAL(1600, s.blackIn(50, 0, 90, 40));
  const int half = s.blackIn(100, 0, 140, 40);
  TEST_ASSERT_INT_WITHIN(80, 800, half);           // ~half the dots
  TEST_ASSERT_INT_WITHIN(80, 1200, s.blackIn(150, 0, 190, 40));  // a quarter grey: ~3/4 black
  TEST_ASSERT_EQUAL(0, s.blackIn(40, 0, 50, 40));  // nothing outside the picture
}

void test_cover_file_round_trip() {
  Image img(kCoverWidth, kCoverHeight);
  for (size_t i = 0; i < img.bytes.size(); ++i) img.bytes[i] = static_cast<uint8_t>(i * 7);
  std::vector<uint8_t> file(coverFileSize(kCoverWidth, kCoverHeight));
  TEST_ASSERT_EQUAL(file.size(), encodeCoverFile(img.g, file.data()));
  GrayImage back;
  TEST_ASSERT_TRUE(decodeCoverFile(file.data(), file.size(), back));
  TEST_ASSERT_EQUAL(kCoverWidth, back.width);
  TEST_ASSERT_EQUAL(kCoverHeight, back.height);
  TEST_ASSERT_EQUAL_MEMORY(img.bytes.data(), back.pixels, img.bytes.size());
  // A changed byte, a cut file, a wrong name: all refused.
  file[100] ^= 1;
  TEST_ASSERT_FALSE(decodeCoverFile(file.data(), file.size(), back));
  file[100] ^= 1;
  TEST_ASSERT_FALSE(decodeCoverFile(file.data(), file.size() - 1, back));
  file[0] = 'X';
  TEST_ASSERT_FALSE(decodeCoverFile(file.data(), file.size(), back));
}

// Home's bits match what drawDithered puts on the screen, pixel for pixel.
void test_dither_to_bits_matches_drawing() {
  Image img(kHomeCoverWidth, kHomeCoverHeight);
  for (int y = 0; y < img.g.height; ++y)
    for (int x = 0; x < img.g.width; ++x) img.bytes[static_cast<size_t>(y) * img.g.width + x] = static_cast<uint8_t>(x * 3 + y);
  std::vector<uint8_t> bits(kHomeCoverBitsBytes, 0xAA);  // junk: must be cleared
  ditherToBits(img.g, bits.data());
  Screen s;
  drawDithered(s.canvas, img.g, 0, 0);
  const int rowBytes = (kHomeCoverWidth + 7) / 8;
  for (int y = 0; y < kHomeCoverHeight; ++y)
    for (int x = 0; x < kHomeCoverWidth; ++x) {
      const bool bit = (bits[y * rowBytes + x / 8] & (0x80 >> (x % 8))) != 0;
      TEST_ASSERT_EQUAL(s.canvas.isBlack(x, y), bit);
    }
  for (int y = 0; y < kHomeCoverHeight; ++y) TEST_ASSERT_EQUAL(0, bits[y * rowBytes + rowBytes - 1] & 0x0F);  // padding
}

void test_home_cover_file_round_trip() {
  std::vector<uint8_t> bits(kHomeCoverBitsBytes);
  for (size_t i = 0; i < bits.size(); ++i) bits[i] = static_cast<uint8_t>(i * 13);
  const Bitmap cover{kHomeCoverWidth, kHomeCoverHeight, bits.data()};
  std::vector<uint8_t> file(kHomeCoverFileMax);
  const size_t n = encodeCoverBits("Shadow Slave Vol3.epub", cover, file.data());
  char name[128];
  Bitmap back{};
  TEST_ASSERT_TRUE(decodeCoverBits(file.data(), n, kHomeCoverWidth, kHomeCoverHeight, name, sizeof(name), back));
  TEST_ASSERT_EQUAL_STRING("Shadow Slave Vol3.epub", name);
  TEST_ASSERT_EQUAL(kHomeCoverWidth, back.width);
  TEST_ASSERT_EQUAL(kHomeCoverHeight, back.height);
  TEST_ASSERT_EQUAL_MEMORY(bits.data(), back.bits, bits.size());
  // Damaged, cut, or a name too long for the caller's room: refused.
  file[40] ^= 1;
  TEST_ASSERT_FALSE(decodeCoverBits(file.data(), n, kHomeCoverWidth, kHomeCoverHeight, name, sizeof(name), back));
  file[40] ^= 1;
  TEST_ASSERT_FALSE(decodeCoverBits(file.data(), n - 1, kHomeCoverWidth, kHomeCoverHeight, name, sizeof(name), back));
  TEST_ASSERT_FALSE(decodeCoverBits(file.data(), n, kHomeCoverWidth, kHomeCoverHeight, name, 8, back));
  // The longest name fits the most room; longer names are cut to it.
  std::string longName(300, 'a');
  const size_t m = encodeCoverBits(longName.c_str(), cover, file.data());
  TEST_ASSERT_EQUAL(kHomeCoverFileMax, m);
  TEST_ASSERT_TRUE(decodeCoverBits(file.data(), m, kHomeCoverWidth, kHomeCoverHeight, name, sizeof(name), back));
  TEST_ASSERT_EQUAL(kCoverNameMax, strlen(name));
  // A Home-size file isn't taken as a sleep cover.
  TEST_ASSERT_FALSE(decodeCoverBits(file.data(), m, kSleepCoverWidth, kSleepCoverHeight, name, sizeof(name), back));
  TEST_ASSERT_EQUAL(48000u, coverBitsBytes(kSleepCoverWidth, kSleepCoverHeight));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_picture_headers);
  RUN_TEST(test_fill_crop_keeps_the_middle);
  RUN_TEST(test_fill_crop_enlarges_smoothly);
  RUN_TEST(test_stretch_contrast);
  RUN_TEST(test_dither_greys);
  RUN_TEST(test_cover_file_round_trip);
  RUN_TEST(test_dither_to_bits_matches_drawing);
  RUN_TEST(test_home_cover_file_round_trip);
  return UNITY_END();
}
