#include "CoverImage.h"

#include <cstring>

#include "Crc32.h"

namespace tome {

namespace {

uint16_t be16(const uint8_t* p) { return static_cast<uint16_t>(p[0] << 8 | p[1]); }
uint32_t be32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) << 24 | static_cast<uint32_t>(p[1]) << 16 | static_cast<uint32_t>(p[2]) << 8 | p[3];
}

// Walks a JPEG's markers up to the picture data, looking for its frame header
// (SOF): 0xC0 = baseline (what the ROM decodes), 0xC2 = progressive.
ImageInfo readJpeg(const uint8_t* data, size_t length) {
  ImageInfo info;
  info.kind = ImageFormat::OtherJpeg;
  size_t at = 2;
  while (at + 4 <= length) {
    if (data[at] != 0xFF) return info;  // lost: not a marker where one must be
    while (at < length && data[at] == 0xFF) ++at;  // fill bytes
    if (at >= length) return info;
    const uint8_t marker = data[at++];
    if (marker == 0xD8 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) continue;  // no length
    if (marker == 0xD9 || marker == 0xDA) return info;  // end, or picture data: no frame header found
    if (at + 2 > length) return info;
    const uint16_t segment = be16(data + at);
    const bool frame = marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC;
    if (frame && at + 7 <= length) {
      info.height = be16(data + at + 3);
      info.width = be16(data + at + 5);
      info.kind = marker == 0xC0 ? ImageFormat::BaselineJpeg
                  : marker == 0xC2 ? ImageFormat::ProgressiveJpeg
                                   : ImageFormat::OtherJpeg;
      return info;
    }
    at += segment;
  }
  return info;
}

}  // namespace

ImageInfo readImageInfo(const uint8_t* data, size_t length) {
  ImageInfo info;
  if (length >= 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF) return readJpeg(data, length);
  static const uint8_t kPng[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  if (length >= 24 && memcmp(data, kPng, 8) == 0) {
    info.kind = ImageFormat::Png;
    info.width = static_cast<int>(be32(data + 16));  // the IHDR chunk comes first
    info.height = static_cast<int>(be32(data + 20));
  }
  return info;
}

const char* imageFormatName(ImageFormat kind) {
  switch (kind) {
    case ImageFormat::BaselineJpeg: return "JPEG";
    case ImageFormat::ProgressiveJpeg: return "progressive JPEG";
    case ImageFormat::OtherJpeg: return "unusual JPEG";
    case ImageFormat::Png: return "PNG";
    default: return "unknown";
  }
}

void fillCrop(const GrayImage& src, GrayImage& dst) {
  if (src.width <= 0 || src.height <= 0 || dst.width <= 0 || dst.height <= 0) return;
  // The part of src that is used: the dst shape, as big as fits, centred.
  // Its size in src pixels: crop = dst * min(src.w / dst.w, src.h / dst.h).
  const bool widthLimits = static_cast<int64_t>(src.width) * dst.height <= static_cast<int64_t>(src.height) * dst.width;
  const int64_t cropW = widthLimits ? src.width : static_cast<int64_t>(src.height) * dst.width / dst.height;
  const int64_t cropH = widthLimits ? static_cast<int64_t>(src.width) * dst.height / dst.width : src.height;
  const int64_t left = (src.width - cropW) / 2;
  const int64_t top = (src.height - cropH) / 2;
  for (int y = 0; y < dst.height; ++y) {
    // The source rows this row covers: [y0, y1), at least one.
    const int y0 = static_cast<int>(top + cropH * y / dst.height);
    int y1 = static_cast<int>(top + cropH * (y + 1) / dst.height);
    if (y1 <= y0) y1 = y0 + 1;
    for (int x = 0; x < dst.width; ++x) {
      const int x0 = static_cast<int>(left + cropW * x / dst.width);
      int x1 = static_cast<int>(left + cropW * (x + 1) / dst.width);
      if (x1 <= x0) x1 = x0 + 1;
      uint32_t sum = 0;
      for (int sy = y0; sy < y1; ++sy) {
        const uint8_t* row = src.pixels + static_cast<size_t>(sy) * src.width;
        for (int sx = x0; sx < x1; ++sx) sum += row[sx];
      }
      dst.pixels[static_cast<size_t>(y) * dst.width + x] =
          static_cast<uint8_t>(sum / static_cast<uint32_t>((y1 - y0) * (x1 - x0)));
    }
  }
}

void stretchContrast(GrayImage& image, int cutoffPercent) {
  const size_t count = static_cast<size_t>(image.width) * image.height;
  if (count == 0) return;
  uint32_t histogram[256] = {};
  for (size_t i = 0; i < count; ++i) ++histogram[image.pixels[i]];
  const size_t cut = count * static_cast<size_t>(cutoffPercent) / 100;
  int low = 0, high = 255;
  for (size_t seen = 0; low < 255 && seen + histogram[low] <= cut; ++low) seen += histogram[low];
  for (size_t seen = 0; high > 0 && seen + histogram[high] <= cut; --high) seen += histogram[high];
  if (high <= low) return;  // one flat grey: nothing to stretch
  uint8_t map[256];
  for (int v = 0; v < 256; ++v) {
    const int s = v <= low ? 0 : v >= high ? 255 : (v - low) * 255 / (high - low);
    map[v] = static_cast<uint8_t>(s);
  }
  for (size_t i = 0; i < count; ++i) image.pixels[i] = map[image.pixels[i]];
}

void drawDithered(Canvas& canvas, const GrayImage& image, int x, int y) {
  constexpr int kMaxWidth = 480;
  if (image.width <= 0 || image.width > kMaxWidth) return;
  // The error still to place: this row and the next (+1 on each side so the
  // edges need no checks). Static: 2 KB, kept off loop()'s small stack.
  static int16_t rows[2][kMaxWidth + 2];
  memset(rows, 0, sizeof(rows));
  int16_t* here = rows[0];
  int16_t* next = rows[1];
  for (int row = 0; row < image.height; ++row) {
    const uint8_t* line = image.pixels + static_cast<size_t>(row) * image.width;
    for (int col = 0; col < image.width; ++col) {
      const int value = line[col] + here[col + 1];
      const bool black = value < 128;
      if (black) canvas.setPixel(x + col, y + row, true);
      const int error = value - (black ? 0 : 255);
      // Floyd-Steinberg: 7/16 right, 3/16 down-left, 5/16 down, 1/16 down-right.
      here[col + 2] = static_cast<int16_t>(here[col + 2] + error * 7 / 16);
      next[col] = static_cast<int16_t>(next[col] + error * 3 / 16);
      next[col + 1] = static_cast<int16_t>(next[col + 1] + error * 5 / 16);
      next[col + 2] = static_cast<int16_t>(next[col + 2] + error / 16);
    }
    int16_t* done = here;
    here = next;
    next = done;
    memset(next, 0, sizeof(rows[0]));
  }
}

void drawCover(Canvas& canvas, const GrayImage& cover, int x, int y, int w, int h, uint8_t* scratch) {
  GrayImage box;
  box.width = w;
  box.height = h;
  box.pixels = scratch;
  if (cover.width == w && cover.height == h) {
    box = cover;  // already the size: no copy
  } else {
    fillCrop(cover, box);
  }
  canvas.fillRect(x, y, w, h, false);
  drawDithered(canvas, box, x, y);
  canvas.drawRect(x - 1, y - 1, w + 2, h + 2, 1);
}

namespace {
constexpr uint8_t kMagic[4] = {'T', 'C', 'V', '1'};
constexpr size_t kHeader = 8;
}  // namespace

size_t coverFileSize(int width, int height) { return kHeader + static_cast<size_t>(width) * height + 4; }

size_t encodeCoverFile(const GrayImage& image, uint8_t* out) {
  memcpy(out, kMagic, 4);
  out[4] = static_cast<uint8_t>(image.width);
  out[5] = static_cast<uint8_t>(image.width >> 8);
  out[6] = static_cast<uint8_t>(image.height);
  out[7] = static_cast<uint8_t>(image.height >> 8);
  const size_t pixels = static_cast<size_t>(image.width) * image.height;
  memcpy(out + kHeader, image.pixels, pixels);
  const uint32_t crc = crc32(out, kHeader + pixels);
  uint8_t* p = out + kHeader + pixels;
  for (int i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>(crc >> (8 * i));
  return kHeader + pixels + 4;
}

bool decodeCoverFile(const uint8_t* data, size_t length, GrayImage& out) {
  if (length < kHeader + 4 || memcmp(data, kMagic, 4) != 0) return false;
  const int width = data[4] | data[5] << 8;
  const int height = data[6] | data[7] << 8;
  if (width <= 0 || height <= 0 || length != coverFileSize(width, height)) return false;
  const size_t body = length - 4;
  const uint32_t stored = static_cast<uint32_t>(data[body]) | static_cast<uint32_t>(data[body + 1]) << 8 |
                          static_cast<uint32_t>(data[body + 2]) << 16 | static_cast<uint32_t>(data[body + 3]) << 24;
  if (stored != crc32(data, body)) return false;
  out.width = width;
  out.height = height;
  out.pixels = const_cast<uint8_t*>(data + kHeader);
  return true;
}

}  // namespace tome
