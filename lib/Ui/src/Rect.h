// Rect: an area of the screen, for laying out a screen and testing taps.
//
// Plain C++ only.

#pragma once

namespace tome {

struct Rect {
  int x = 0;  // left edge, logical pixels
  int y = 0;  // top edge
  int w = 0;
  int h = 0;

  // True if (px, py) is inside. Right and bottom edges are outside, so two
  // rects side by side never both contain the same pixel.
  bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  int right() const { return x + w; }
  int bottom() const { return y + h; }
};

}  // namespace tome
