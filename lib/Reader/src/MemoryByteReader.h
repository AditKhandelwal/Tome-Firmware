// MemoryByteReader: a ByteReader over bytes already in memory. An EPUB
// chapter, once unzipped and converted to marked text in PSRAM, is read by
// the pager and layout through this, exactly like a .txt file on the card.
//
// Plain C++ only.

#pragma once

#include <cstring>

#include "ByteReader.h"

namespace tome {

class MemoryByteReader : public ByteReader {
 public:
  MemoryByteReader() = default;
  MemoryByteReader(const uint8_t* bytes, uint32_t size) : bytes_(bytes), size_(size) {}
  void set(const uint8_t* bytes, uint32_t size) {
    bytes_ = bytes;
    size_ = size;
  }

  uint32_t size() const override { return size_; }
  size_t read(uint32_t offset, uint8_t* out, size_t count) override {
    if (bytes_ == nullptr || offset >= size_) return 0;
    const size_t n = count < size_ - offset ? count : size_ - offset;
    memcpy(out, bytes_ + offset, n);
    return n;
  }

 private:
  const uint8_t* bytes_ = nullptr;
  uint32_t size_ = 0;
};

}  // namespace tome
