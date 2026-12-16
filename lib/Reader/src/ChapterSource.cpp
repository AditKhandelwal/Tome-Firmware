#include "ChapterSource.h"

namespace tome {

int bookPercent(const ChapterSource& book, int chapter, uint32_t position, uint32_t chapterSize, bool lastPage) {
  const int count = book.chapterCount();
  if (count <= 0 || chapter < 0 || chapter >= count) return 0;
  if (lastPage && chapter == count - 1) return 100;
  uint64_t total = 0, before = 0;
  for (int i = 0; i < count; ++i) {
    total += book.chapterWeight(i);
    if (i < chapter) before += book.chapterWeight(i);
  }
  if (total == 0) return 0;
  // The part of this chapter already read, in weight units (the text is
  // shorter than the HTML, so scale by weight / text size).
  const uint64_t weight = book.chapterWeight(chapter);
  const uint64_t done = chapterSize == 0 ? 0 : weight * (position < chapterSize ? position : chapterSize) / chapterSize;
  const int pct = static_cast<int>((before + done) * 100 / total);
  return pct > 99 ? 99 : pct;  // 100 only on the very last page
}

}  // namespace tome
