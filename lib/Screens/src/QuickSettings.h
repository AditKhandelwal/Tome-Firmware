// QuickSettings: the panel pulled down from the top edge, over any screen.
//
// Layout (from the mockup's Quick settings artboard, top 430 px of the screen):
//   status bar
//   Brightness: 10%       [-] [##........] [+]
//   Warmth: 50% warm      [-] [#####.....] [+]
//   [Light on] [Clean] [Sleep] [Settings]
//   grab handle, thick bottom line
// The screen underneath stays visible below it.
//
// It's an overlay (see Navigator): it gets every event while open.
//   - tap below the panel, or swipe up on it: close
//   - -/+ step brightness (1% below 10%, then 5%) and warmth (10%)
//   - tap a cell of a bar: jump to that level
//   - Light: on/off. Clean: full refresh. Sleep: sleep now. Settings: open it.
// Changing brightness turns the light on (you're asking to see it).
//
// Plain C++ only: builds and tests on the computer.

#pragma once

#include "LightSettings.h"
#include "Rect.h"
#include "Screen.h"
#include "SystemStatus.h"

namespace tome {

class QuickSettings : public Screen {
 public:
  QuickSettings(const SystemStatus& status, LightSettings& light) : status_(status), light_(light) {}

  Response onEvent(const InputEvent& event) override;
  void draw(Canvas& canvas) override;

  // Layout, exposed so tests can tap the middles.
  static constexpr int kPanelHeight = 430;
  static constexpr int kButtonCount = 4;  // 0 Light, 1 Clean, 2 Sleep, 3 Settings
  static constexpr int kCells = 10;
  enum Row { kBrightness = 0, kWarmth = 1 };
  static Rect minusArea(Row row);
  static Rect plusArea(Row row);
  static Rect barArea(Row row);
  static Rect cellArea(Row row, int cell);
  static Rect buttonArea(int index);

  // Brightness / warmth after one -/+ press.
  static int brightnessStep(int value, bool up);  // stays within 1..100
  static int warmthStep(int value, bool up);      // steps of 10, 0..100

 private:
  const SystemStatus& status_;
  LightSettings& light_;  // owned by main.cpp
};

}  // namespace tome
