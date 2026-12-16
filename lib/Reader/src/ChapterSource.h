// ChapterSource: a book made of chapters (an EPUB), one in memory at a time.
// The reading screen asks for the next or previous chapter when a page turn
// runs off the end or start of the current one.
//
// Plain C++ only.

#pragma once

#include "ByteReader.h"

namespace tome {

class ChapterSource {
 public:
  virtual ~ChapterSource() = default;
  virtual int chapterCount() const = 0;
  // Makes chapter i the one in memory and returns its text (valid until the
  // next call), or nullptr if it couldn't be read.
  virtual ByteReader* loadChapter(int i) = 0;
};

}  // namespace tome
