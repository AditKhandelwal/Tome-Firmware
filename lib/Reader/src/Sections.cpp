#include "Sections.h"

namespace tome {

uint32_t sectionStart(ByteReader& book, int k) {
  if (k <= 0) return 0;
  const uint32_t size = book.size();
  const uint64_t mark = uint64_t{kSectionBytes} * static_cast<uint32_t>(k);
  if (mark >= size) return size;

  // Static, not on the stack: the device's loop() has only 8 KB of stack.
  // (Only ever used from one task at a time.)
  static uint8_t near[kSectionSearchBytes];
  const size_t got = book.read(static_cast<uint32_t>(mark), near, sizeof(near));
  // Just after the first line break (\n, \r\n or a lone \r).
  for (size_t i = 0; i < got; ++i) {
    if (near[i] == '\n') return static_cast<uint32_t>(mark + i + 1);
    if (near[i] == '\r') {
      const size_t after = (i + 1 < got && near[i + 1] == '\n') ? i + 2 : i + 1;
      return static_cast<uint32_t>(mark + after);
    }
  }
  // No line break nearby: the first byte that starts a character (UTF-8
  // follow-on bytes look like 10xxxxxx).
  for (size_t i = 0; i < got; ++i) {
    if ((near[i] & 0xC0) != 0x80) return static_cast<uint32_t>(mark + i);
  }
  return static_cast<uint32_t>(mark + got);
}

int sectionCount(ByteReader& book) {
  const uint32_t size = book.size();
  if (size == 0) return 0;
  int last = static_cast<int>((size - 1) / kSectionBytes);
  // The last mark's section may start past the end (its line break came
  // after the end of the file): then it doesn't exist.
  while (last > 0 && sectionStart(book, last) >= size) --last;
  return last + 1;
}

int sectionOf(ByteReader& book, uint32_t position) {
  const int count = sectionCount(book);
  if (count == 0) return 0;
  int k = static_cast<int>(position / kSectionBytes);
  if (k > count - 1) k = count - 1;
  // A section starts at or a little after its mark, so `position` may still
  // belong to the section before.
  while (k > 0 && sectionStart(book, k) > position) --k;
  return k;
}

}  // namespace tome
