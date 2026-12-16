// CoverImage: turning a book's cover picture into Tome's covers.
//
// A cover is kept as GREY (one byte per pixel, 0 = black, 255 = white) at the
// biggest size the Library shows, cached on the card. Each time it's drawn it
// is shrunk to the size wanted and dithered (Floyd-Steinberg) to black and
// white: shrinking a dithered picture would look bad, a grey one doesn't.
//
// Plain C++ only.

#pragma once

#include <cstddef>
#include <cstdint>

#include "Bitmap.h"
#include "Canvas.h"

namespace tome {

struct GrayImage {
  int width = 0;
  int height = 0;
  uint8_t* pixels = nullptr;  // width * height bytes, row by row
};

// The cached cover's size: the Featured page's big cover (2:3).
constexpr int kCoverWidth = 196;
constexpr int kCoverHeight = 294;

// What kind of picture `data` is, from its first bytes (and, for a JPEG, its
// headers): only BaselineJpeg can be decoded (the chip's ROM decoder).
enum class ImageFormat : uint8_t { Unknown, BaselineJpeg, ProgressiveJpeg, OtherJpeg, Png };
struct ImageInfo {
  ImageFormat kind = ImageFormat::Unknown;
  int width = 0;  // from the JPEG / PNG header; 0 if not found
  int height = 0;
};
ImageInfo readImageInfo(const uint8_t* data, size_t length);
const char* imageFormatName(ImageFormat kind);

// Shrinks (or stretches) `src` to fill `dst` (its width / height set, pixels
// given): scaled until both sides are covered, the overflow cut equally from
// both ends. Each pixel is the average of the source pixels it covers.
void fillCrop(const GrayImage& src, GrayImage& dst);

// Stretches the greys so the darkest `cutoffPercent` % of pixels become black
// and the lightest white: dark covers keep their detail once dithered.
void stretchContrast(GrayImage& image, int cutoffPercent = 1);

// Draws `image` at (x, y), dithered: only black pixels are set, so the canvas
// should be white there. `image` must be at most 480 pixels wide.
void drawDithered(Canvas& canvas, const GrayImage& image, int x, int y);

// Draws `cover` filling a w x h box at (x, y): shrunk into `scratch` (at
// least w * h bytes), then dithered. A 1 px frame goes around it.
void drawCover(Canvas& canvas, const GrayImage& cover, int x, int y, int w, int h, uint8_t* scratch);

// The cache file (/tome/.cache/<book id>.cover): "TCV1", width u16, height
// u16 (little-endian), the pixels, then a CRC-32 of everything before it.
size_t coverFileSize(int width, int height);
size_t encodeCoverFile(const GrayImage& image, uint8_t* out);  // out: coverFileSize bytes
// On success `out` points INTO `data` (no copy). False if damaged.
bool decodeCoverFile(const uint8_t* data, size_t length, GrayImage& out);

// --- Home's small cover ---
// The current book's cover, already shrunk and dithered, kept in the reader's
// flash so Home can draw it without mounting the card (~0.4 s).
constexpr int kHomeCoverWidth = 76;
constexpr int kHomeCoverHeight = 112;
constexpr size_t kHomeCoverBitsBytes = static_cast<size_t>((kHomeCoverWidth + 7) / 8) * kHomeCoverHeight;

// Dithers `image` into packed bits (a Bitmap's rows of (w + 7) / 8 bytes,
// 1 = black). `bits` needs that many bytes per row, for every row.
void ditherToBits(const GrayImage& image, uint8_t* bits);

// Its flash file: "THC1", the book's file name (length u8, then the bytes),
// width u16, height u16, the bits, then a CRC-32 of everything before it.
// The name says which book it belongs to: Home only draws it for that one.
constexpr size_t kHomeCoverNameMax = 127;
constexpr size_t kHomeCoverFileMax = 4 + 1 + kHomeCoverNameMax + 4 + kHomeCoverBitsBytes + 4;
size_t encodeHomeCover(const char* bookName, const Bitmap& cover, uint8_t* out);  // out: kHomeCoverFileMax
// `nameOut` gets the book's file name; `out.bits` points INTO `data`.
// False if damaged or not Home's size.
bool decodeHomeCover(const uint8_t* data, size_t length, char* nameOut, size_t nameSize, Bitmap& out);

}  // namespace tome
