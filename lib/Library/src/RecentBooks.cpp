#include "RecentBooks.h"

#include <cstring>

#include "BookState.h"
#include "Crc32.h"

namespace tome {

namespace {

constexpr uint8_t kMagic[4] = {'T', 'R', 'C', '1'};

}  // namespace

void RecentBooks::touch(const char* name) {
  // Where is it now? (count_ if not listed: then the last one may drop off.)
  int from = count_;
  for (int i = 0; i < count_; ++i) {
    if (strcmp(names_[i], name) == 0) {
      from = i;
      break;
    }
  }
  if (from == count_ && count_ < kMax) ++count_;
  if (from >= count_) from = count_ - 1;  // full: the oldest is overwritten
  // Shift the newer ones down one place, then put `name` first.
  for (int i = from; i > 0; --i) memcpy(names_[i], names_[i - 1], kNameMax);
  copyTitle(name, names_[0], kNameMax);
}

size_t RecentBooks::encode(uint8_t* out) const {
  uint8_t* p = out;
  memcpy(p, kMagic, 4);
  p += 4;
  *p++ = static_cast<uint8_t>(count_);
  for (int i = 0; i < count_; ++i) {
    const size_t n = strlen(names_[i]);
    *p++ = static_cast<uint8_t>(n);
    memcpy(p, names_[i], n);
    p += n;
  }
  const uint32_t crc = crc32(out, static_cast<size_t>(p - out));
  for (int i = 0; i < 4; ++i) *p++ = static_cast<uint8_t>(crc >> (8 * i));
  return static_cast<size_t>(p - out);
}

bool RecentBooks::decode(const uint8_t* data, size_t length) {
  count_ = 0;
  if (length < 4 + 1 + 4 || memcmp(data, kMagic, 4) != 0) return false;
  uint32_t stored = 0;
  for (int i = 0; i < 4; ++i) stored |= static_cast<uint32_t>(data[length - 4 + i]) << (8 * i);
  if (stored != crc32(data, length - 4)) return false;

  const int count = data[4];
  if (count > kMax) return false;
  size_t at = 5;
  for (int i = 0; i < count; ++i) {
    if (at >= length - 4) return false;
    const size_t n = data[at++];
    if (n >= kNameMax || at + n > length - 4) return false;
    memcpy(names_[i], data + at, n);
    names_[i][n] = '\0';
    at += n;
  }
  if (at != length - 4) return false;
  count_ = count;
  return true;
}

void libraryOrder(const DirListing& books, const RecentBooks& recent, int* order) {
  const int n = books.count();
  int placed = 0;
  // Small lists (20 recent x up to 1,000 books): a plain search is fine.
  // Static, not on the stack (the device's loop() has only 8 KB of stack).
  static bool used[1000];
  memset(used, 0, sizeof(used));
  for (int r = 0; r < recent.count(); ++r) {
    for (int i = 0; i < n && i < 1000; ++i) {
      if (!used[i] && strcmp(books.at(i).name, recent.at(r)) == 0) {
        order[placed++] = i;
        used[i] = true;
        break;
      }
    }
  }
  for (int i = 0; i < n; ++i) {
    if (i >= 1000 || !used[i]) order[placed++] = i;
  }
}

}  // namespace tome
