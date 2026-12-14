// Widgets: drawing pieces shared by several screens.
//
// Plain C++ only: draws into a Canvas, so it builds and tests on the computer.

#pragma once

#include "Canvas.h"
#include "Font.h"
#include "SystemStatus.h"

namespace tome {

// Height of the status bar at the top of every screen, in pixels.
constexpr int kStatusBarHeight = 44;

// Side margin used by every screen (the mockups' 24 px).
constexpr int kMargin = 24;

// The status bar: time on the left ("9:30 PM"; Home leaves it out because
// its big clock already shows it), battery on the right. `withLine` draws
// the 2 px line under it that other screens have and Home doesn't.
void drawStatusBar(Canvas& canvas, const SystemStatus& status, bool withTime, bool withLine);

// Text with its middle at centerX / its right end at rightX. Returns the
// width drawn.
int drawTextCentered(Canvas& canvas, const Font& font, int centerX, int baselineY, const char* text);
int drawTextRight(Canvas& canvas, const Font& font, int rightX, int baselineY, const char* text);

// Battery icon size: a 30 x 18 body plus a 3 px tip on the right.
constexpr int kBatteryIconWidth = 33;
constexpr int kBatteryIconHeight = 18;

// A battery outline with its top-left at (x, y), filled to `percent` (nothing
// filled if percent is -1, i.e. unknown). `charging` adds a lightning bolt in
// the middle, drawn by flipping pixels: black over the empty part, white over
// the filled part, so it shows at any charge level.
void drawBatteryIcon(Canvas& canvas, int x, int y, int percent, bool charging = false);

}  // namespace tome
