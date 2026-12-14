// AppsScreen: every app as a tile, opened from Home's "Apps" shortcut.
//
// Layout (from the mockup's Apps artboard, 480 x 800): status bar, the title
// "Apps", then a grid of 3 columns x 2 rows of 133 x 136 tiles:
//   Flyleaf  Kioku     Files
//   Settings About*    Calendar*
// (* dashed "coming later" tiles: drawn, but a tap does nothing.)
//
// Plain C++ only: builds and tests on the computer.

#pragma once

#include "Rect.h"
#include "Screen.h"
#include "SystemStatus.h"

namespace tome {

class AppsScreen : public Screen {
 public:
  explicit AppsScreen(const SystemStatus& status) : status_(status) {}

  Response onEvent(const InputEvent& event) override;
  bool hasBackButton() const override { return true; }
  void draw(Canvas& canvas) override;

  // Tiles in reading order (left to right, then the next row).
  static constexpr int kTileCount = 6;
  static Rect tileArea(int index);

  // The screen a tap at (x, y) opens, or -1 if the tap hits nothing (a gap,
  // the title, or a "later" tile).
  static int targetAt(int x, int y);

 private:
  const SystemStatus& status_;  // owned by main.cpp; read when drawing
};

}  // namespace tome
