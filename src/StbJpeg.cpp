// The one place stb_image is compiled: its JPEG decoder only, with memory
// from PSRAM. stb_image v2.34, public domain / MIT, github.com/nothings/stb
// (src/third_party/stb/README.md).

#include "StbJpeg.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_MALLOC(size) heap_caps_malloc(size, MALLOC_CAP_SPIRAM)
#define STBI_REALLOC(p, size) heap_caps_realloc(p, size, MALLOC_CAP_SPIRAM)
#define STBI_FREE(p) heap_caps_free(p)
#define STB_IMAGE_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#include "third_party/stb/stb_image.h"
#pragma GCC diagnostic pop

namespace tome {

bool decodeJpegWithStb(const uint8_t* data, size_t size, int width, int height, GrayImage& out) {
  // A progressive JPEG is held whole while decoding: ~2 bytes per pixel per
  // colour plane (the planes share pixels at 4:2:0), plus the grey result.
  // Ask for 5 bytes a pixel to be safe.
  const size_t need = static_cast<size_t>(width) * height * 5;
  const size_t free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  if (width <= 0 || height <= 0 || need > free) {
    Serial.printf("COVER stb: %dx%d needs ~%u KB, %u KB PSRAM free: too big\n", width, height,
                  static_cast<unsigned>(need / 1024), static_cast<unsigned>(free / 1024));
    return false;
  }
  int w = 0, h = 0, channels = 0;
  stbi_uc* pixels = stbi_load_from_memory(data, static_cast<int>(size), &w, &h, &channels, 1);  // 1 = grey
  if (pixels == nullptr) {
    Serial.printf("COVER stb: %s\n", stbi_failure_reason());
    return false;
  }
  out.width = w;
  out.height = h;
  out.pixels = pixels;  // stbi_image_free = STBI_FREE = heap_caps_free
  return true;
}

}  // namespace tome
