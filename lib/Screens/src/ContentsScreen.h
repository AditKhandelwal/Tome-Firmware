// ContentsScreen: the book's table of contents, from the reading menu.
//
//   < Contents
//   Shadow Slave                     (the book)
//   ---------------------------------
//     Volume I                       (a part)
//       Chapter 1 - Nightmare Begins (indented under it)
//   | Chapter 2 - ...                (the one you're in: a bar beside it)
//   ...
//   ---------------------------------
//   Swipe up for more            3 / 12
//
// - Opens on the page holding the entry you're reading in.
// - Tap an entry: the reader jumps there (its id inside the chapter, or the
//   chapter's start) and the page shows again. Entries that point nowhere
//   (a part heading alone) do nothing.
// - Swipe up / down: next / previous page. Back: the page, unchanged.
//
// Plain C++ only: tests on the computer with a fake ChapterSource.

#pragma once

#include "GlyphCache.h"
#include "ListLayout.h"
#include "ReadingScreen.h"
#include "Screen.h"
#include "SystemStatus.h"

namespace tome {

class ContentsScreen : public Screen {
 public:
  ContentsScreen(const SystemStatus& status, ReadingScreen& reader) : status_(status), reader_(reader) {}

  // The card font for the entries (any language); nullptr = built-in.
  void setGlyphs(GlyphCache* glyphs) { glyphs_ = glyphs; }

  void onEnter() override;
  Response onEvent(const InputEvent& event) override;
  bool hasBackButton() const override { return true; }
  void draw(Canvas& canvas) override;

  static ListLayout layout(int count);
  int page() const { return page_; }
  int current() const { return current_; }

 private:
  const SystemStatus& status_;
  ReadingScreen& reader_;
  GlyphCache* glyphs_ = nullptr;
  int page_ = 0;
  int current_ = -1;  // the entry being read in
};

}  // namespace tome
