// Tests for the Home screen, the placeholder screen and shared widgets.
// Run on the computer with: pio test -e native
//
// Set TOME_PREVIEW_DIR to a folder to also save what Home draws as
// home.pbm (a plain black-and-white image format), to check the layout
// before uploading.

#include <unity.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "AppsScreen.h"
#include "HomeScreen.h"
#include "PlaceholderScreen.h"
#include "ScreenIds.h"
#include "Widgets.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSans24Bold.h"

using tome::AppsScreen;
using tome::Canvas;
using tome::HomeScreen;
using tome::InputEvent;
using tome::Rect;
using tome::Response;
using tome::SystemStatus;
namespace screens = tome::screens;

namespace {

constexpr int kPhysW = 800;
constexpr int kPhysH = 480;
uint8_t buffer[kPhysW * kPhysH / 8];

Canvas portrait() { return Canvas(buffer, kPhysW, kPhysH, Canvas::Rotation::PortraitFlipped); }

SystemStatus monday930pm() {
  SystemStatus s;
  s.timeValid = true;
  s.now.year = 2026;
  s.now.month = 12;
  s.now.day = 14;
  s.now.hour = 21;
  s.now.minute = 30;
  s.batteryPercent = 87;
  return s;
}

SystemStatus charging() {
  SystemStatus s = monday930pm();
  s.batteryPercent = 64;
  s.charging = true;
  return s;
}

int middleX(const Rect& r) { return r.x + r.w / 2; }
int middleY(const Rect& r) { return r.y + r.h / 2; }

bool anyBlack(const Canvas& c, const Rect& r) {
  for (int y = r.y; y < r.bottom(); ++y)
    for (int x = r.x; x < r.right(); ++x)
      if (c.isBlack(x, y)) return true;
  return false;
}

void savePreview(const Canvas& c, const char* name) {
  const char* dir = std::getenv("TOME_PREVIEW_DIR");
  if (dir == nullptr) return;
  char path[512];
  snprintf(path, sizeof(path), "%s/%s", dir, name);
  FILE* f = fopen(path, "w");
  if (f == nullptr) return;
  fprintf(f, "P1\n%d %d\n", c.width(), c.height());  // PBM: 1 = black
  for (int y = 0; y < c.height(); ++y) {
    for (int x = 0; x < c.width(); ++x) fputc(c.isBlack(x, y) ? '1' : '0', f);
    fputc('\n', f);
  }
  fclose(f);
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_shortcuts_open_their_screens() {
  const int expected[] = {screens::kFiles, screens::kLibrary, screens::kKioku, screens::kSettings,
                          screens::kApps};
  for (int i = 0; i < HomeScreen::kShortcutCount; ++i) {
    const Rect a = HomeScreen::shortcutArea(i);
    TEST_ASSERT_EQUAL(expected[i], HomeScreen::targetAt(middleX(a), middleY(a)));
  }
}

void test_card_and_tiles() {
  const Rect card = HomeScreen::bookCardArea();
  TEST_ASSERT_EQUAL(screens::kLibrary, HomeScreen::targetAt(middleX(card), middleY(card)));
  const Rect kioku = HomeScreen::kiokuTileArea();
  TEST_ASSERT_EQUAL(screens::kKioku, HomeScreen::targetAt(middleX(kioku), middleY(kioku)));
  const Rect reading = HomeScreen::readingTileArea();
  TEST_ASSERT_EQUAL(-1, HomeScreen::targetAt(middleX(reading), middleY(reading)));  // Phase 6
  TEST_ASSERT_TRUE(reading.right() <= kioku.x);  // Reading left, Kioku right
}

void test_clock_and_empty_space_do_nothing() {
  TEST_ASSERT_EQUAL(-1, HomeScreen::targetAt(240, 100));  // the clock
  TEST_ASSERT_EQUAL(-1, HomeScreen::targetAt(240, 790));  // below the tiles
}

void test_tap_areas_fit_and_do_not_overlap() {
  Rect areas[HomeScreen::kShortcutCount + 3];
  int n = 0;
  for (int i = 0; i < HomeScreen::kShortcutCount; ++i) areas[n++] = HomeScreen::shortcutArea(i);
  areas[n++] = HomeScreen::bookCardArea();
  areas[n++] = HomeScreen::readingTileArea();
  areas[n++] = HomeScreen::kiokuTileArea();
  for (int i = 0; i < n; ++i) {
    TEST_ASSERT_TRUE(areas[i].x >= 0 && areas[i].right() <= 480);
    TEST_ASSERT_TRUE(areas[i].y >= tome::kStatusBarHeight && areas[i].bottom() <= 800);
    TEST_ASSERT_TRUE(areas[i].h >= 52);  // big enough for a finger
    for (int j = i + 1; j < n; ++j) {
      const bool apart = areas[i].right() <= areas[j].x || areas[j].right() <= areas[i].x ||
                         areas[i].bottom() <= areas[j].y || areas[j].bottom() <= areas[i].y;
      TEST_ASSERT_TRUE(apart);
    }
  }
}

void test_events_become_responses() {
  SystemStatus status = monday930pm();
  HomeScreen home(status);
  const Rect apps = HomeScreen::shortcutArea(4);
  const Response r = home.onEvent(InputEvent::tap(middleX(apps), middleY(apps)));
  TEST_ASSERT_EQUAL(Response::Kind::Open, r.kind);
  TEST_ASSERT_EQUAL(screens::kApps, r.target);
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, home.onEvent(InputEvent::tap(240, 100)).kind);
  TEST_ASSERT_EQUAL(Response::Kind::Nothing,
                    home.onEvent(InputEvent::press(tome::Button::Right)).kind);
}

void test_home_draws_clock_picture_and_status() {
  SystemStatus status = monday930pm();
  HomeScreen home(status);
  Canvas canvas = portrait();
  home.draw(canvas);
  TEST_ASSERT_TRUE(anyBlack(canvas, {0, 0, 480, tome::kStatusBarHeight}));  // battery
  TEST_ASSERT_TRUE(anyBlack(canvas, {0, 50, 480, 76}));    // clock digits
  TEST_ASSERT_TRUE(anyBlack(canvas, {24, 180, 432, 176}));  // picture
  TEST_ASSERT_FALSE(anyBlack(canvas, {0, 780, 480, 20}));   // a clean bottom margin
  savePreview(canvas, "home.pbm");
}

void test_home_without_clock_or_battery_still_draws() {
  SystemStatus status;  // time not set, battery unknown
  HomeScreen home(status);
  Canvas canvas = portrait();
  home.draw(canvas);
  TEST_ASSERT_TRUE(anyBlack(canvas, {0, 50, 480, 76}));  // the "--:--" bars
  savePreview(canvas, "home-no-clock.pbm");
}

void test_battery_icon_fill() {
  // Icon at (100, 100): border 2 px, then a 1 px gap, so the fill runs
  // x 103..126 (24 px at 100%) and y 103..114.
  Canvas canvas = portrait();
  canvas.clear();
  tome::drawBatteryIcon(canvas, 100, 100, 0);
  TEST_ASSERT_FALSE(canvas.isBlack(103, 108));  // inside, empty
  canvas.clear();
  tome::drawBatteryIcon(canvas, 100, 100, 100);
  TEST_ASSERT_TRUE(canvas.isBlack(103, 108));   // left end of the fill
  TEST_ASSERT_TRUE(canvas.isBlack(126, 108));   // right end of the fill
  TEST_ASSERT_FALSE(canvas.isBlack(127, 108));  // the white gap before the border
  canvas.clear();
  tome::drawBatteryIcon(canvas, 100, 100, 50);
  TEST_ASSERT_TRUE(canvas.isBlack(114, 108));   // 12 px filled: 103..114
  TEST_ASSERT_FALSE(canvas.isBlack(115, 108));
}

void test_charging_bolt_shows_at_any_level() {
  // The bolt's middle bar (row 4) crosses the icon's centre: x 111..117, y 108.
  Canvas canvas = portrait();
  canvas.clear();
  tome::drawBatteryIcon(canvas, 100, 100, 0, /*charging=*/true);
  TEST_ASSERT_TRUE(canvas.isBlack(114, 108));   // empty battery: black bolt
  canvas.clear();
  tome::drawBatteryIcon(canvas, 100, 100, 100, /*charging=*/true);
  TEST_ASSERT_FALSE(canvas.isBlack(114, 108));  // full battery: white bolt
  TEST_ASSERT_TRUE(canvas.isBlack(104, 108));   // fill around it is still there
}

void test_placeholder_ignores_taps() {
  SystemStatus status = monday930pm();
  tome::PlaceholderScreen files(status, "Files", "Coming in step 5");
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, files.onEvent(InputEvent::tap(240, 400)).kind);
  Canvas canvas = portrait();
  files.draw(canvas);
  TEST_ASSERT_TRUE(anyBlack(canvas, {0, 0, 200, tome::kStatusBarHeight}));  // time on the left
  savePreview(canvas, "placeholder.pbm");
  SystemStatus plugged = charging();
  tome::PlaceholderScreen settings(plugged, "Settings", "Coming in step 4");
  settings.draw(canvas);
  savePreview(canvas, "charging.pbm");
}

void test_apps_tiles_open_their_screens() {
  const int expected[] = {screens::kLibrary, screens::kKioku, screens::kFiles, screens::kSettings,
                          -1, -1};  // About and Calendar: later
  for (int i = 0; i < AppsScreen::kTileCount; ++i) {
    const Rect a = AppsScreen::tileArea(i);
    TEST_ASSERT_EQUAL(expected[i], AppsScreen::targetAt(middleX(a), middleY(a)));
  }
  TEST_ASSERT_EQUAL(-1, AppsScreen::targetAt(240, 80));   // the title
  TEST_ASSERT_EQUAL(-1, AppsScreen::targetAt(240, 600));  // empty space below the grid
}

void test_apps_tiles_fit_in_three_columns() {
  for (int i = 0; i < AppsScreen::kTileCount; ++i) {
    const Rect a = AppsScreen::tileArea(i);
    TEST_ASSERT_TRUE(a.x >= tome::kMargin && a.right() <= 480 - tome::kMargin);
    TEST_ASSERT_TRUE(a.y > tome::kStatusBarHeight + 56);  // below the title
    TEST_ASSERT_EQUAL(133, a.w);
    TEST_ASSERT_EQUAL(136, a.h);
  }
  TEST_ASSERT_EQUAL(AppsScreen::tileArea(0).y, AppsScreen::tileArea(2).y);  // one row
  TEST_ASSERT_TRUE(AppsScreen::tileArea(3).y > AppsScreen::tileArea(0).bottom());
  // Every label fits inside its tile, 2 px border and a little air included.
  const char* bold[] = {"Flyleaf", "Kioku", "Files", "Settings", "About", "Calendar"};
  for (const char* label : bold) TEST_ASSERT_TRUE(Canvas::textWidth(tome::fonts::NotoSans24Bold, label) <= 133 - 12);
  TEST_ASSERT_TRUE(Canvas::textWidth(tome::fonts::NotoSans24, "maybe") <= 133 - 12);
}

void test_apps_taps_become_responses() {
  SystemStatus status = monday930pm();
  AppsScreen apps(status);
  const Rect kioku = AppsScreen::tileArea(1);
  const Response r = apps.onEvent(InputEvent::tap(middleX(kioku), middleY(kioku)));
  TEST_ASSERT_EQUAL(Response::Kind::Open, r.kind);
  TEST_ASSERT_EQUAL(screens::kKioku, r.target);
  const Rect about = AppsScreen::tileArea(4);
  TEST_ASSERT_EQUAL(Response::Kind::Nothing,
                    apps.onEvent(InputEvent::tap(middleX(about), middleY(about))).kind);
  TEST_ASSERT_TRUE(apps.isMenu());  // Back gestures work here
}

void test_apps_draws_tiles() {
  SystemStatus status = monday930pm();
  AppsScreen apps(status);
  Canvas canvas = portrait();
  apps.draw(canvas);
  const Rect flyleaf = AppsScreen::tileArea(0);
  TEST_ASSERT_TRUE(canvas.isBlack(flyleaf.x, flyleaf.y));                  // solid border corner
  TEST_ASSERT_TRUE(canvas.isBlack(flyleaf.x + 20, flyleaf.y));             // solid all along
  const Rect about = AppsScreen::tileArea(4);
  TEST_ASSERT_TRUE(canvas.isBlack(about.x, about.y));                      // dashed: corner drawn
  TEST_ASSERT_FALSE(canvas.isBlack(about.x + 8, about.y));                 // dashed: first gap
  TEST_ASSERT_TRUE(anyBlack(canvas, {flyleaf.x + 40, flyleaf.y + 20, 64, 56}));  // icon
  savePreview(canvas, "apps.pbm");
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_shortcuts_open_their_screens);
  RUN_TEST(test_card_and_tiles);
  RUN_TEST(test_clock_and_empty_space_do_nothing);
  RUN_TEST(test_tap_areas_fit_and_do_not_overlap);
  RUN_TEST(test_events_become_responses);
  RUN_TEST(test_home_draws_clock_picture_and_status);
  RUN_TEST(test_home_without_clock_or_battery_still_draws);
  RUN_TEST(test_battery_icon_fill);
  RUN_TEST(test_charging_bolt_shows_at_any_level);
  RUN_TEST(test_placeholder_ignores_taps);
  RUN_TEST(test_apps_tiles_open_their_screens);
  RUN_TEST(test_apps_tiles_fit_in_three_columns);
  RUN_TEST(test_apps_taps_become_responses);
  RUN_TEST(test_apps_draws_tiles);
  return UNITY_END();
}
