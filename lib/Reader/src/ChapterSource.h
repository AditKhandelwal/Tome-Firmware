// ChapterSource: a book made of chapters (an EPUB), one in memory at a time.
// The reading screen asks for the next or previous chapter when a page turn
// runs off the end or start of the current one.
//
// Plain C++ only.

#pragma once

#include "ByteReader.h"

namespace tome {

// One line of the book's table of contents.
struct ContentsEntry {
  const char* label = "";     // as the book names it
  int chapter = -1;           // which chapter it points into; -1 = nowhere (a part heading alone)
  const char* fragment = "";  // an id inside that chapter ("" = its start)
  int depth = 0;              // 0 = top level, 1 = inside a part, ...
};

class ChapterSource {
 public:
  virtual ~ChapterSource() = default;
  virtual int chapterCount() const = 0;
  // Makes chapter i the one in memory and returns its text (valid until the
  // next call), or nullptr if it couldn't be read.
  virtual ByteReader* loadChapter(int i) = 0;
  // How big chapter i is compared with the others (an EPUB: its HTML size),
  // known without loading it. Used for the whole-book %.
  virtual uint32_t chapterWeight(int i) const = 0;
  // The chapter's name from the book's contents, "" if it has none.
  virtual const char* chapterName(int) const { return ""; }

  // The table of contents (none by default).
  virtual int contentsCount() const { return 0; }
  virtual ContentsEntry contentsEntry(int) const { return {}; }
  // In the chapter loaded last: the byte where the element with id
  // `fragment` starts, or -1 if there's none ("" is the start: 0).
  virtual int32_t anchorOffset(const char* fragment) const { return fragment[0] == '\0' ? 0 : -1; }
};

// 0-100, how far through the whole book a page starting at byte `position`
// of chapter `chapter` is (`chapterSize` = that chapter's text size). Earlier
// chapters count by their weight; the current one by how much is read of it.
// `lastPage`: the page reaches the end of the chapter (the book's last page -> 100).
int bookPercent(const ChapterSource& book, int chapter, uint32_t position, uint32_t chapterSize, bool lastPage);

}  // namespace tome
