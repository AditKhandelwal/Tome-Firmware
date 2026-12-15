#include "SettingsScreen.h"

#include <cstdio>

#include "ScreenIds.h"
#include "Widgets.h"
#include "fonts/NotoSans22Bold.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSans24Bold.h"
#include "fonts/NotoSerif32.h"

namespace tome {

namespace {

constexpr int kHeaderH = 40;  // section header ("POWER")
constexpr int kRowH = 64;
constexpr int kKey = 52;      // -/+ squares
constexpr int kValueW = 96;   // the value between them

// One line of the list, top to bottom.
struct Item {
  enum Kind { Header, Later, SleepAfter, DateTime, About, HomePicture, SleepPicture } kind;
  const char* label;
  const char* note;  // Later rows: when it comes
};

const Item kItems[] = {
    {Item::Header, "DISPLAY", nullptr},
    {Item::Later, "Full refresh every", "Phase 3"},
    {Item::Header, "PICTURES", nullptr},
    {Item::HomePicture, "Home picture", nullptr},
    {Item::SleepPicture, "Sleep picture", nullptr},
    {Item::Header, "POWER", nullptr},
    {Item::SleepAfter, "Sleep after", nullptr},
    {Item::Header, "SYSTEM", nullptr},
    {Item::DateTime, "Date and time", nullptr},
    {Item::About, "About", nullptr},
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

int rowTopOf(Item::Kind kind) {
  for (int i = 0; i < kItemCount; ++i) {
    if (kItems[i].kind == kind) return itemTop(i);
  }
  return 0;
}

int sleepRowTop() { return rowTopOf(Item::SleepAfter); }

}  // namespace

Rect SettingsScreen::sleepPlusArea() {
  return {480 - kMargin - kKey, sleepRowTop() + (kRowH - kKey) / 2, kKey, kKey};
}

Rect SettingsScreen::sleepMinusArea() {
  const Rect plus = sleepPlusArea();
  return {plus.x - kValueW - kKey, plus.y, kKey, kKey};
}

Rect SettingsScreen::dateTimeRowArea() { return {0, rowTopOf(Item::DateTime), 480, kRowH}; }
Rect SettingsScreen::aboutRowArea() { return {0, rowTopOf(Item::About), 480, kRowH}; }
Rect SettingsScreen::homePictureRowArea() { return {0, rowTopOf(Item::HomePicture), 480, kRowH}; }
Rect SettingsScreen::sleepPictureRowArea() { return {0, rowTopOf(Item::SleepPicture), 480, kRowH}; }

Response SettingsScreen::onEvent(const InputEvent& event) {
  if (event.type != EventType::Tap) return Response::nothing();
  if (dateTimeRowArea().contains(event.x, event.y)) return Response::open(screens::kDateTime);
  if (aboutRowArea().contains(event.x, event.y)) return Response::open(screens::kAbout);
  if (homePictureRowArea().contains(event.x, event.y)) return Response::open(screens::kHomePicker);
  if (sleepPictureRowArea().contains(event.x, event.y)) return Response::open(screens::kSleepPicker);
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
  drawTitle(canvas, "Settings", true);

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
      case Item::DateTime: {
        canvas.drawText(NotoSans24, kMargin, top + 41, item.label);
        char value[16] = "Not set >";
        if (status_.timeValid) {
          char time[8];
          formatTime12(status_.now, time, sizeof(time));
          snprintf(value, sizeof(value), "%s %s >", time, amPm(status_.now));
        }
        drawTextRight(canvas, NotoSans24Bold, right, top + 41, value);
        canvas.fillRect(kMargin, bottom - 2, canvas.width() - 2 * kMargin, 2);
        break;
      }
      case Item::About:
      case Item::HomePicture:
      case Item::SleepPicture:
        canvas.drawText(NotoSans24, kMargin, top + 41, item.label);
        drawTextRight(canvas, NotoSans24Bold, right, top + 41, ">");
        canvas.fillRect(kMargin, bottom - 2, canvas.width() - 2 * kMargin, 2);
        break;
    }
  }
}

}  // namespace tome
