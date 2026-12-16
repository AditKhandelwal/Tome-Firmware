// Arena: hands out pieces of one block of memory, front to back, and frees
// them all at once (or back to a mark). No per-piece bookkeeping, no
// fragmentation: right for "everything about this book" that lives exactly
// as long as the book is open.
//
// Plain C++ only.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace tome {

class Arena {
 public:
  Arena() = default;
  Arena(uint8_t* memory, size_t bytes) : base_(memory), size_(bytes) {}

  // `bytes` bytes aligned to `align` (a power of 2), or nullptr if full.
  void* alloc(size_t bytes, size_t align = 4) {
    const uintptr_t start = reinterpret_cast<uintptr_t>(base_) + used_;
    const size_t pad = (align - (start & (align - 1))) & (align - 1);
    if (base_ == nullptr || used_ + pad + bytes > size_) return nullptr;
    used_ += pad;
    void* p = base_ + used_;
    used_ += bytes;
    return p;
  }

  // A '\0'-terminated copy of `length` bytes of `text`, or nullptr.
  char* copy(const char* text, size_t length) {
    char* p = static_cast<char*>(alloc(length + 1, 1));
    if (p != nullptr) {
      memcpy(p, text, length);
      p[length] = '\0';
    }
    return p;
  }

  size_t mark() const { return used_; }
  void release(size_t mark) { used_ = mark < used_ ? mark : used_; }
  void reset() { used_ = 0; }
  size_t used() const { return used_; }
  size_t size() const { return size_; }

 private:
  uint8_t* base_ = nullptr;
  size_t size_ = 0;
  size_t used_ = 0;
};

}  // namespace tome
