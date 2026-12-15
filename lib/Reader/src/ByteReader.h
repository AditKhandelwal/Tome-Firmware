// ByteReader: random access to the bytes of a book file.
//
// On the reader it's a file on the SD card; in tests it's a string in memory.
// The layout reads only the few KB it needs for one page, so a book is never
// loaded whole.
//
// Plain C++ only.

#pragma once

#include <cstddef>
#include <cstdint>

namespace tome {

class ByteReader {
 public:
  virtual ~ByteReader() = default;

  // Total size in bytes.
  virtual uint32_t size() const = 0;

  // Copies up to `count` bytes starting at `offset` into `out`; returns how
  // many were copied (fewer at the end of the file, 0 past it or on an error).
  virtual size_t read(uint32_t offset, uint8_t* out, size_t count) = 0;
};

}  // namespace tome
