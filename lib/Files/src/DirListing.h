// DirListing: one folder's entries, sorted the way the Files screen shows them.
//
// The Files screen reads a folder once when you open it (see FileSource),
// adding each entry here; then sort() puts folders first and names A-Z,
// ignoring upper/lower case. Paging through it afterwards is instant.
//
// The entries live in memory the owner provides (main.cpp gives it PSRAM;
// tests give it a plain array), so this class never allocates. A folder with
// more entries than fit keeps the first ones read and counts the rest in
// skipped().
//
// Plain C++ only: builds and tests on the computer.

#pragma once

#include <cstddef>
#include <cstdint>

namespace tome {

struct DirEntry {
  static constexpr size_t kNameMax = 128;  // bytes, including the ending '\0'; longer names are cut
  char name[kNameMax];
  bool isDir;
  uint64_t size;  // bytes (files only)
};

class DirListing {
 public:
  DirListing(DirEntry* storage, int capacity) : entries_(storage), capacity_(capacity) {}

  void clear() {
    count_ = 0;
    skipped_ = 0;
  }

  // Add one entry. Returns false (and counts it as skipped) if the listing is full.
  bool add(const char* name, bool isDir, uint64_t size);

  // Folders first, then names A-Z ignoring case.
  void sort();

  // Drop every entry `keep` says no to, keeping the order (e.g. only the
  // .bmp files, for the picture picker).
  void keepOnly(bool (*keep)(const DirEntry&));

  int count() const { return count_; }
  int skipped() const { return skipped_; }
  int capacity() const { return capacity_; }
  const DirEntry& at(int i) const { return entries_[i]; }

 private:
  DirEntry* entries_;
  int capacity_;
  int count_ = 0;
  int skipped_ = 0;
};

// The order sort() uses: true if a comes before b.
bool listedBefore(const DirEntry& a, const DirEntry& b);

}  // namespace tome
