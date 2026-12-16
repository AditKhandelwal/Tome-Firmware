#include "Bookmarks.h"

#include <cstring>

#include "BookState.h"  // copyTitle: cut on a character boundary
#include "Crc32.h"

namespace tome {

namespace {
constexpr uint8_t kMagic[4] = {'T', 'B', 'M', '1'};

bool before(const Bookmark& a, const Bookmark& b) {
  return a.chapter != b.chapter ? a.chapter < b.chapter : a.position < b.position;
}
void put(uint8_t*& p, uint32_t v, int bytes) {
  for (int i = 0; i < bytes; ++i) *p++ = static_cast<uint8_t>(v >> (8 * i));
}
uint32_t get(const uint8_t*& p, int bytes) {
  uint32_t v = 0;
  for (int i = 0; i < bytes; ++i) v |= static_cast<uint32_t>(*p++) << (8 * i);
  return v;
}
void putText(uint8_t*& p, const char* text) {
  char cut[Bookmark::kTextMax + 1];
  copyTitle(text, cut, sizeof(cut));
  const size_t n = strlen(cut);
  *p++ = static_cast<uint8_t>(n);
  memcpy(p, cut, n);
  p += n;
}
bool getText(const uint8_t*& p, const uint8_t* end, char* out) {
  if (p >= end || *p > Bookmark::kTextMax || p + 1 + *p > end) return false;
  const size_t n = *p++;
  memcpy(out, p, n);
  out[n] = '\0';
  p += n;
  return true;
}
}  // namespace

bool Bookmarks::add(const Bookmark& mark) {
  if (count_ >= kMax) return false;
  int i = 0;
  while (i < count_ && before(items_[i], mark)) ++i;
  if (i < count_ && items_[i].chapter == mark.chapter && items_[i].position == mark.position) return false;
  for (int j = count_; j > i; --j) items_[j] = items_[j - 1];
  items_[i] = mark;
  ++count_;
  return true;
}

void Bookmarks::removeAt(int i) {
  if (i < 0 || i >= count_) return;
  for (int j = i + 1; j < count_; ++j) items_[j - 1] = items_[j];
  --count_;
}

bool Bookmarks::anyIn(int chapter, uint32_t start, uint32_t end) const {
  for (int i = 0; i < count_; ++i) {
    if (items_[i].chapter == chapter && items_[i].position >= start && items_[i].position < end) return true;
  }
  return false;
}

int Bookmarks::removeIn(int chapter, uint32_t start, uint32_t end) {
  int removed = 0;
  for (int i = count_ - 1; i >= 0; --i) {
    if (items_[i].chapter == chapter && items_[i].position >= start && items_[i].position < end) {
      removeAt(i);
      ++removed;
    }
  }
  return removed;
}

size_t encodeBookmarks(const Bookmarks& marks, uint8_t* out) {
  uint8_t* p = out;
  memcpy(p, kMagic, 4);
  p += 4;
  *p++ = static_cast<uint8_t>(marks.count());
  for (int i = 0; i < marks.count(); ++i) {
    const Bookmark& m = marks.at(i);
    put(p, m.chapter, 2);
    put(p, m.position, 4);
    put(p, m.created, 4);
    *p++ = m.percent;
    putText(p, m.chapterName);
    putText(p, m.snippet);
  }
  const uint32_t crc = crc32(out, static_cast<size_t>(p - out));
  put(p, crc, 4);
  return static_cast<size_t>(p - out);
}

bool decodeBookmarks(const uint8_t* data, size_t length, Bookmarks& out) {
  if (length < 4 + 1 + 4 || memcmp(data, kMagic, 4) != 0) return false;
  const uint8_t* crcAt = data + length - 4;
  if (get(crcAt, 4) != crc32(data, length - 4)) return false;
  const uint8_t* end = data + length - 4;
  const int count = data[4];
  if (count > Bookmarks::kMax) return false;
  // Two passes: check every record first, then fill `out`. (A whole
  // Bookmarks as a local copy is ~14 KB: more than loop()'s 8 KB stack,
  // which crashed the reader on opening a book with marks.)
  for (int pass = 0; pass < 2; ++pass) {
    if (pass == 1) out.clear();
    const uint8_t* p = data + 5;
    for (int i = 0; i < count; ++i) {
      if (end - p < 11) return false;  // (pass 0 only: pass 1 reads what pass 0 checked)
      Bookmark m;
      m.chapter = static_cast<uint16_t>(get(p, 2));
      m.position = get(p, 4);
      m.created = get(p, 4);
      m.percent = *p++;
      if (!getText(p, end, m.chapterName) || !getText(p, end, m.snippet)) return false;
      if (pass == 1) out.add(m);
    }
    if (p != end) return false;
  }
  return true;
}

}  // namespace tome
