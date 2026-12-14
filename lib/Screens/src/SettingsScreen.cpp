#include "SettingsScreen.h"

#include "Widgets.h"
#include "fonts/NotoSans22Bold.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSans24Bold.h"
#include "fonts/NotoSerif32.h"

namespace tome {

namespace {

constexpr int kTitleBaseline = kStatusBarHeight + 56;
constexpr int kHeaderH = 40;  // section header ("POWER")
constexpr int kRowH = 64;
constexpr int kKey = 52;      // -/+ squares
constexpr int kValueW = 96;   // the value between them

// One line of the list, top to bottom.
struct Item {
  enum Kind { Header, Later, SleepAfter } kind;
  const char* label;
  const char* note;  // Later rows: when it comes
};

const Item kItems[] = {
    {Item::Header, "DISPLAY", nullptr},
    {Item::Later, "Full refresh every", "Phase 3"},
    {Item::Header, "PICTURES", nullptr},
    {Item::Later, "Home picture", "step 7"},
    {Item::Later, "While asleep, show", "step 6"},
    {Item::Header, "POWER", nullptr},
    {Item::SleepAfter, "Sleep after", nullptr},
    {Item::Header, "SYSTEM", nullptr},
    {Item::Later, "Date and time", "step 4b"},
    {Item::Later, "About", "step 4c"},
};
constexpr int kItemCount = sizeof(kItems) / sizeof(kItems[0]);
constexpr int kListTop = 116;

int itemHeight(const Item& item) { return item.kind == Item::Header ? kHeaderH : kRowH; }

// Top of item i.
int itemTop(int index) {
  int y = kListTop;
  for (int i = 0; i < index; ++i) y += itemHeight(kItems[i]);
  return y;
}

int sleepRowTop() {
  for (int i = 0; i < kItemCount; ++i) {
    if (kItems[i].kind == Item::SleepAfter) return itemTop(i);
  }
  return 0;
}

}  // namespace

Rect SettingsScreen::sleepPlusArea() {
  return {480 - kMargin - kKey, sleepRowTop() + (kRowH - kKey) / 2, kKey, kKey};
}

Rect SettingsScreen::sleepMinusArea() {
  const Rect plus = sleepPlusArea();
  return {plus.x - kValueW - kKey, plus.y, kKey, kKey};
}

Response SettingsScreen::onEvent(const InputEvent& event) {
  if (event.type != EventType::Tap) return Response::nothing();
  if (sleepMinusArea().contains(event.x, event.y) && settings_.sleepChoice > 0) {
    --settings_.sleepChoice;
    return Response::redraw();
  }
  if (sleepPlusArea().contains(event.x, event.y) && settings_.sleepChoice + 1 < Settings::kSleepChoices) {
    ++settings_.sleepChoice;
    return Response::redraw();
  }
  return Response::nothing();
}

void SettingsScreen::draw(Canvas& canvas) {
  using namespace fonts;
  canvas.clear();
  drawStatusBar(canvas, status_, /*withTime=*/true, /*withLine=*/true);
  canvas.drawText(NotoSerif32, kMargin, kTitleBaseline, "Settings");

  const int right = canvas.width() - kMargin;
  for (int i = 0; i < kItemCount; ++i) {
    const Item& item = kItems[i];
    const int top = itemTop(i);
    const int bottom = top + itemHeight(item);
    switch (item.kind) {
      case Item::Header:
        canvas.drawText(NotoSans22Bold, kMargin, bottom - 8, item.label);
        break;
      case Item::Later:
        canvas.drawText(NotoSans24, kMargin, top + 41, item.label);
        drawTextRight(canvas, NotoSans24, right, top + 41, item.note);
        canvas.drawDashedRect(kMargin, bottom - 2, canvas.width() - 2 * kMargin, 2, 2, 6);  // dashed line
        break;
      case Item::SleepAfter: {
        canvas.drawText(NotoSans24, kMargin, top + 41, item.label);
        const Rect minus = sleepMinusArea(), plus = sleepPlusArea();
        canvas.drawRect(minus.x, minus.y, minus.w, minus.h, 2);
        canvas.drawRect(plus.x, plus.y, plus.w, plus.h, 2);
        canvas.fillRect(minus.x + 14, minus.y + 24, 24, 4);  // -
        canvas.fillRect(plus.x + 14, plus.y + 24, 24, 4);    // +
        canvas.fillRect(plus.x + 24, plus.y + 14, 4, 24);
        char value[16];
        formatSleepChoice(settings_.sleepChoice, value, sizeof(value));
        drawTextCentered(canvas, NotoSans24Bold, minus.right() + kValueW / 2, top + 41, value);
        canvas.fillRect(kMargin, bottom - 2, canvas.width() - 2 * kMargin, 2);  // solid line
        break;
      }
    }
  }
}

}  // namespace tome
