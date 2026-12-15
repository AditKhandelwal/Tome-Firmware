// RecentBooks: the books opened most recently, newest first (up to 20), so
// the Library can list them first without reading every book's state file
// (CrossPoint keeps a recent.json for the same reason).
//
// Stored in /tome/.state/recent. Entries are file names in /tome/books.
// File format (version 1): "TRC1", count (1), then per entry a name length
// (1) and the name, then a CRC-32 of everything before it (4).
//
// Plain C++ only.

#pragma once

#include <cstddef>
#include <cstdint>

#include "DirListing.h"

namespace tome {

class RecentBooks {
 public:
  static constexpr int kMax = 20;
  static constexpr size_t kNameMax = DirEntry::kNameMax;  // including the '\0'
  static constexpr size_t kMaxBytes = 4 + 1 + kMax * (1 + kNameMax) + 4;

  int count() const { return count_; }
  const char* at(int i) const { return names_[i]; }

  // Puts `name` first (moving it up if it's already listed; the oldest drops
  // off when the list is full).
  void touch(const char* name);

  // Stored bytes. decode() leaves the list empty if they're damaged.
  size_t encode(uint8_t* out) const;
  bool decode(const uint8_t* data, size_t length);

 private:
  char names_[kMax][kNameMax] = {};
  int count_ = 0;
};

// The order the Library shows `books` in (an A-Z listing): books in `recent`
// first, newest first, then all the others A-Z. Fills `order` (one index into
// `books` per book; books.count() of them).
void libraryOrder(const DirListing& books, const RecentBooks& recent, int* order);

}  // namespace tome
