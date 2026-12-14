// Slider: a horizontal bar that holds a value from 0 to 100.
//
// It only does the arithmetic: where a tap lands on the bar -> which value,
// and which value -> how much of the bar to fill. Drawing and the frontlight
// itself live elsewhere, so this builds and tests on the computer.

#pragma once

namespace tome {

struct Slider {
  int x = 0;       // left edge, logical pixels
  int y = 0;       // top edge
  int width = 0;
  int height = 0;

  // True if (px, py) is on the bar. `slack` grows the hit area on every side,
  // because fingers land ~20 px from where they aim on this screen.
  bool contains(int px, int py, int slack = 0) const;

  // The value 0..100 for a tap at horizontal position px. Taps past either
  // end count as 0 or 100.
  int valueAt(int px) const;

  // How many pixels of the bar to fill for `value` (clamped to 0..100).
  int fillWidth(int value) const;
};

// Clamp to 0..100.
int clampPercent(int value);

// The value one button press away. Steps of 1 below 10 (so the dim end, used
// at night, can be set exactly) and steps of 5 above it.
int stepPercent(int value, bool up);

}  // namespace tome
