#include "CoverMaker.h"

#include <Arduino.h>
#include <SDCardManager.h>
#include <esp_heap_caps.h>

#include <cstdio>
#include <cstring>

#include "SdSafeWrite.h"
#include "StbJpeg.h"
#include "esp32s3/rom/tjpgd.h"

namespace tome {

namespace {

constexpr char kCacheFolder[] = "/tome/.cache";
constexpr size_t kPoolBytes = 4096;  // TJpgDec needs ~3.1 KB with its 512-byte input buffer

void cachePath(const char* id, char* out, size_t size) { snprintf(out, size, "%s/%s.cover", kCacheFolder, id); }

// "<id>.nocover": the book has no cover we can use, so the Library doesn't
// try again every time it's opened (COVERTEST's remake still does).
void noCoverPath(const char* id, char* out, size_t size) {
  snprintf(out, size, "%s/%s.nocover", kCacheFolder, id);
}

void rememberNoCover(const char* id) {
  char marker[64];
  noCoverPath(id, marker, sizeof(marker));
  const uint8_t one = 1;
  if (sdMakeHiddenFolder(kCacheFolder)) sdWriteSafely(marker, &one, 1);
}

// What the decoder's two callbacks share: the JPEG in memory, and the grey
// picture being written.
struct Decode {
  const uint8_t* data;
  size_t size;
  size_t at;
  uint8_t* gray;
  int width;   // of the picture as decoded (after the 1/2^n shrink)
  int height;
};

// The decoder asks for the next `count` bytes (or to skip them: buffer null).
UINT readInput(JDEC* jd, BYTE* buffer, UINT count) {
  auto* d = static_cast<Decode*>(jd->device);
  const size_t left = d->size - d->at;
  if (count > left) count = static_cast<UINT>(left);
  if (buffer != nullptr) memcpy(buffer, d->data + d->at, count);
  d->at += count;
  return count;
}

// The decoder hands over one block of RGB pixels (3 bytes each): store grey.
UINT writeBlock(JDEC* jd, void* bitmap, JRECT* rect) {
  auto* d = static_cast<Decode*>(jd->device);
  const BYTE* rgb = static_cast<const BYTE*>(bitmap);
  for (int y = rect->top; y <= rect->bottom; ++y) {
    for (int x = rect->left; x <= rect->right; ++x, rgb += 3) {
      if (x >= d->width || y >= d->height) continue;  // a partial block at the edge
      // Luma (ITU-R BT.601), in 1/256ths: 0.299 R + 0.587 G + 0.114 B.
      d->gray[static_cast<size_t>(y) * d->width + x] = static_cast<uint8_t>((rgb[0] * 77 + rgb[1] * 150 + rgb[2] * 29) >> 8);
    }
  }
  return 1;  // go on
}

}  // namespace

const char* CoverMaker::describe(Result result) {
  switch (result) {
    case Result::Cached: return "cached";
    case Result::Made: return "made";
    case Result::NoCover: return "no cover";
    case Result::CantDecode: return "can't decode";
    default: return "failed";
  }
}

bool CoverMaker::allocate() {
  if (file_ == nullptr) {
    file_ = static_cast<uint8_t*>(heap_caps_malloc(coverFileSize(kCoverWidth, kCoverHeight), MALLOC_CAP_SPIRAM));
  }
  if (cover_ == nullptr) {
    cover_ = static_cast<uint8_t*>(heap_caps_malloc(static_cast<size_t>(kCoverWidth) * kCoverHeight, MALLOC_CAP_SPIRAM));
  }
  if (pool_ == nullptr) pool_ = static_cast<uint8_t*>(heap_caps_malloc(kPoolBytes, MALLOC_CAP_SPIRAM));
  return file_ != nullptr && cover_ != nullptr && pool_ != nullptr;
}

// Decodes a baseline JPEG to grey in a new PSRAM buffer (out.pixels: the
// caller frees it), shrunk by the decoder as much as the cover allows.
bool CoverMaker::decodeJpeg(const uint8_t* data, size_t size, int minW, int minH, GrayImage& out, int* scaleShift) {
  Decode d{data, size, 0, nullptr, 0, 0};
  JDEC jd;
  const JRESULT prepared = jd_prepare(&jd, readInput, pool_, kPoolBytes, &d);
  if (prepared != JDR_OK) {
    Serial.printf("COVER jpeg: prepare error %d\n", static_cast<int>(prepared));
    return false;
  }
  // The biggest shrink (1/2^n, n <= 3) that still covers minW x minH.
  int shift = 0;
  while (shift < 3 && (static_cast<int>(jd.width) >> (shift + 1)) >= minW &&
         (static_cast<int>(jd.height) >> (shift + 1)) >= minH) {
    ++shift;
  }
  d.width = (static_cast<int>(jd.width) + (1 << shift) - 1) >> shift;
  d.height = (static_cast<int>(jd.height) + (1 << shift) - 1) >> shift;
  d.gray = static_cast<uint8_t*>(heap_caps_malloc(static_cast<size_t>(d.width) * d.height, MALLOC_CAP_SPIRAM));
  if (d.gray == nullptr) {
    Serial.printf("COVER jpeg: no PSRAM for %dx%d\n", d.width, d.height);
    return false;
  }
  memset(d.gray, 255, static_cast<size_t>(d.width) * d.height);
  const JRESULT decoded = jd_decomp(&jd, writeBlock, static_cast<BYTE>(shift));
  if (decoded != JDR_OK) {
    Serial.printf("COVER jpeg: decode error %d\n", static_cast<int>(decoded));
    heap_caps_free(d.gray);
    return false;
  }
  out.width = d.width;
  out.height = d.height;
  out.pixels = d.gray;
  *scaleShift = shift;
  return true;
}

CoverMaker::Result CoverMaker::ensure(EpubBook& epub, const char* path, const char* id, bool remake) {
  char cache[64];
  cachePath(id, cache, sizeof(cache));
  SDCardManager& sd = SDCardManager::getInstance();
  sd.recoverWrittenFile(cache);
  if (!remake && sd.exists(cache)) return Result::Cached;
  char marker[64];
  noCoverPath(id, marker, sizeof(marker));
  if (!remake && sd.exists(marker)) return Result::NoCover;
  if (!allocate()) return Result::Failed;

  const uint32_t start = millis();
  uint8_t* picture = nullptr;
  size_t pictureSize = 0;
  if (!epub.readCover(path, &picture, &pictureSize)) {
    rememberNoCover(id);
    return Result::NoCover;
  }
  const uint32_t unzipped = millis();

  const ImageInfo info = readImageInfo(picture, pictureSize);
  GrayImage decoded;
  int shift = 0;
  const Result decodedAs = decodePicture(picture, pictureSize, kCoverWidth, kCoverHeight, decoded, &shift, id);
  heap_caps_free(picture);
  if (decodedAs == Result::CantDecode) rememberNoCover(id);
  if (decodedAs != Result::Made) return decodedAs;
  const uint32_t decodedAt = millis();

  GrayImage cover;
  cover.width = kCoverWidth;
  cover.height = kCoverHeight;
  cover.pixels = cover_;
  fillCrop(decoded, cover);
  heap_caps_free(decoded.pixels);
  stretchContrast(cover, 1);
  const uint32_t scaled = millis();

  if (!sdMakeHiddenFolder(kCacheFolder)) return Result::Failed;
  const size_t bytes = encodeCoverFile(cover, file_);
  const bool saved = sdWriteSafely(cache, file_, bytes);
  Serial.printf("COVER %s %s: %s %dx%d decoded at 1/%d (%dx%d); unzip %lu ms, decode %lu ms, scale %lu ms, "
                "save %lu ms\n",
                id, saved ? "made" : "NOT SAVED", imageFormatName(info.kind), info.width, info.height, 1 << shift,
                decoded.width,
                decoded.height, static_cast<unsigned long>(unzipped - start),
                static_cast<unsigned long>(decodedAt - unzipped), static_cast<unsigned long>(scaled - decodedAt),
                static_cast<unsigned long>(millis() - scaled));
  return saved ? Result::Made : Result::Failed;
}

CoverMaker::Result CoverMaker::decodePicture(const uint8_t* picture, size_t size, int minW, int minH,
                                             GrayImage& out, int* shift, const char* what) {
  const ImageInfo info = readImageInfo(picture, size);
  const bool baseline = info.kind == ImageFormat::BaselineJpeg;
  const bool progressive = info.kind == ImageFormat::ProgressiveJpeg;
  if (!baseline && !progressive) {
    Serial.printf("COVER %s: %s %dx%d: can't decode it\n", what, imageFormatName(info.kind), info.width, info.height);
    return Result::CantDecode;
  }
  // Standard JPEGs: the ROM decoder (shrinks while decoding, little memory).
  // Progressive: stb_image, at full size.
  *shift = 0;
  const bool ok = baseline ? decodeJpeg(picture, size, minW, minH, out, shift)
                           : decodeJpegWithStb(picture, size, info.width, info.height, out);
  return ok ? Result::Made : Result::Failed;
}

CoverMaker::Result CoverMaker::makeScreenCover(EpubBook& epub, const char* path, uint8_t* bits) {
  if (!allocate()) return Result::Failed;
  const uint32_t start = millis();
  uint8_t* picture = nullptr;
  size_t pictureSize = 0;
  if (!epub.readCover(path, &picture, &pictureSize)) return Result::NoCover;
  GrayImage decoded;
  int shift = 0;
  const Result decodedAs =
      decodePicture(picture, pictureSize, kSleepCoverWidth, kSleepCoverHeight, decoded, &shift, path);
  heap_caps_free(picture);
  if (decodedAs != Result::Made) return decodedAs;
  const uint32_t decodedAt = millis();

  GrayImage screen;
  screen.width = kSleepCoverWidth;
  screen.height = kSleepCoverHeight;
  screen.pixels = static_cast<uint8_t*>(
      heap_caps_malloc(static_cast<size_t>(kSleepCoverWidth) * kSleepCoverHeight, MALLOC_CAP_SPIRAM));
  if (screen.pixels == nullptr) {
    heap_caps_free(decoded.pixels);
    return Result::Failed;
  }
  fillCrop(decoded, screen);
  heap_caps_free(decoded.pixels);
  stretchContrast(screen, 1);
  ditherToBits(screen, bits);
  heap_caps_free(screen.pixels);
  Serial.printf("COVER screen %s: decoded %dx%d (1/%d); total %lu ms (decode %lu ms)\n", path, decoded.width,
                decoded.height, 1 << shift, static_cast<unsigned long>(millis() - start),
                static_cast<unsigned long>(decodedAt - start));
  return Result::Made;
}

bool CoverMaker::load(const char* id, GrayImage& out) {
  if (!allocate()) return false;
  char cache[64];
  cachePath(id, cache, sizeof(cache));
  SDCardManager& sd = SDCardManager::getInstance();
  sd.recoverWrittenFile(cache);
  FsFile f = sd.open(cache);
  if (!f) return false;
  const size_t room = coverFileSize(kCoverWidth, kCoverHeight);
  const int n = f.read(file_, room);
  f.close();
  return n > 0 && decodeCoverFile(file_, static_cast<size_t>(n), out);
}

}  // namespace tome
