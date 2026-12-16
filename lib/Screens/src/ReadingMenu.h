// ReadingMenu: the panels that open over the page on a middle tap (like
// Kobo's reading menu). A panel drops from the top (time, battery, "<" back,
// the book's title and chapter) and one rises from the bottom (book progress,
// then a grid of options). The page text stays visible between them.
//
// It only draws and says what a tap meant; ReadingScreen owns it, opens and
// closes it, and gives it what to show.
//
// Plain C++ only.

#pragma once

#include "Canvas.h"
#include "GlyphCache.h"
#include "SystemStatus.h"

namespace tome {

class ReadingMenu {
 public:
  // What the menu shows; the strings must stay valid while it's drawn.
  struct Info {
    const char* title = "";
    const char* chapter = "";  // "" = no chapter line (.txt, or a page no contents entry names)
    int percent = 0;           // whole book, 0-100
  };

  // What a tap on the open menu means.
  enum class Action {
    None,   // on a panel, but on nothing that does anything (yet)
    Close,  // on the page between the panels
    Back,   // the "<" arrow: leave the book
  };

  // Card fonts for the title (26 px) and chapter (22 px), so any language
  // shows; nullptr = the built-in fonts (English only).
  void setFonts(GlyphCache* title, GlyphCache* small) {
    titleGlyphs_ = title;
    smallGlyphs_ = small;
  }

  // Panel edges. The top panel is shorter without a chapter line.
  static int topPanelBottom(bool hasChapter) { return hasChapter ? 140 : 108; }
  static constexpr int kBottomPanelTop = 800 - 212;

  // The option buttons in one row under the progress bar, icon over label:
  // Contents, Text, Bookmarks, Settings (not working yet).
  static constexpr int kButtonCount = 4;
  struct Area {
    int x, y, w, h;
    bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  };
  static Area buttonArea(int i);
  static Area backArea();

  void draw(Canvas& canvas, const SystemStatus& status, const Info& info) const;
  Action tap(int x, int y, bool hasChapter) const;

 private:
  GlyphCache* titleGlyphs_ = nullptr;
  GlyphCache* smallGlyphs_ = nullptr;
};

}  // namespace tome
