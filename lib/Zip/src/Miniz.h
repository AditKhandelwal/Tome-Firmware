// Tome's view of miniz (third_party/miniz, MIT licence): only the
// decompressor (tinfl) and the CRC-32.
//
// Include this, never miniz.h directly, so every file sees the same settings.
//
// Why the renames: the ESP32-S3's ROM has an older miniz built in, and the
// chip's linker script assigns its addresses to these exact names
// (esp32s3.rom.ld: "tinfl_decompress = 0x40000828;"). Those assignments win
// over our own code, so without new names the reader would silently run the
// ROM version, whose memory layout differs: wrong output (FreeInk hit this).

#pragma once

#define MINIZ_NO_STDIO
#define MINIZ_NO_TIME
#define MINIZ_NO_DEFLATE_APIS
#define MINIZ_NO_ARCHIVE_APIS
#define MINIZ_NO_ARCHIVE_WRITING_APIS
#define MINIZ_NO_ZLIB_APIS
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES

#define tinfl_decompress tome_tinfl_decompress
#define tinfl_decompress_mem_to_mem tome_tinfl_decompress_mem_to_mem
#define tinfl_decompress_mem_to_heap tome_tinfl_decompress_mem_to_heap
#define tinfl_decompress_mem_to_callback tome_tinfl_decompress_mem_to_callback
#define tinfl_decompressor_alloc tome_tinfl_decompressor_alloc
#define tinfl_decompressor_free tome_tinfl_decompressor_free
#define mz_crc32 tome_mz_crc32
#define mz_adler32 tome_mz_adler32
#define mz_free tome_mz_free

// By relative path: ESP-IDF also ships a (ROM) miniz.h on the include path.
#include "../third_party/miniz/miniz.h"
