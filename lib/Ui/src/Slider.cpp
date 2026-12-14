#include "Slider.h"

namespace tome {

bool Slider::contains(int px, int py, int slack) const {
  return px >= x - slack && px < x + width + slack &&
         py >= y - slack && py < y + height + slack;
}

int Slider::valueAt(int px) const {
  if (width <= 1) return 0;
  // Left edge = 0, right edge (x + width - 1) = 100. Add half the divisor
  // before dividing so the result rounds to the nearest value.
  const int offset = px - x;
  const int span = width - 1;
  return clampPercent((offset * 100 + span / 2) / span);
}

int Slider::fillWidth(int value) const {
  return (clampPercent(value) * width + 50) / 100;
}

int clampPercent(int value) {
  if (value < 0) return 0;
  if (value > 100) return 100;
  return value;
}

int stepPercent(int value, bool up) {
  value = clampPercent(value);
  if (up) return clampPercent(value < 10 ? value + 1 : value + 5);
  return clampPercent(value <= 10 ? value - 1 : value - 5);
}

}  // namespace tome
