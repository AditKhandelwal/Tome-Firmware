// BookPager: moves through a book page by page, one section in memory at a
// time.
//
// - The current section (Sections.h, at most 36 KB) is read from the card in
//   one go into memory the caller gives (PSRAM on the device). Laying out
//   and drawing pages then never touch the card until the next section.
// - Page starts are recorded as they're reached going forward, so reading
//   forward never waits. A whole section is laid out only when it's needed:
//   going back into a section from its start, or opening at a saved place in
//   the middle of one.
// - Only byte positions are kept, so a saved position (position()) still
//   works after the font or size changes: open() again from it.
//
// Plain C++ only.

#pragma once

#include <cstddef>
#include <cstdint>

#include "ByteReader.h"
#include "GlyphCache.h"
#include "PageLayout.h"
#include "Sections.h"

namespace tome {

class BookPager {
 public:
  static constexpr size_t kMemoryBytes = kMaxSectionBytes + 1;  // a section + its ending 0
  static constexpr int kMaxPages = 1024;                       // per section

  BookPager(int width, int height) : layout_(width, height) {}

  // Memory for the current section: at least kMemoryBytes. Set once.
  void setMemory(uint8_t* memory, size_t capacity) {
    memory_ = memory;
    capacity_ = capacity;
  }

  // Paragraph first-line indent in px (see PageLayout). Set before open().
  void setParagraphIndent(int px) { layout_.setParagraphIndent(px); }
  // Line spacing and paragraph gap (PageLayout::setSpacing), and the text
  // area's size. Set before open(): the pages are counted again there.
  void setSpacing(int lineSpacingPercent, int paragraphGap) { layout_.setSpacing(lineSpacingPercent, paragraphGap); }
  void setSize(int width, int height) { layout_.setSize(width, height); }
  int lineStep() const { return glyphs_ != nullptr ? layout_.lineStep(*glyphs_) : 0; }

  // Opens `book` at the page holding byte `position`, measured in `glyphs`.
  // Returns false if the book couldn't be read.
  bool open(GlyphCache& glyphs, ByteReader& book, uint32_t position);
  bool isOpen() const { return book_ != nullptr; }

  // Turn a page. Return false at the end / start of the book, or on a read
  // error (then failed() is true).
  bool next();
  bool previous();

  const Page& page() const { return page_; }
  uint32_t position() const { return page_.start; }
  const TextSpan& text() const { return text_; }  // the section in memory (for drawing)
  bool failed() const { return failed_; }

  int section() const { return section_; }
  int sectionCount() const { return sectionCount_; }
  int pageInSection() const { return index_; }      // 0-based
  int pagesKnown() const { return count_; }         // page starts found so far
  bool sectionComplete() const { return complete_; }  // then pagesKnown() is the total

 private:
  bool loadSection(int k);
  bool discover(int page);  // make sure page `page` of this section is known
  void layoutCurrent();
  uint32_t textEnd() const { return text_.base + text_.length; }

  PageLayout layout_;
  GlyphCache* glyphs_ = nullptr;
  ByteReader* book_ = nullptr;
  uint8_t* memory_ = nullptr;
  size_t capacity_ = 0;

  TextSpan text_;
  Page page_;
  int section_ = 0;
  int sectionCount_ = 0;
  uint32_t starts_[kMaxPages];  // page starts in this section found so far
  int count_ = 0;
  int index_ = 0;
  bool complete_ = false;
  bool failed_ = false;
};

}  // namespace tome
