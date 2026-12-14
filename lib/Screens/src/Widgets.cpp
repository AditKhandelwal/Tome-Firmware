#include "Widgets.h"

#include <cstdio>

#include "fonts/NotoSans22Bold.h"

namespace tome {

int drawTextCentered(Canvas& canvas, const Font& font, int centerX, int baselineY, const char* text) {
  const int width = Canvas::textWidth(font, text);
  canvas.drawText(font, centerX - width / 2, baselineY, text);
  return width;
}

int drawTextRight(Canvas& canvas, const Font& font, int rightX, int baselineY, const char* text) {
  const int width = Canvas::textWidth(font, text);
  canvas.drawText(font, rightX - width, baselineY, text);
  return width;
}

namespace {

// Lightning bolt, 7 x 10 pixels: '#' = flip this pixel.
constexpr int kBoltW = 7, kBoltH = 10;
const char* const kBolt[kBoltH] = {
    "....###",
    "...###.",
    "..###..",
    ".###...",
    "#######",
    "...###.",
    "..###..",
    ".###...",
    ".##....",
    "#......",
};

}  // namespace

void drawBatteryIcon(Canvas& canvas, int x, int y, int percent, bool charging) {
  constexpr int kBodyW = 30, kBodyH = kBatteryIconHeight, kBorder = 2;
  canvas.drawRect(x, y, kBodyW, kBodyH, kBorder);
  canvas.fillRect(x + kBodyW, y + 5, kBatteryIconWidth - kBodyW, kBodyH - 10);  // the tip
  if (percent > 100) percent = 100;
  // Inside the border with a 1 px white gap: 24 px of fill for 100%.
  constexpr int kInset = kBorder + 1;
  constexpr int kInnerW = kBodyW - 2 * kInset;
  if (percent > 0) {
    const int fill = (kInnerW * percent + 50) / 100;  // + 50: round to nearest, no floats
    canvas.fillRect(x + kInset, y + kInset, fill, kBodyH - 2 * kInset);
  }
  if (!charging) return;
  const int boltX = x + (kBodyW - kBoltW) / 2;
  const int boltY = y + (kBodyH - kBoltH) / 2;
  for (int row = 0; row < kBoltH; ++row) {
    for (int col = 0; col < kBoltW; ++col) {
      if (kBolt[row][col] != '#') continue;
      const int px = boltX + col, py = boltY + row;
      canvas.setPixel(px, py, !canvas.isBlack(px, py));  // flip
    }
  }
}

void drawStatusBar(Canvas& canvas, const SystemStatus& status, bool withTime, bool withLine) {
  using fonts::NotoSans22Bold;
  constexpr int kBaseline = 31;  // puts 22 px text in the middle of the 44 px bar
  const int right = canvas.width() - kMargin;

  char text[24];
  if (status.batteryPercent >= 0) {
    snprintf(text, sizeof(text), "%d%%", status.batteryPercent);
  } else {
    snprintf(text, sizeof(text), "--%%");
  }
  const int textW = drawTextRight(canvas, NotoSans22Bold, right, kBaseline, text);
  const int iconX = right - textW - 8 - kBatteryIconWidth;
  drawBatteryIcon(canvas, iconX, (kStatusBarHeight - kBatteryIconHeight) / 2, status.batteryPercent,
                  status.charging);

  if (withTime) {
    if (status.timeValid) {
      char time[8];
      formatTime12(status.now, time, sizeof(time));
      snprintf(text, sizeof(text), "%s %s", time, amPm(status.now));
    } else {
      snprintf(text, sizeof(text), "--:--");  // clock not set / lost power
    }
    canvas.drawText(NotoSans22Bold, kMargin, kBaseline, text);
  }

  if (withLine) canvas.fillRect(0, kStatusBarHeight - 2, canvas.width(), 2);
}

}  // namespace tome
