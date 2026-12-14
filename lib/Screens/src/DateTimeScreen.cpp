#include "DateTimeScreen.h"

#include <cstdio>
#include <cstring>

#include "Widgets.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSans24Bold.h"
#include "fonts/NotoSerif32.h"

namespace tome {

namespace {

constexpr int kTitleBaseline = kStatusBarHeight + 56;
constexpr int kRowH = 72;
constexpr int kKey = 52;
constexpr int kValueW = 96;
constexpr int kKeysRight = 480 - kMargin;  // + key's right edge
// Row tops: Hour, Minute, (AM/PM), Day, Month, Year.
constexpr int kTopHour = 124;
constexpr int kTopMinute = kTopHour + kRowH;
constexpr int kTopAmPm = kTopMinute + kRowH;
constexpr int kTopDay = kTopAmPm + kRowH;
constexpr int kTopMonth = kTopDay + kRowH;
constexpr int kTopYear = kTopMonth + kRowH;
constexpr int kPreviewBaseline = kTopYear + kRowH + 40;
constexpr int kSaveTop = kPreviewBaseline + 28;
constexpr int kSaveH = 72;
constexpr int kMinYear = 2000, kMaxYear = 2099;

int rowTop(DateTimeScreen::Field f) {
  switch (f) {
    case DateTimeScreen::kHour: return kTopHour;
    case DateTimeScreen::kMinute: return kTopMinute;
    case DateTimeScreen::kDay: return kTopDay;
    case DateTimeScreen::kMonth: return kTopMonth;
    default: return kTopYear;
  }
}

// a + delta, wrapped into lo..hi.
int wrap(int a, int delta, int lo, int hi) {
  const int span = hi - lo + 1;
  return lo + ((a - lo + delta) % span + span) % span;
}

void clampDay(CivilTime& t) {
  const int last = daysInMonth(t.year, t.month);
  if (t.day > last) t.day = last;
}

const char* const kFieldLabels[DateTimeScreen::kFieldCount] = {"Hour", "Minute", "Day", "Month", "Year"};

}  // namespace

Rect DateTimeScreen::plusArea(Field f) {
  return {kKeysRight - kKey, rowTop(f) + (kRowH - kKey) / 2, kKey, kKey};
}

Rect DateTimeScreen::minusArea(Field f) {
  const Rect plus = plusArea(f);
  return {plus.x - kValueW - kKey, plus.y, kKey, kKey};
}

Rect DateTimeScreen::amArea() {
  const Rect minus = minusArea(kHour);
  const int w = (kKeysRight - minus.x) / 2;
  return {minus.x, kTopAmPm + (kRowH - kKey) / 2, w, kKey};
}

Rect DateTimeScreen::pmArea() {
  const Rect am = amArea();
  return {am.right(), am.y, kKeysRight - am.right(), kKey};
}

Rect DateTimeScreen::saveArea() { return {kMargin, kSaveTop, 480 - 2 * kMargin, kSaveH}; }

CivilTime DateTimeScreen::step(CivilTime t, Field f, bool up) {
  const int d = up ? 1 : -1;
  switch (f) {
    case kHour: {
      // Step on the 12-hour dial (12, 1, 2 ... 11) without changing AM/PM.
      const bool pm = t.hour >= 12;
      t.hour = wrap(t.hour % 12, d, 0, 11) + (pm ? 12 : 0);
      break;
    }
    case kMinute: t.minute = wrap(t.minute, d, 0, 59); break;
    case kDay: t.day = wrap(t.day, d, 1, daysInMonth(t.year, t.month)); break;
    case kMonth:
      t.month = wrap(t.month, d, 1, 12);
      clampDay(t);
      break;
    case kYear:
      t.year += d;
      if (t.year < kMinYear) t.year = kMinYear;
      if (t.year > kMaxYear) t.year = kMaxYear;
      clampDay(t);  // Feb 29 in a year that has none
      break;
    default: break;
  }
  return t;
}

CivilTime DateTimeScreen::setPm(CivilTime t, bool pm) {
  t.hour = t.hour % 12 + (pm ? 12 : 0);
  return t;
}

CivilTime DateTimeScreen::fallbackTime() {
  CivilTime t;
  t.year = 2026;
  t.month = 1;
  t.day = 1;
  t.hour = 12;
  return t;
}

void DateTimeScreen::onEnter() {
  draft_ = (status_.timeValid && isValid(status_.now)) ? status_.now : fallbackTime();
  draft_.second = 0;
}

Response DateTimeScreen::onEvent(const InputEvent& event) {
  if (event.type != EventType::Tap) return Response::nothing();
  const int x = event.x, y = event.y;
  for (int i = 0; i < kFieldCount; ++i) {
    const Field f = static_cast<Field>(i);
    if (minusArea(f).contains(x, y)) {
      draft_ = step(draft_, f, false);
      return Response::redraw();
    }
    if (plusArea(f).contains(x, y)) {
      draft_ = step(draft_, f, true);
      return Response::redraw();
    }
  }
  if (amArea().contains(x, y)) {
    draft_ = setPm(draft_, false);
    return Response::redraw();
  }
  if (pmArea().contains(x, y)) {
    draft_ = setPm(draft_, true);
    return Response::redraw();
  }
  if (saveArea().contains(x, y)) {
    request_.time = draft_;
    request_.time.second = 0;
    request_.pending = true;
    return Response::back();
  }
  return Response::nothing();
}

void DateTimeScreen::draw(Canvas& canvas) {
  using namespace fonts;
  canvas.clear();
  drawStatusBar(canvas, status_, /*withTime=*/true, /*withLine=*/true);
  canvas.drawText(NotoSerif32, kMargin, kTitleBaseline, "Date and time");

  char value[24];
  for (int i = 0; i < kFieldCount; ++i) {
    const Field f = static_cast<Field>(i);
    const Rect minus = minusArea(f), plus = plusArea(f);
    canvas.drawText(NotoSans24, kMargin, minus.y + 36, kFieldLabels[i]);
    canvas.drawRect(minus.x, minus.y, kKey, kKey, 2);
    canvas.drawRect(plus.x, plus.y, kKey, kKey, 2);
    canvas.fillRect(minus.x + 14, minus.y + 24, 24, 4);  // -
    canvas.fillRect(plus.x + 14, plus.y + 24, 24, 4);    // +
    canvas.fillRect(plus.x + 24, plus.y + 14, 4, 24);
    switch (f) {
      case kHour: snprintf(value, sizeof(value), "%d", draft_.hour % 12 == 0 ? 12 : draft_.hour % 12); break;
      case kMinute: snprintf(value, sizeof(value), "%02d", draft_.minute); break;
      case kDay: snprintf(value, sizeof(value), "%d", draft_.day); break;
      case kMonth: snprintf(value, sizeof(value), "%.3s", monthName(draft_.month)); break;  // "Dec"
      default: snprintf(value, sizeof(value), "%d", draft_.year); break;
    }
    drawTextCentered(canvas, NotoSans24Bold, minus.right() + kValueW / 2, minus.y + 36, value);
  }

  // AM | PM: one box split in two, the chosen half white on black.
  const Rect am = amArea(), pm = pmArea();
  canvas.drawRect(am.x, am.y, pm.right() - am.x, am.h, 2);
  canvas.fillRect(am.right() - 1, am.y, 2, am.h);  // the divider
  drawTextCentered(canvas, NotoSans24Bold, am.x + am.w / 2, am.y + 36, "AM");
  drawTextCentered(canvas, NotoSans24Bold, pm.x + pm.w / 2, pm.y + 36, "PM");
  const Rect& chosen = draft_.hour >= 12 ? pm : am;
  canvas.invertRect(chosen.x, chosen.y, chosen.w, chosen.h);

  // What Save will set, in words.
  char date[32], time[8], line[48];
  formatLongDate(draft_, date, sizeof(date));
  formatTime12(draft_, time, sizeof(time));
  snprintf(line, sizeof(line), "%s, %s %s", date, time, amPm(draft_));
  drawTextCentered(canvas, NotoSans24, canvas.width() / 2, kPreviewBaseline, line);

  const Rect save = saveArea();
  canvas.drawRect(save.x, save.y, save.w, save.h, 2);
  drawTextCentered(canvas, NotoSans24Bold, save.x + save.w / 2, save.y + 46, "Save");
  canvas.invertRect(save.x, save.y, save.w, save.h);  // the main action: black button
}

}  // namespace tome
