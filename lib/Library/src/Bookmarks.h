// Bookmarks: the marked places in one book, and how they're stored.
//
// A mark is a byte (the first byte of the page marked) in a chapter, like
// the reading place, so it survives font and size changes: the page that
// holds the byte is the marked page. Kept sorted by chapter, then byte.
//
// File (/tome/.state/<id>.marks), little-endian: "TBM1", count (1), then per
// mark: chapter u16, position u32, created u32, percent u8, name length u8 +
// name, snippet length u8 + snippet; then a CRC-32 of everything before it.
// A damaged file reads as no marks (never as wrong ones).
//
// Plain C++ only.

#pragma once

#include <cstddef>
#include <cstdint>

namespace tome {

struct Bookmark {
  static constexpr size_t kTextMax = 60;  // bytes of chapter name / snippet (cut on a character)
  uint16_t chapter = 0;
  uint32_t position = 0;  // byte in the chapter's text (.txt: in the file)
  uint32_t created = 0;   // seconds since 1970 (local), 0 = unknown
  uint8_t percent = 0;    // whole book, when marked
  char chapterName[kTextMax + 1] = "";
  char snippet[kTextMax + 1] = "";  // the page's first words
};

class Bookmarks {
 public:
  static constexpr int kMax = 100;

  int count() const { return count_; }
  const Bookmark& at(int i) const { return items_[i]; }
  void clear() { count_ = 0; }

  // Adds in order. False if full, or the same place is already marked.
  bool add(const Bookmark& mark);
  void removeAt(int i);
  // Marks in `chapter` with start <= position < end (a page): any? / remove all.
  bool anyIn(int chapter, uint32_t start, uint32_t end) const;
  int removeIn(int chapter, uint32_t start, uint32_t end);

 private:
  Bookmark items_[kMax];
  int count_ = 0;
};

constexpr size_t kBookmarksMaxBytes = 4 + 1 + Bookmarks::kMax * (2 + 4 + 4 + 1 + 2 * (1 + Bookmark::kTextMax)) + 4;
size_t encodeBookmarks(const Bookmarks& marks, uint8_t* out);  // out: kBookmarksMaxBytes
bool decodeBookmarks(const uint8_t* data, size_t length, Bookmarks& out);

}  // namespace tome
