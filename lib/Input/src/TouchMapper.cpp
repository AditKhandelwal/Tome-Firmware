#include "TouchMapper.h"

namespace tome {

namespace {

int clampInt(int value, int lo, int hi) { return value < lo ? lo : (value > hi ? hi : value); }

}  // namespace

TouchMapper::TouchMapper(int physicalWidth, int physicalHeight, Canvas::Rotation rotation,
                         bool mirrorX, bool mirrorY)
    : physicalWidth_(physicalWidth),
      physicalHeight_(physicalHeight),
      rotation_(rotation),
      mirrorX_(mirrorX),
      mirrorY_(mirrorY) {}

void TouchMapper::toLogical(float nx, float ny, int& x, int& y) const {
  if (mirrorX_) nx = 1.0f - nx;
  if (mirrorY_) ny = 1.0f - ny;

  // 0..1 -> physical pixel. nx = 1.0 would be one past the last pixel, so clamp.
  const int px = clampInt(static_cast<int>(nx * physicalWidth_), 0, physicalWidth_ - 1);
  const int py = clampInt(static_cast<int>(ny * physicalHeight_), 0, physicalHeight_ - 1);

  // Undo Canvas::locate(): it maps logical -> physical, this maps back.
  switch (rotation_) {
    case Canvas::Rotation::Landscape:
      x = px;
      y = py;
      break;
    case Canvas::Rotation::Portrait:
      // Canvas: px = W - 1 - y, py = x
      x = py;
      y = physicalWidth_ - 1 - px;
      break;
    case Canvas::Rotation::PortraitFlipped:
      // Canvas: px = y, py = H - 1 - x
      x = physicalHeight_ - 1 - py;
      y = px;
      break;
  }
}

SwipeDirection TouchMapper::swipeDirection(float nxStart, float nyStart, float nxEnd,
                                           float nyEnd) const {
  int x0, y0, x1, y1;
  toLogical(nxStart, nyStart, x0, y0);
  toLogical(nxEnd, nyEnd, x1, y1);
  const int dx = x1 - x0;
  const int dy = y1 - y0;
  const int absDx = dx < 0 ? -dx : dx;
  const int absDy = dy < 0 ? -dy : dy;
  if (absDx >= absDy) return dx < 0 ? SwipeDirection::Left : SwipeDirection::Right;
  return dy < 0 ? SwipeDirection::Up : SwipeDirection::Down;
}

}  // namespace tome
