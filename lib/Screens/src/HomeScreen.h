// HomeScreen: the dashboard Tome shows at boot, on wake and on the Home key.
//
// Layout (from the mockup, 480 x 800, top to bottom):
//   status bar (battery only) | big clock + AM/PM | date | home picture |
//   "continue reading" card | five shortcuts | Reading tile (left), Kioku tile (right)
//
// For now the book card and the tiles are placeholders: Flyleaf (Phase 3),
// Kioku (Phase 4) and the reading widget (Phase 6) don't exist yet.
//
// Plain C++ only: builds and tests on the computer.

#pragma once

#include "Bitmap.h"
#include "Bookshelf.h"
#include "GlyphCache.h"
#include "Rect.h"
#include "Screen.h"
#include "SystemStatus.h"

namespace tome {

class HomeScreen : public Screen {
 public:
  explicit HomeScreen(const SystemStatus& status) : status_(status) {}

  Response onEvent(const InputEvent& event) override;
  void draw(Canvas& canvas) override;

  // Tap areas, exposed so tests can tap their middles.
  static constexpr int kShortcutCount = 5;
  static Rect shortcutArea(int index);  // 0 Files, 1 Library, 2 Kioku, 3 Settings, 4 Apps
  static Rect bookCardArea();
  static Rect readingTileArea();
  static Rect kiokuTileArea();

  // The screen a tap at (x, y) opens, or -1 if the tap hits nothing. The
  // Continue reading card gives the Library here; onEvent opens the current
  // book in the reader instead when there is one.
  static int targetAt(int x, int y);

  // Where the Continue reading card gets the current book, and the screen
  // that reads it. Without a shelf the card always opens the Library.
  void setBookshelf(Bookshelf* shelf, ScreenId readerId) {
    shelf_ = shelf;
    readerId_ = readerId;
  }
  // The card font for the book's title (nullptr = built-in, English only).
  void setTitleGlyphs(GlyphCache* glyphs) { titleGlyphs_ = glyphs; }
  // The same font, smaller, for the chapter line under the title.
  void setChapterGlyphs(GlyphCache* glyphs) { chapterGlyphs_ = glyphs; }

  // The card's last line when there's a book (exposed for a width test).

  // The picture under the date (432 x 176): the one chosen in Settings, or
  // nullptr for the built-in one. The bits must stay alive (main.cpp keeps
  // them in PSRAM).
  void setPicture(const Bitmap* picture) { picture_ = picture; }
  // The built-in one (so the picker can preview it without a second copy).
  static const Bitmap& builtInPicture();

 private:
  static void drawProgress(Canvas& canvas, int x, int baselineY, int width, int percent);
  const SystemStatus& status_;  // owned by main.cpp; read when drawing
  const Bitmap* picture_ = nullptr;
  Bookshelf* shelf_ = nullptr;
  ScreenId readerId_ = 0;
  GlyphCache* titleGlyphs_ = nullptr;
  GlyphCache* chapterGlyphs_ = nullptr;
};

}  // namespace tome
