#include "QuickSettings.h"

#include <cstdio>

#include "ScreenIds.h"
#include "Slider.h"
#include "Widgets.h"
#include "art/QsClean.h"
#include "art/QsLight.h"
#include "art/QsSettings.h"
#include "art/QsSleep.h"
#include "fonts/NotoSans22Bold.h"
#include "fonts/NotoSans24Bold.h"

namespace tome {

namespace {

// Rows: a label line, then [-] bar [+]. Logical pixels.
constexpr int kLabelBaseline[2] = {80, 186};
constexpr int kRowTop[2] = {94, 200};
constexpr int kKey = 56;            // the -/+ squares
constexpr int kBarGap = 12;         // between a key and the bar
constexpr int kBarH = 40;
constexpr int kBarX = kMargin + kKey + kBarGap;                       // 92
constexpr int kBarW = 480 - 2 * (kMargin + kKey + kBarGap);           // 296
constexpr int kCellStart = 6;       // first cell's offset inside the bar
constexpr int kCellPitch = 29;      // cell width + gap
constexpr int kCellW = 26;
// Buttons: four across, 12 px from the sides, 8 px apart.
constexpr int kButtonsTop = 276;
constexpr int kButtonH = 104;
constexpr int kButtonGap = 8;
constexpr int kButtonW = (480 - 2 * 12 - 3 * kButtonGap) / 4;         // 108
constexpr int kBorder = 2;

const Bitmap* const kButtonIcons[QuickSettings::kButtonCount] = {
    &images::QsLight, &images::QsClean, &images::QsSleep, &images::QsSettings};

// How many cells to fill for a value: 1..10 cells for 1..100%, none for 0.
int cellsFor(int value) { return (value + 9) / 10; }

}  // namespace

Rect QuickSettings::minusArea(Row row) { return {kMargin, kRowTop[row], kKey, kKey}; }

Rect QuickSettings::plusArea(Row row) { return {480 - kMargin - kKey, kRowTop[row], kKey, kKey}; }

Rect QuickSettings::barArea(Row row) {
  return {kBarX, kRowTop[row] + (kKey - kBarH) / 2, kBarW, kBarH};
}

Rect QuickSettings::cellArea(Row row, int cell) {
  const Rect bar = barArea(row);
  return {bar.x + kCellStart + cell * kCellPitch, bar.y + 6, kCellW, kBarH - 12};
}

Rect QuickSettings::buttonArea(int index) {
  return {12 + index * (kButtonW + kButtonGap), kButtonsTop, kButtonW, kButtonH};
}

int QuickSettings::brightnessStep(int value, bool up) {
  const int v = stepPercent(value, up);
  return v < 1 ? 1 : v;  // 0% would look like "off": the Light button does that
}

int QuickSettings::warmthStep(int value, bool up) { return clampPercent(value + (up ? 10 : -10)); }

Response QuickSettings::onEvent(const InputEvent& event) {
  if (event.type == EventType::Swipe) {
    // Swipe up on the panel closes it; other swipes do nothing here.
    if (event.direction == SwipeDirection::Up && event.y < kPanelHeight) return Response::close();
    return Response::nothing();
  }
  if (event.type != EventType::Tap) return Response::nothing();
  const int x = event.x, y = event.y;
  if (y >= kPanelHeight) return Response::close();  // tapped the screen below

  if (minusArea(kBrightness).contains(x, y)) {
    light_.brightness = static_cast<uint8_t>(brightnessStep(light_.brightness, false));
    light_.on = true;
    return Response::redraw();
  }
  if (plusArea(kBrightness).contains(x, y)) {
    light_.brightness = static_cast<uint8_t>(brightnessStep(light_.brightness, true));
    light_.on = true;
    return Response::redraw();
  }
  if (minusArea(kWarmth).contains(x, y)) {
    light_.warmth = static_cast<uint8_t>(warmthStep(light_.warmth, false));
    return Response::redraw();
  }
  if (plusArea(kWarmth).contains(x, y)) {
    light_.warmth = static_cast<uint8_t>(warmthStep(light_.warmth, true));
    return Response::redraw();
  }
  // A tap on a bar jumps to the cell under the finger (anywhere in the bar
  // counts, so the small gaps between cells don't swallow taps).
  for (int r = kBrightness; r <= kWarmth; ++r) {
    const Rect bar = barArea(static_cast<Row>(r));
    if (!bar.contains(x, y)) continue;
    int cell = (x - bar.x - kCellStart) / kCellPitch;
    if (x < bar.x + kCellStart) cell = 0;
    if (cell >= kCells) cell = kCells - 1;
    const uint8_t value = static_cast<uint8_t>((cell + 1) * 10);
    if (r == kBrightness) {
      light_.brightness = value;
      light_.on = true;
    } else {
      light_.warmth = value;
    }
    return Response::redraw();
  }

  if (buttonArea(0).contains(x, y)) {
    light_.on = !light_.on;
    return Response::redraw();
  }
  if (buttonArea(1).contains(x, y)) return Response::clean();
  if (buttonArea(2).contains(x, y)) return Response::sleep();
  if (buttonArea(3).contains(x, y)) return Response::open(screens::kSettings);
  return Response::nothing();  // a gap inside the panel
}

void QuickSettings::draw(Canvas& canvas) {
  using namespace fonts;
  // Clear the panel's area only: the screen underneath stays below it.
  canvas.fillRect(0, 0, canvas.width(), kPanelHeight, false);
  drawStatusBar(canvas, status_, /*withTime=*/true, /*withLine=*/false);

  char text[32];
  if (light_.on) {
    snprintf(text, sizeof(text), "Brightness: %d%%", light_.brightness);
  } else {
    snprintf(text, sizeof(text), "Brightness: off");
  }
  canvas.drawText(NotoSans24Bold, kMargin, kLabelBaseline[kBrightness], text);
  if (light_.warmth == 0) {
    snprintf(text, sizeof(text), "Warmth: all cool");
  } else if (light_.warmth >= 100) {
    snprintf(text, sizeof(text), "Warmth: all warm");
  } else {
    snprintf(text, sizeof(text), "Warmth: %d%% warm", light_.warmth);
  }
  canvas.drawText(NotoSans24Bold, kMargin, kLabelBaseline[kWarmth], text);

  for (int r = kBrightness; r <= kWarmth; ++r) {
    const Row row = static_cast<Row>(r);
    // -/+ keys: a square with a bar (and a second bar for +) in the middle.
    const Rect minus = minusArea(row), plus = plusArea(row);
    canvas.drawRect(minus.x, minus.y, minus.w, minus.h, kBorder);
    canvas.drawRect(plus.x, plus.y, plus.w, plus.h, kBorder);
    canvas.fillRect(minus.x + 16, minus.y + 26, 24, 4);
    canvas.fillRect(plus.x + 16, plus.y + 26, 24, 4);
    canvas.fillRect(plus.x + 26, plus.y + 16, 4, 24);

    // The bar: filled cells up to the value, outlined cells after.
    const Rect bar = barArea(row);
    canvas.drawRect(bar.x, bar.y, bar.w, bar.h, kBorder);
    const int value = (row == kBrightness) ? (light_.on ? light_.brightness : 0) : light_.warmth;
    const int filled = cellsFor(value);
    for (int i = 0; i < kCells; ++i) {
      const Rect c = cellArea(row, i);
      if (i < filled) {
        canvas.fillRect(c.x, c.y, c.w, c.h);
      } else {
        canvas.drawRect(c.x, c.y, c.w, c.h, 1);
      }
    }
  }

  const char* labels[kButtonCount] = {light_.on ? "Light on" : "Light off", "Clean", "Sleep",
                                      "Settings"};
  for (int i = 0; i < kButtonCount; ++i) {
    const Rect b = buttonArea(i);
    const int mid = b.x + b.w / 2;
    canvas.drawRect(b.x, b.y, b.w, b.h, kBorder);
    canvas.drawBitmap(*kButtonIcons[i], mid - kButtonIcons[i]->width / 2, b.y + 18);
    drawTextCentered(canvas, NotoSans22Bold, mid, b.y + 86, labels[i]);
  }
  // Light on: the button is shown "pressed", white on black.
  if (light_.on) {
    const Rect b = buttonArea(0);
    canvas.invertRect(b.x, b.y, b.w, b.h);
  }

  // Grab handle and a thick bottom edge, so the panel reads as on top.
  canvas.fillRect(canvas.width() / 2 - 32, kPanelHeight - 26, 64, 6);
  canvas.fillRect(0, kPanelHeight - 4, canvas.width(), 4);
}

}  // namespace tome
