// BookmarksScreen: the open book's bookmarks, from the reading menu.
//
//   < Bookmarks
//   [ Add this page ]                (or "Remove this page" on a marked page)
//   ---------------------------------
//   | Chapter 3 - The Ball      42%  X   (a bar: a mark on the page you're on)
//     "It was the best of times..."
//   ...
//   ---------------------------------
//   Swipe up for more            1 / 2
//
// - Tap a row: the reader jumps there and the page shows again.
// - Tap the X at a row's right: that mark is deleted (saved at once).
// - The button marks / unmarks the page you were reading, and stays here.
// - Opens on the page with the last mark at or before your place.
//
// Plain C++ only: the marks live in ReadingScreen (main.cpp gives it the
// book's list and saves it).

#pragma once

#include "GlyphCache.h"
#include "ListLayout.h"
#include "ReadingScreen.h"
#include "Screen.h"
#include "SystemStatus.h"

namespace tome {

class BookmarksScreen : public Screen {
 public:
  BookmarksScreen(const SystemStatus& status, ReadingScreen& reader) : status_(status), reader_(reader) {}

  // The card font for chapter names and snippets (any language).
  void setGlyphs(GlyphCache* glyphs) { glyphs_ = glyphs; }

  void onEnter() override;
  Response onEvent(const InputEvent& event) override;
  bool hasBackButton() const override { return true; }
  void draw(Canvas& canvas) override;

  static ListLayout layout(int count);
  struct Area {
    int x, y, w, h;
    bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  };
  static Area buttonArea();       // "Add / Remove this page"
  static constexpr int kDeleteW = 72;  // the X: the rightmost part of a row
  int page() const { return page_; }

 private:
  int count() const;
  bool onReadersPage(int i) const;

  const SystemStatus& status_;
  ReadingScreen& reader_;
  GlyphCache* glyphs_ = nullptr;
  int page_ = 0;
};

}  // namespace tome
