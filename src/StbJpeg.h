// StbJpeg: decoding a progressive JPEG with stb_image (device only; see
// src/third_party/stb/README.md). Standard JPEGs use the faster ROM decoder.

#pragma once

#include <cstddef>
#include <cstdint>

#include "CoverImage.h"

namespace tome {

// Decodes `data` to grey (out.pixels in PSRAM: free with heap_caps_free).
// Refuses a picture too big for the PSRAM free now. False on failure (logged).
bool decodeJpegWithStb(const uint8_t* data, size_t size, int width, int height, GrayImage& out);

}  // namespace tome
