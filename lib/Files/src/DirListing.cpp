#include "DirListing.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace tome {

bool DirListing::add(const char* name, bool isDir, uint64_t size) {
  if (count_ >= capacity_) {
    ++skipped_;
    return false;
  }
  DirEntry& e = entries_[count_++];
  strncpy(e.name, name, DirEntry::kNameMax - 1);
  e.name[DirEntry::kNameMax - 1] = '\0';
  e.isDir = isDir;
  e.size = isDir ? 0 : size;
  return true;
}

bool listedBefore(const DirEntry& a, const DirEntry& b) {
  if (a.isDir != b.isDir) return a.isDir;  // folders first
  // Case-insensitive compare, byte by byte (non-ASCII bytes compare as they are).
  for (size_t i = 0;; ++i) {
    const int ca = std::tolower(static_cast<unsigned char>(a.name[i]));
    const int cb = std::tolower(static_cast<unsigned char>(b.name[i]));
    if (ca != cb) return ca < cb;
    if (ca == 0) return false;  // equal names
  }
}

void DirListing::keepOnly(bool (*keep)(const DirEntry&)) {
  int kept = 0;
  for (int i = 0; i < count_; ++i) {
    if (!keep(entries_[i])) continue;
    if (kept != i) entries_[kept] = entries_[i];
    ++kept;
  }
  count_ = kept;
}

void DirListing::sort() { std::sort(entries_, entries_ + count_, listedBefore); }

}  // namespace tome
