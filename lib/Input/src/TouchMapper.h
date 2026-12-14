// TouchMapper: turns FreeInk's touch positions into Tome's logical pixels.
//
// FreeInk reports a touch as (nx, ny), each 0..1, across the panel's physical
// landscape frame (800 x 480). Canvas draws in logical portrait pixels
// (480 x 800). TouchMapper undoes Canvas's rotation, so a tap lands on the
// pixel that was drawn under the finger.
//
// The touch layer might also be mirrored relative to the display (FreeInk
// lists this as unconfirmed on the X4 Pro); mirrorX / mirrorY fix that.
//
// Plain C++ only: builds and tests on the computer.

#pragma once

#include "Canvas.h"
#include "InputEvent.h"

namespace tome {

class TouchMapper {
 public:
  TouchMapper(int physicalWidth, int physicalHeight, Canvas::Rotation rotation,
              bool mirrorX = false, bool mirrorY = false);

  // (nx, ny) in 0..1 across the physical panel -> logical pixel (x, y).
  // Values outside 0..1 are clamped to the screen edge.
  void toLogical(float nx, float ny, int& x, int& y) const;

  // The direction of a swipe as the user sees it, from its physical start
  // and end positions. The larger of the horizontal and vertical movement wins.
  SwipeDirection swipeDirection(float nxStart, float nyStart, float nxEnd, float nyEnd) const;

 private:
  int physicalWidth_;
  int physicalHeight_;
  Canvas::Rotation rotation_;
  bool mirrorX_;
  bool mirrorY_;
};

}  // namespace tome
