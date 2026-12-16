// CoverMaker: the Library's covers, made once per book and cached on the
// card (device only).
//
//   EPUB -> its cover picture, unzipped into PSRAM (EpubBook::readCover)
//        -> decoded by the chip's ROM JPEG decoder (TJpgDec), already shrunk
//           1/2, 1/4 or 1/8 while decoding when the picture is big
//        -> filled + cropped to 196 x 294 grey, contrast stretched
//        -> /tome/.cache/<book id>.cover (CoverImage.h's file, CRC'd,
//           written tmp-then-replace)
// Drawing later reads that file (~58 KB) and dithers it at the size wanted.
//
// Standard (baseline) JPEGs use the ROM decoder; progressive JPEGs use
// stb_image (src/StbJpeg). PNGs and others get the drawn placeholder (logged).

#pragma once

#include <cstdint>

#include "CoverImage.h"
#include "EpubBook.h"

namespace tome {

class CoverMaker {
 public:
  enum class Result : uint8_t {
    Cached,      // already made
    Made,
    NoCover,     // the book has no cover picture (or it's not an EPUB)
    CantDecode,  // a picture we can't decode (progressive JPEG, PNG...)
    Failed,      // no memory, a damaged picture, or the card failed
  };
  static const char* describe(Result result);

  // Makes the cover of the EPUB at `path` (book `id`) unless it's cached.
  // `remake` = make it again anyway. Closes any book `epub` had open.
  Result ensure(EpubBook& epub, const char* path, const char* id, bool remake = false);

  // Reads the cached cover of book `id`. `out` points into memory reused by
  // the next load() or ensure(). False if there's none (or it's damaged).
  bool load(const char* id, GrayImage& out);

  // The sleep screen's cover: the EPUB's ORIGINAL cover picture decoded
  // again (sharper than the 196 x 294 cache), filled + cropped to 480 x 800,
  // dithered into `bits` (coverBitsBytes(480, 800) = 48 KB). ~1-1.5 s.
  // Uses ~1.5 MB of PSRAM for a moment. Closes any book `epub` had open.
  Result makeScreenCover(EpubBook& epub, const char* path, uint8_t* bits);

 private:
  bool allocate();
  // Decodes `picture` (any JPEG we can) to grey, at least minW x minH if it's
  // that big (the ROM decoder shrinks while decoding). out.pixels: free it.
  Result decodePicture(const uint8_t* picture, size_t size, int minW, int minH, GrayImage& out, int* shift,
                       const char* what);
  bool decodeJpeg(const uint8_t* data, size_t size, int minW, int minH, GrayImage& out, int* scaleShift);

  uint8_t* file_ = nullptr;   // one cover file (coverFileSize), PSRAM
  uint8_t* cover_ = nullptr;  // the 196 x 294 grey cover being made, PSRAM
  uint8_t* pool_ = nullptr;   // the JPEG decoder's work memory
};

}  // namespace tome
