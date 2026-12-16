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
#include <string>
#include <vector>

#include "AboutScreen.h"
#include "AppsScreen.h"
#include "DateTimeScreen.h"
#include "FilesScreen.h"
#include "PicturePickerScreen.h"
#include "PictureKind.h"
#include "HomeScreen.h"
#include "LibraryScreen.h"
#include "PlaceholderScreen.h"
#include "QuickSettings.h"
#include "ScreenIds.h"
#include "Settings.h"
#include "SettingsScreen.h"
#include "Widgets.h"
#include "fonts/NotoSans22Bold.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSans24Bold.h"

using tome::AppsScreen;
using tome::Bookshelf;
using tome::Bitmap;
using tome::GrayImage;
using tome::kCoverHeight;
using tome::kCoverWidth;
using tome::LibraryScreen;
using tome::ListLayout;
using tome::SwipeDirection;
using tome::Canvas;
using tome::LightSettings;
using tome::QuickSettings;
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

void test_home_draws_the_chosen_picture() {
  SystemStatus status = monday930pm();
  HomeScreen home(status);
  Canvas canvas = portrait();
  // The built-in picture is a drawing: it has white in its middle somewhere.
  static uint8_t ink[tome::pictureBytes(tome::PictureKind::Home)];
  memset(ink, 0xFF, sizeof(ink));
  const tome::Bitmap allInk{432, 176, ink};
  home.setPicture(&allInk);
  home.draw(canvas);
  for (int y = 196; y < 196 + 176; y += 7)
    for (int x = 24; x < 24 + 432; x += 5) TEST_ASSERT_TRUE(canvas.isBlack(x, y));
  home.setPicture(nullptr);  // back to the built-in one
  home.draw(canvas);
  bool anyWhite = false;
  for (int y = 196; y < 196 + 176 && !anyWhite; ++y)
    for (int x = 24; x < 24 + 432 && !anyWhite; ++x) anyWhite = !canvas.isBlack(x, y);
  TEST_ASSERT_TRUE(anyWhite);
}

void test_card_and_tiles() {
  const Rect card = HomeScreen::bookCardArea();
  TEST_ASSERT_EQUAL(screens::kLibrary, HomeScreen::targetAt(middleX(card), middleY(card)));
  const Rect kioku = HomeScreen::kiokuTileArea();
  TEST_ASSERT_EQUAL(screens::kKioku, HomeScreen::targetAt(middleX(kioku), middleY(kioku)));
  const Rect reading = HomeScreen::readingTileArea();
  TEST_ASSERT_EQUAL(screens::kLibrary, HomeScreen::targetAt(middleX(reading), middleY(reading)));  // stats page in Phase 6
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

// --- Quick settings ---

Response tapMiddle(QuickSettings& qs, const Rect& r) {
  return qs.onEvent(InputEvent::tap(middleX(r), middleY(r)));
}

void test_qs_steps() {
  TEST_ASSERT_EQUAL(9, QuickSettings::brightnessStep(10, false));  // 1% steps at the dim end
  TEST_ASSERT_EQUAL(15, QuickSettings::brightnessStep(10, true));  // then 5%
  TEST_ASSERT_EQUAL(1, QuickSettings::brightnessStep(1, false));   // never 0: that's "off"
  TEST_ASSERT_EQUAL(100, QuickSettings::brightnessStep(100, true));
  TEST_ASSERT_EQUAL(60, QuickSettings::warmthStep(50, true));
  TEST_ASSERT_EQUAL(0, QuickSettings::warmthStep(0, false));
  TEST_ASSERT_EQUAL(100, QuickSettings::warmthStep(100, true));
}

void test_qs_keys_change_the_light() {
  SystemStatus status = monday930pm();
  LightSettings light;  // on, 10%, 50% warm
  QuickSettings qs(status, light);
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, tapMiddle(qs, QuickSettings::minusArea(QuickSettings::kBrightness)).kind);
  TEST_ASSERT_EQUAL(9, light.brightness);
  tapMiddle(qs, QuickSettings::plusArea(QuickSettings::kWarmth));
  TEST_ASSERT_EQUAL(60, light.warmth);
  light.on = false;
  tapMiddle(qs, QuickSettings::plusArea(QuickSettings::kBrightness));  // turns it back on
  TEST_ASSERT_TRUE(light.on);
  TEST_ASSERT_EQUAL(10, light.brightness);
}

void test_qs_bar_taps_jump_to_a_cell() {
  SystemStatus status = monday930pm();
  LightSettings light;
  QuickSettings qs(status, light);
  tapMiddle(qs, QuickSettings::cellArea(QuickSettings::kBrightness, 4));
  TEST_ASSERT_EQUAL(50, light.brightness);
  tapMiddle(qs, QuickSettings::cellArea(QuickSettings::kWarmth, 9));
  TEST_ASSERT_EQUAL(100, light.warmth);
  const Rect bar = QuickSettings::barArea(QuickSettings::kBrightness);
  qs.onEvent(InputEvent::tap(bar.x + 1, middleY(bar)));  // left end of the bar: first cell
  TEST_ASSERT_EQUAL(10, light.brightness);
  qs.onEvent(InputEvent::tap(bar.right() - 1, middleY(bar)));  // right end: last cell
  TEST_ASSERT_EQUAL(100, light.brightness);
}

void test_qs_buttons() {
  SystemStatus status = monday930pm();
  LightSettings light;
  QuickSettings qs(status, light);
  tapMiddle(qs, QuickSettings::buttonArea(0));
  TEST_ASSERT_FALSE(light.on);
  tapMiddle(qs, QuickSettings::buttonArea(0));
  TEST_ASSERT_TRUE(light.on);
  TEST_ASSERT_EQUAL(Response::Kind::Clean, tapMiddle(qs, QuickSettings::buttonArea(1)).kind);
  TEST_ASSERT_EQUAL(Response::Kind::Sleep, tapMiddle(qs, QuickSettings::buttonArea(2)).kind);
  const Response r = tapMiddle(qs, QuickSettings::buttonArea(3));
  TEST_ASSERT_EQUAL(Response::Kind::Open, r.kind);
  TEST_ASSERT_EQUAL(screens::kSettings, r.target);
}

void test_qs_closes_on_tap_below_or_swipe_up() {
  SystemStatus status = monday930pm();
  LightSettings light;
  QuickSettings qs(status, light);
  TEST_ASSERT_EQUAL(Response::Kind::Close,
                    qs.onEvent(InputEvent::tap(240, QuickSettings::kPanelHeight + 10)).kind);
  TEST_ASSERT_EQUAL(Response::Kind::Close,
                    qs.onEvent(InputEvent::swipe(tome::SwipeDirection::Up, 240, 300)).kind);
  // Swipe up that starts below the panel: not on the panel, so ignored.
  TEST_ASSERT_EQUAL(Response::Kind::Nothing,
                    qs.onEvent(InputEvent::swipe(tome::SwipeDirection::Up, 240, 600)).kind);
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, qs.onEvent(InputEvent::tap(240, 30)).kind);  // status bar
}

void test_qs_tap_areas_fit_and_do_not_overlap() {
  Rect areas[4 + 2 + QuickSettings::kButtonCount];
  int n = 0;
  for (int r = 0; r < 2; ++r) {
    const auto row = static_cast<QuickSettings::Row>(r);
    areas[n++] = QuickSettings::minusArea(row);
    areas[n++] = QuickSettings::barArea(row);
    areas[n++] = QuickSettings::plusArea(row);
  }
  for (int i = 0; i < QuickSettings::kButtonCount; ++i) areas[n++] = QuickSettings::buttonArea(i);
  for (int i = 0; i < n; ++i) {
    TEST_ASSERT_TRUE(areas[i].x >= 0 && areas[i].right() <= 480);
    TEST_ASSERT_TRUE(areas[i].y >= tome::kStatusBarHeight && areas[i].bottom() < QuickSettings::kPanelHeight);
    for (int j = i + 1; j < n; ++j) {
      const bool apart = areas[i].right() <= areas[j].x || areas[j].right() <= areas[i].x ||
                         areas[i].bottom() <= areas[j].y || areas[j].bottom() <= areas[i].y;
      TEST_ASSERT_TRUE(apart);
    }
  }
  // The last cell stays inside its bar.
  const Rect bar = QuickSettings::barArea(QuickSettings::kBrightness);
  TEST_ASSERT_TRUE(QuickSettings::cellArea(QuickSettings::kBrightness, 9).right() <= bar.right() - 2);
  // Button labels fit.
  const char* labels[] = {"Light off", "Settings"};
  for (const char* label : labels)
    TEST_ASSERT_TRUE(Canvas::textWidth(tome::fonts::NotoSans22Bold, label) <= QuickSettings::buttonArea(0).w - 8);
}

void test_qs_draws_over_home() {
  SystemStatus status = monday930pm();
  LightSettings light;
  HomeScreen home(status);
  QuickSettings qs(status, light);
  Canvas canvas = portrait();
  home.draw(canvas);
  qs.draw(canvas);
  const Rect lightButton = QuickSettings::buttonArea(0);
  TEST_ASSERT_TRUE(canvas.isBlack(lightButton.x + 4, lightButton.y + 4));    // "on": inverted
  const Rect clean = QuickSettings::buttonArea(1);
  TEST_ASSERT_FALSE(canvas.isBlack(clean.x + 4, clean.y + 4));               // normal
  TEST_ASSERT_TRUE(canvas.isBlack(240, QuickSettings::kPanelHeight - 1));    // bottom edge
  TEST_ASSERT_TRUE(anyBlack(canvas, {0, QuickSettings::kPanelHeight, 480, 800 - QuickSettings::kPanelHeight}));  // Home still below
  savePreview(canvas, "quick-settings.pbm");
  light.on = false;
  light.warmth = 0;
  qs.draw(canvas);
  savePreview(canvas, "quick-settings-off.pbm");
}

// --- Settings ---

void test_settings_defaults_and_sleep_choices() {
  tome::Settings s;
  TEST_ASSERT_EQUAL(5u * 60u * 1000u, s.sleepMs());  // 5 min
  TEST_ASSERT_TRUE(s.light.on);
  TEST_ASSERT_EQUAL(10, s.light.brightness);
  TEST_ASSERT_EQUAL(1, tome::Settings::sleepMinutes(0));
  TEST_ASSERT_EQUAL(0, tome::Settings::sleepMinutes(tome::Settings::kSleepChoices - 1));  // Never
  s.sleepChoice = tome::Settings::kSleepChoices - 1;
  TEST_ASSERT_EQUAL(0u, s.sleepMs());
  char text[16];
  tome::formatSleepChoice(0, text, sizeof(text));
  TEST_ASSERT_EQUAL_STRING("1 min", text);
  tome::formatSleepChoice(6, text, sizeof(text));
  TEST_ASSERT_EQUAL_STRING("Never", text);
}

void test_settings_sanitize_fixes_bad_values() {
  tome::Settings good;
  TEST_ASSERT_FALSE(tome::sanitize(good));  // defaults are fine
  tome::Settings bad;
  bad.light.brightness = 0;    // would look like "off"
  bad.light.warmth = 200;
  bad.sleepChoice = 99;
  TEST_ASSERT_TRUE(tome::sanitize(bad));
  TEST_ASSERT_EQUAL(10, bad.light.brightness);
  TEST_ASSERT_EQUAL(50, bad.light.warmth);
  TEST_ASSERT_EQUAL(tome::Settings::kDefaultSleepChoice, bad.sleepChoice);
  tome::Settings edge;
  edge.light.brightness = 1;
  edge.light.warmth = 0;
  edge.sleepChoice = 6;
  TEST_ASSERT_FALSE(tome::sanitize(edge));  // valid extremes are kept
}

void test_text_settings_lists_and_sanitize() {
  tome::TextSettings t;
  TEST_ASSERT_EQUAL(30, t.sizePx());  // the size before there was a choice
  TEST_ASSERT_EQUAL_STRING("Regular", t.weightName());
  TEST_ASSERT_EQUAL(400, t.fontWeight());
  TEST_ASSERT_EQUAL(50, t.cutPercent());
  TEST_ASSERT_EQUAL(22, tome::TextSettings::sizePx(0));
  TEST_ASSERT_EQUAL(48, tome::TextSettings::sizePx(tome::TextSettings::kSizeChoices - 1));
  t.weightChoice = 3;
  TEST_ASSERT_EQUAL_STRING("Bold", t.weightName());
  TEST_ASSERT_LESS_THAN(50, t.cutPercent());  // bolder = lower cut
  tome::Settings bad;
  bad.text.sizeChoice = 77;
  bad.text.weightChoice = 9;
  TEST_ASSERT_TRUE(tome::sanitize(bad));
  TEST_ASSERT_EQUAL(tome::TextSettings::kDefaultSize, bad.text.sizeChoice);
  TEST_ASSERT_EQUAL(tome::TextSettings::kDefaultWeight, bad.text.weightChoice);
  tome::Settings other;
  other.text.sizeChoice = 0;
  TEST_ASSERT_TRUE(other != tome::Settings{});  // a text change counts as a change (gets saved)
}

void test_settings_screen_sleep_keys() {
  SystemStatus status = monday930pm();
  tome::Settings settings;
  tome::SettingsScreen screen(status, settings);
  const Rect minus = tome::SettingsScreen::sleepMinusArea();
  const Rect plus = tome::SettingsScreen::sleepPlusArea();
  TEST_ASSERT_TRUE(minus.right() <= plus.x);
  TEST_ASSERT_TRUE(plus.right() <= 480 - tome::kMargin);
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, screen.onEvent(InputEvent::tap(middleX(plus), middleY(plus))).kind);
  TEST_ASSERT_EQUAL(3, settings.sleepChoice);  // 10 min
  for (int i = 0; i < 10; ++i) screen.onEvent(InputEvent::tap(middleX(plus), middleY(plus)));
  TEST_ASSERT_EQUAL(tome::Settings::kSleepChoices - 1, settings.sleepChoice);  // stops at Never
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, screen.onEvent(InputEvent::tap(middleX(plus), middleY(plus))).kind);
  for (int i = 0; i < 10; ++i) screen.onEvent(InputEvent::tap(middleX(minus), middleY(minus)));
  TEST_ASSERT_EQUAL(0, settings.sleepChoice);  // stops at 1 min
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, screen.onEvent(InputEvent::tap(240, 200)).kind);  // a later row
  TEST_ASSERT_TRUE(screen.isMenu());
}

void test_settings_screen_draws() {
  SystemStatus status = monday930pm();
  tome::Settings settings;
  tome::SettingsScreen screen(status, settings);
  Canvas canvas = portrait();
  screen.draw(canvas);
  const Rect plus = tome::SettingsScreen::sleepPlusArea();
  TEST_ASSERT_TRUE(canvas.isBlack(plus.x, plus.y));
  TEST_ASSERT_FALSE(anyBlack(canvas, {0, 780, 480, 20}));  // fits on one page
  savePreview(canvas, "settings.pbm");
}

// --- Date and time ---

using tome::CivilTime;
using tome::DateTimeScreen;

CivilTime at(int y, int mo, int d, int h, int mi) {
  CivilTime t;
  t.year = y; t.month = mo; t.day = d; t.hour = h; t.minute = mi;
  return t;
}

void test_datetime_steps_wrap() {
  CivilTime t = DateTimeScreen::step(at(2026, 12, 14, 21, 59), DateTimeScreen::kMinute, true);
  TEST_ASSERT_EQUAL(0, t.minute);
  TEST_ASSERT_EQUAL(21, t.hour);  // minute wrap doesn't carry into the hour
  t = DateTimeScreen::step(at(2026, 12, 14, 21, 0), DateTimeScreen::kMinute, false);
  TEST_ASSERT_EQUAL(59, t.minute);
  t = DateTimeScreen::step(at(2026, 12, 14, 12, 0), DateTimeScreen::kMonth, true);
  TEST_ASSERT_EQUAL(1, t.month);  // Dec -> Jan
  TEST_ASSERT_EQUAL(2026, t.year);
  t = DateTimeScreen::step(at(2026, 12, 31, 12, 0), DateTimeScreen::kDay, true);
  TEST_ASSERT_EQUAL(1, t.day);
  t = DateTimeScreen::step(at(2026, 2, 1, 12, 0), DateTimeScreen::kDay, false);
  TEST_ASSERT_EQUAL(28, t.day);   // wraps to the month's last day
}

void test_datetime_hour_stays_in_am_or_pm() {
  CivilTime t = DateTimeScreen::step(at(2026, 1, 1, 11, 0), DateTimeScreen::kHour, true);
  TEST_ASSERT_EQUAL(0, t.hour);   // 11 AM -> 12 AM, still AM
  t = DateTimeScreen::step(at(2026, 1, 1, 12, 0), DateTimeScreen::kHour, true);
  TEST_ASSERT_EQUAL(13, t.hour);  // 12 PM -> 1 PM
  t = DateTimeScreen::step(at(2026, 1, 1, 12, 0), DateTimeScreen::kHour, false);
  TEST_ASSERT_EQUAL(23, t.hour);  // 12 PM -> 11 PM
  TEST_ASSERT_EQUAL(21, DateTimeScreen::setPm(at(2026, 1, 1, 9, 0), true).hour);
  TEST_ASSERT_EQUAL(9, DateTimeScreen::setPm(at(2026, 1, 1, 21, 0), false).hour);
  TEST_ASSERT_EQUAL(12, DateTimeScreen::setPm(at(2026, 1, 1, 0, 0), true).hour);  // 12 AM -> 12 PM
}

void test_datetime_day_kept_within_month() {
  CivilTime t = DateTimeScreen::step(at(2026, 1, 31, 12, 0), DateTimeScreen::kMonth, true);
  TEST_ASSERT_EQUAL(2, t.month);
  TEST_ASSERT_EQUAL(28, t.day);
  t = DateTimeScreen::step(at(2028, 2, 29, 12, 0), DateTimeScreen::kYear, true);
  TEST_ASSERT_EQUAL(28, t.day);   // 2029 has no Feb 29
  t = DateTimeScreen::step(at(2099, 1, 1, 12, 0), DateTimeScreen::kYear, true);
  TEST_ASSERT_EQUAL(2099, t.year);  // the chip's limit
  t = DateTimeScreen::step(at(2000, 1, 1, 12, 0), DateTimeScreen::kYear, false);
  TEST_ASSERT_EQUAL(2000, t.year);
}

void test_datetime_save_asks_main_and_goes_back() {
  SystemStatus status = monday930pm();
  tome::ClockSetRequest request;
  DateTimeScreen page(status, request);
  page.onEnter();  // starts from the current time
  TEST_ASSERT_EQUAL(21, page.draft().hour);
  const Rect plus = DateTimeScreen::plusArea(DateTimeScreen::kMinute);
  page.onEvent(InputEvent::tap(middleX(plus), middleY(plus)));
  TEST_ASSERT_FALSE(request.pending);  // nothing written before Save
  const Rect save = DateTimeScreen::saveArea();
  const Response r = page.onEvent(InputEvent::tap(middleX(save), middleY(save)));
  TEST_ASSERT_EQUAL(Response::Kind::Back, r.kind);
  TEST_ASSERT_TRUE(request.pending);
  TEST_ASSERT_EQUAL(31, request.time.minute);
  TEST_ASSERT_EQUAL(0, request.time.second);
}

void test_datetime_starts_from_fallback_when_clock_not_set() {
  SystemStatus status;  // time not valid
  tome::ClockSetRequest request;
  DateTimeScreen page(status, request);
  page.onEnter();
  TEST_ASSERT_EQUAL(2026, page.draft().year);
  TEST_ASSERT_EQUAL(12, page.draft().hour);
}

void test_datetime_layout_and_draw() {
  Rect areas[2 * DateTimeScreen::kFieldCount + 3];
  int n = 0;
  for (int i = 0; i < DateTimeScreen::kFieldCount; ++i) {
    areas[n++] = DateTimeScreen::minusArea(static_cast<DateTimeScreen::Field>(i));
    areas[n++] = DateTimeScreen::plusArea(static_cast<DateTimeScreen::Field>(i));
  }
  areas[n++] = DateTimeScreen::amArea();
  areas[n++] = DateTimeScreen::pmArea();
  areas[n++] = DateTimeScreen::saveArea();
  for (int i = 0; i < n; ++i) {
    TEST_ASSERT_TRUE(areas[i].x >= 0 && areas[i].right() <= 480 && areas[i].bottom() <= 800);
    for (int j = i + 1; j < n; ++j) {
      const bool apart = areas[i].right() <= areas[j].x || areas[j].right() <= areas[i].x ||
                         areas[i].bottom() <= areas[j].y || areas[j].bottom() <= areas[i].y;
      TEST_ASSERT_TRUE(apart);
    }
  }
  // The longest preview line fits: "Wednesday September 30, 12:59 PM".
  TEST_ASSERT_TRUE(Canvas::textWidth(tome::fonts::NotoSans24, "Wednesday September 30, 12:59 PM") <= 480 - 2 * tome::kMargin);
  SystemStatus status = monday930pm();
  tome::ClockSetRequest request;
  DateTimeScreen page(status, request);
  page.onEnter();
  Canvas canvas = portrait();
  page.draw(canvas);
  const Rect pm = DateTimeScreen::pmArea();
  TEST_ASSERT_TRUE(canvas.isBlack(pm.x + 6, pm.y + 6));  // PM chosen: inverted
  savePreview(canvas, "datetime.pbm");
}

void test_settings_date_row_opens_the_page() {
  SystemStatus status = monday930pm();
  tome::Settings settings;
  tome::SettingsScreen screen(status, settings);
  const Rect row = tome::SettingsScreen::dateTimeRowArea();
  const Response r = screen.onEvent(InputEvent::tap(middleX(row), middleY(row)));
  TEST_ASSERT_EQUAL(Response::Kind::Open, r.kind);
  TEST_ASSERT_EQUAL(screens::kDateTime, r.target);
  Canvas canvas = portrait();
  screen.draw(canvas);
  savePreview(canvas, "settings.pbm");
}

void test_settings_picture_rows_open_the_pickers() {
  SystemStatus status = monday930pm();
  tome::Settings settings;
  tome::SettingsScreen screen(status, settings);
  Rect row = tome::SettingsScreen::homePictureRowArea();
  Response r = screen.onEvent(InputEvent::tap(middleX(row), middleY(row)));
  TEST_ASSERT_EQUAL(Response::Kind::Open, r.kind);
  TEST_ASSERT_EQUAL(screens::kHomePicker, r.target);
  row = tome::SettingsScreen::sleepPictureRowArea();
  r = screen.onEvent(InputEvent::tap(middleX(row), middleY(row)));
  TEST_ASSERT_EQUAL(screens::kSleepPicker, r.target);
}

// --- Picture pickers ---

// A made-up /tome/images: two good sleep pictures, one wrong size, one not
// black and white.
class FakePictures : public tome::PictureLibrary {
 public:
  tome::FileSource::Status status = tome::FileSource::Status::Ok;
  char inUse[64] = "";
  int uses = 0;
  const char* failUse = nullptr;  // make use() fail with this

  tome::FileSource::Status list(tome::PictureKind, tome::DirListing& out) override {
    out.clear();
    if (status != tome::FileSource::Status::Ok) return status;
    out.add("wide.bmp", false, 9918);
    out.add("cover.bmp", false, 48062);
    out.add("photo.bmp", false, 400000);
    out.add("moon.bmp", false, 48062);
    out.sort();  // cover, moon, photo, wide
    return status;
  }
  const char* problem(tome::PictureKind kind, const char* name) override {
    if (strcmp(name, "photo.bmp") == 0) return "Not black and white";
    const bool wide = strcmp(name, "wide.bmp") == 0;
    return wide == (kind == tome::PictureKind::Home) ? nullptr : "Wrong size";
  }
  bool load(tome::PictureKind kind, const char*, uint8_t* bits, tome::Bitmap& out) override {
    memset(bits, 0xAA, tome::pictureBytes(kind));  // stripes
    out = tome::Bitmap{tome::pictureWidth(kind), tome::pictureHeight(kind), bits};
    return true;
  }
  tome::Bitmap builtIn(tome::PictureKind kind) override {
    static uint8_t blank[tome::pictureBytes(tome::PictureKind::Sleep)] = {};
    return tome::Bitmap{tome::pictureWidth(kind), tome::pictureHeight(kind), blank};
  }
  const char* use(tome::PictureKind, const char* name) override {
    if (failUse != nullptr) return failUse;
    ++uses;
    snprintf(inUse, sizeof(inUse), "%s", name);
    return nullptr;
  }
  void useBuiltIn(tome::PictureKind) override {
    inUse[0] = '\0';
    cover = SleepCover::None;
  }
  void current(tome::PictureKind, char* out, size_t size) override { snprintf(out, size, "%s", inUse); }

  // Sleep covers: three books, one .txt; the current book has a cover
  // unless `currentHasCover` is false.
  SleepCover cover = SleepCover::None;
  char pinned[64] = "";
  bool currentHasCover = true;
  int coverLoads = 0;
  std::vector<std::string> books = {"Dune.epub", "notes.txt", "Shadow Slave Vol3.epub"};
  SleepCover sleepCover(char* name, size_t size) override {
    snprintf(name, size, "%s", cover == SleepCover::Pinned ? pinned : "");
    return cover;
  }
  int listBooks() override { return static_cast<int>(books.size()); }
  const char* bookTitle(int i) override { return books[i].c_str(); }
  const char* bookName(int i) override { return books[i].c_str(); }
  bool loadCover(const char* name, uint8_t* bits, tome::Bitmap& out) override {
    ++coverLoads;
    if (name == nullptr ? !currentHasCover : strstr(name, ".epub") == nullptr) return false;
    memset(bits, 0x0F, tome::pictureBytes(tome::PictureKind::Sleep));
    out = tome::Bitmap{480, 800, bits};
    return true;
  }
  void useCover(const char* name) override {
    cover = name != nullptr ? SleepCover::Pinned : SleepCover::Current;
    snprintf(pinned, sizeof(pinned), "%s", name != nullptr ? name : "");
  }
};

tome::DirEntry pictureStorage[16];
uint8_t previewBits[tome::pictureBytes(tome::PictureKind::Sleep)];

Response tapPickerRow(tome::PicturePickerScreen& p, int slot) {
  const tome::ListLayout l = tome::PicturePickerScreen::layout(1);
  return p.onEvent(InputEvent::tap(240, l.rowTop(slot) + 30));
}
Response tapRect(tome::Screen& s, const Rect& r) { return s.onEvent(InputEvent::tap(middleX(r), middleY(r))); }

void test_picker_preview_and_use() {
  SystemStatus status = monday930pm();
  FakePictures pics;
  tome::DirListing listing(pictureStorage, 16);
  tome::PicturePickerScreen picker(status, tome::PictureKind::Sleep, pics, listing);
  picker.setPreviewBuffer(previewBits);
  picker.onEnter();
  // Rows: Built-in, Current book's cover, Pin a book's cover..., then the
  // pictures: cover, moon, photo (not 1-bit), wide (wrong size).
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, tapPickerRow(picker, 5).kind);
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, tapPickerRow(picker, 6).kind);
  TEST_ASSERT_FALSE(picker.previewing());

  Canvas canvas = portrait();
  picker.draw(canvas);
  savePreview(canvas, "picker.pbm");

  TEST_ASSERT_EQUAL(Response::Kind::Clean, tapPickerRow(picker, 4).kind);  // moon: preview, full refresh
  TEST_ASSERT_TRUE(picker.previewing());
  TEST_ASSERT_FALSE(picker.hasBackButton());  // the picture covers the title
  picker.draw(canvas);
  savePreview(canvas, "picker-preview.pbm");
  TEST_ASSERT_EQUAL(Response::Kind::Clean, tapRect(picker, tome::PicturePickerScreen::cancelArea()).kind);
  TEST_ASSERT_FALSE(picker.previewing());
  TEST_ASSERT_EQUAL(0, pics.uses);

  tapPickerRow(picker, 4);
  TEST_ASSERT_EQUAL(Response::Kind::Back, tapRect(picker, tome::PicturePickerScreen::useArea()).kind);
  TEST_ASSERT_EQUAL_STRING("moon.bmp", pics.inUse);

  // Coming back: the list again, Back while previewing returns to the list.
  picker.onEnter();
  tapPickerRow(picker, 0);  // Built-in
  TEST_ASSERT_TRUE(picker.handleBack());
  TEST_ASSERT_FALSE(picker.previewing());
  TEST_ASSERT_FALSE(picker.handleBack());  // on the list: Back leaves
  tapPickerRow(picker, 0);
  tapRect(picker, tome::PicturePickerScreen::useArea());
  TEST_ASSERT_EQUAL_STRING("", pics.inUse);  // built-in again
}

void test_picker_sleep_covers() {
  using SleepCover = tome::PictureLibrary::SleepCover;
  SystemStatus status = monday930pm();
  FakePictures pics;
  tome::DirListing listing(pictureStorage, 16);
  tome::PicturePickerScreen picker(status, tome::PictureKind::Sleep, pics, listing);
  picker.setPreviewBuffer(previewBits);
  picker.onEnter();

  // Current book's cover: previewed full screen, Use picks it.
  TEST_ASSERT_EQUAL(Response::Kind::Clean, tapPickerRow(picker, 1).kind);
  TEST_ASSERT_TRUE(picker.previewing());
  TEST_ASSERT_EQUAL(Response::Kind::Back, tapRect(picker, tome::PicturePickerScreen::useArea()).kind);
  TEST_ASSERT_TRUE(SleepCover::Current == pics.cover);

  // No current cover (a .txt book): says so, nothing changes.
  pics.currentHasCover = false;
  picker.onEnter();
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, tapPickerRow(picker, 1).kind);
  TEST_ASSERT_FALSE(picker.previewing());
  TEST_ASSERT_EQUAL_STRING("No cover to use", picker.message());

  // Pin a book's cover...: the books; the .txt can't be picked; Back returns.
  picker.onEnter();
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, tapPickerRow(picker, 2).kind);
  TEST_ASSERT_TRUE(picker.choosingBook());
  Canvas canvas = portrait();
  picker.draw(canvas);
  savePreview(canvas, "picker-books.pbm");
  const int loads = pics.coverLoads;
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, tapPickerRow(picker, 1).kind);  // notes.txt: "No cover"
  TEST_ASSERT_EQUAL(loads, pics.coverLoads);
  TEST_ASSERT_TRUE(picker.handleBack());
  TEST_ASSERT_FALSE(picker.choosingBook());
  TEST_ASSERT_FALSE(picker.handleBack());  // the pictures: Back leaves

  // Pin Shadow Slave: preview, Use.
  tapPickerRow(picker, 2);
  TEST_ASSERT_EQUAL(Response::Kind::Clean, tapPickerRow(picker, 2).kind);
  TEST_ASSERT_TRUE(picker.previewing());
  TEST_ASSERT_EQUAL(Response::Kind::Back, tapRect(picker, tome::PicturePickerScreen::useArea()).kind);
  TEST_ASSERT_TRUE(SleepCover::Pinned == pics.cover);
  TEST_ASSERT_EQUAL_STRING("Shadow Slave Vol3.epub", pics.pinned);

  // Now a "Pinned:" row (in use) sits before "Pin a book's cover...", and the
  // pictures move down one.
  picker.onEnter();
  canvas = portrait();
  picker.draw(canvas);
  savePreview(canvas, "picker-pinned.pbm");
  TEST_ASSERT_EQUAL(Response::Kind::Clean, tapPickerRow(picker, 2).kind);  // the pinned cover's preview
  picker.handleBack();
  TEST_ASSERT_EQUAL(Response::Kind::Clean, tapPickerRow(picker, 5).kind);  // moon
  // A picture (or Tome Default) replaces the cover.
  tapRect(picker, tome::PicturePickerScreen::useArea());
  TEST_ASSERT_EQUAL_STRING("moon.bmp", pics.inUse);
}

void test_picker_use_can_fail() {
  SystemStatus status = monday930pm();
  FakePictures pics;
  pics.failUse = "Copy failed";
  tome::DirListing listing(pictureStorage, 16);
  tome::PicturePickerScreen picker(status, tome::PictureKind::Home, pics, listing);
  picker.setPreviewBuffer(previewBits);
  picker.onEnter();
  // Home: wide.bmp is the only usable one (row 4).
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, tapPickerRow(picker, 1).kind);
  tapPickerRow(picker, 4);
  TEST_ASSERT_TRUE(picker.previewing());
  Canvas canvas = portrait();
  picker.draw(canvas);
  savePreview(canvas, "picker-home-preview.pbm");
  TEST_ASSERT_EQUAL(Response::Kind::Clean, tapRect(picker, tome::PicturePickerScreen::useArea()).kind);
  TEST_ASSERT_FALSE(picker.previewing());
  TEST_ASSERT_EQUAL_STRING("Copy failed", picker.message());
  picker.draw(canvas);
  savePreview(canvas, "picker-failed.pbm");
}

void test_picker_without_pictures() {
  SystemStatus status = monday930pm();
  FakePictures pics;
  pics.status = tome::FileSource::Status::NotFound;
  tome::DirListing listing(pictureStorage, 16);
  tome::PicturePickerScreen picker(status, tome::PictureKind::Sleep, pics, listing);
  picker.setPreviewBuffer(previewBits);
  picker.onEnter();
  TEST_ASSERT_EQUAL(Response::Kind::Clean, tapPickerRow(picker, 0).kind);  // Built-in still works
  picker.handleBack();
  Canvas canvas = portrait();
  picker.draw(canvas);
  savePreview(canvas, "picker-empty.pbm");
  // Every message line fits.
  const char* lines[] = {"Put one in to use your own.", "Put them in the folder above.",
                         "From /tome/images/sleep", "From /tome/images/home",
                         "Couldn't use it: Not black and white"};
  for (const char* line : lines) TEST_ASSERT_TRUE(Canvas::textWidth(tome::fonts::NotoSans24Bold, line) <= 432);
}

// --- About ---

tome::AboutInfo sampleAbout() {
  tome::AboutInfo info;
  info.version = "0.2";
  info.commit = "2698395-dirty";
  info.display = "UC8279";
  info.chipModel = "ESP32-S3";
  info.chipRevision = 2;
  info.cpuMhz = 240;
  info.flashMb = 16;
  info.freeInternalKb = 335;
  info.freePsramKb = 8189;
  info.awakeSeconds = 12 * 60 + 3;
  info.startedBy = "deep-sleep wake";
  return info;
}

void test_about_values() {
  SystemStatus status = charging();  // 64%, charging
  status.batteryMillivolts = 4120;
  const tome::AboutInfo info = sampleAbout();
  char text[48];
  tome::AboutScreen::value(0, info, status, text, sizeof(text));
  TEST_ASSERT_EQUAL_STRING("0.2 (2698395-dirty)", text);
  tome::AboutScreen::value(1, info, status, text, sizeof(text));
  TEST_ASSERT_EQUAL_STRING("64%, 4.12 V, charging", text);
  tome::AboutScreen::value(3, info, status, text, sizeof(text));
  TEST_ASSERT_EQUAL_STRING("ESP32-S3 v0.2, 240 MHz", text);
  tome::AboutScreen::value(6, info, status, text, sizeof(text));
  TEST_ASSERT_EQUAL_STRING("12 min 03 s", text);
  SystemStatus unknown;  // battery not read
  tome::AboutScreen::value(1, info, unknown, text, sizeof(text));
  TEST_ASSERT_EQUAL_STRING("unknown", text);
  status.batteryMillivolts = 4005;
  status.charging = false;
  tome::AboutScreen::value(1, info, status, text, sizeof(text));
  TEST_ASSERT_EQUAL_STRING("64%, 4.00 V", text);
}

void test_about_rows_fit() {
  SystemStatus status = charging();
  status.batteryMillivolts = 4120;
  tome::AboutInfo info = sampleAbout();
  info.freeInternalKb = 512;  // the most this chip can have: 512 KB internal, 8 MB PSRAM
  info.freePsramKb = 8192;
  char text[48];
  for (int row = 0; row < tome::AboutScreen::kRows; ++row) {
    tome::AboutScreen::value(row, info, status, text, sizeof(text));
    const int w = Canvas::textWidth(tome::fonts::NotoSans24, tome::AboutScreen::label(row)) +
                  Canvas::textWidth(tome::fonts::NotoSans24Bold, text);
    TEST_ASSERT_TRUE_MESSAGE(w <= 480 - 2 * tome::kMargin - 16, tome::AboutScreen::label(row));
  }
  tome::AboutScreen about(status, info);
  Canvas canvas = portrait();
  about.draw(canvas);
  TEST_ASSERT_FALSE(anyBlack(canvas, {0, 700, 480, 100}));  // fits above the bottom
  savePreview(canvas, "about.pbm");
}

void test_settings_about_row_opens_the_page() {
  SystemStatus status = monday930pm();
  tome::Settings settings;
  tome::SettingsScreen screen(status, settings);
  const Rect row = tome::SettingsScreen::aboutRowArea();
  const Response r = screen.onEvent(InputEvent::tap(middleX(row), middleY(row)));
  TEST_ASSERT_EQUAL(Response::Kind::Open, r.kind);
  TEST_ASSERT_EQUAL(screens::kAbout, r.target);
}

void test_fit_text() {
  char out[64];
  tome::fitText(tome::fonts::NotoSans24, "notes.txt", 400, out, sizeof(out));
  TEST_ASSERT_EQUAL_STRING("notes.txt", out);  // fits: unchanged
  tome::fitText(tome::fonts::NotoSans24, "\xe3\x83\x86\xe3\x82\xb9\xe3\x83\x88.jpg", 400, out, sizeof(out));
  TEST_ASSERT_EQUAL_STRING("???.jpg", out);  // three Japanese characters -> three '?'
  tome::fitText(tome::fonts::NotoSans24, "A very long file name that cannot possibly fit.epub", 200, out, sizeof(out));
  TEST_ASSERT_TRUE(Canvas::textWidth(tome::fonts::NotoSans24, out) <= 200);
  TEST_ASSERT_EQUAL_STRING("...", out + strlen(out) - 3);
  tome::fitText(tome::fonts::NotoSans24, "abc", 400, out, 3);  // tiny buffer: still ends in '\0'
  TEST_ASSERT_EQUAL_STRING("ab", out);
}

// --- Files ---

// A made-up card: "/" has 2 folders and 9 files (2 pages); "/Books" has
// "Novels" and a book; "/Books/Novels" is empty.
class FakeCard : public tome::FileSource {
 public:
  Status status = Status::Ok;
  int lists = 0;
  Status list(const char* path, tome::DirListing& out) override {
    ++lists;
    out.clear();
    if (status != Status::Ok) return status;
    if (strcmp(path, "/") == 0) {
      for (int i = 9; i >= 1; --i) {
        char name[32];
        snprintf(name, sizeof(name), "file%d.txt", i);
        out.add(name, false, 1000u * i);
      }
      out.add("Books", true, 0);
      out.add("Art", true, 0);
    } else if (strcmp(path, "/Books") == 0) {
      out.add("Shadow Slave.epub", false, 2200000);
      out.add("Novels", true, 0);
    } else if (strcmp(path, "/Books/Novels") == 0) {
      // empty
    } else {
      return Status::NotFound;
    }
    out.sort();
    return Status::Ok;
  }
};

tome::DirEntry fileStorage[64];

Response tapRow(tome::FilesScreen& files, int slot) {
  const tome::ListLayout l = tome::FilesScreen::layout(1);
  return files.onEvent(InputEvent::tap(240, l.rowTop(slot) + 30));
}

void test_files_lists_sorted_and_pages() {
  SystemStatus status = monday930pm();
  FakeCard card;
  tome::DirListing listing(fileStorage, 64);
  tome::FilesScreen files(status, card, listing);
  files.onEnter();
  TEST_ASSERT_EQUAL(11, listing.count());
  TEST_ASSERT_EQUAL_STRING("Art", listing.at(0).name);  // folders first, A-Z
  TEST_ASSERT_EQUAL_STRING("Books", listing.at(1).name);
  TEST_ASSERT_EQUAL_STRING("file1.txt", listing.at(2).name);
  TEST_ASSERT_EQUAL(8, tome::FilesScreen::layout(11).rowsPerPage);
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, files.onEvent(InputEvent::swipe(tome::SwipeDirection::Up, 240, 500)).kind);
  TEST_ASSERT_EQUAL(1, files.page());
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, files.onEvent(InputEvent::swipe(tome::SwipeDirection::Up, 240, 500)).kind);
  files.onEvent(InputEvent::swipe(tome::SwipeDirection::Down, 240, 500));
  TEST_ASSERT_EQUAL(0, files.page());
}

void test_files_opens_folders_and_back_goes_up() {
  SystemStatus status = monday930pm();
  FakeCard card;
  tome::DirListing listing(fileStorage, 64);
  tome::FilesScreen files(status, card, listing);
  files.onEnter();
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, tapRow(files, 1).kind);  // "Books"
  TEST_ASSERT_EQUAL_STRING("/Books", files.path());
  tapRow(files, 0);  // "Novels"
  TEST_ASSERT_EQUAL_STRING("/Books/Novels", files.path());
  TEST_ASSERT_EQUAL(0, listing.count());  // empty folder
  TEST_ASSERT_TRUE(files.handleBack());
  TEST_ASSERT_EQUAL_STRING("/Books", files.path());
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, tapRow(files, 1).kind);  // a book: nothing yet
  TEST_ASSERT_TRUE(files.handleBack());
  TEST_ASSERT_EQUAL_STRING("/", files.path());
  TEST_ASSERT_FALSE(files.handleBack());  // at the top: Back leaves Files
}

void test_files_back_returns_to_the_folders_page() {
  // A root with 20 folders: "Folder20" is on page 2 (sorted: Folder01..Folder20).
  class ManyFolders : public tome::FileSource {
   public:
    Status list(const char* path, tome::DirListing& out) override {
      out.clear();
      if (strcmp(path, "/") == 0) {
        for (int i = 1; i <= 20; ++i) {
          char name[16];
          snprintf(name, sizeof(name), "Folder%02d", i);
          out.add(name, true, 0);
        }
      }
      out.sort();
      return Status::Ok;
    }
  } card;
  SystemStatus status = monday930pm();
  tome::DirListing listing(fileStorage, 64);
  tome::FilesScreen files(status, card, listing);
  files.onEnter();
  files.onEvent(InputEvent::swipe(tome::SwipeDirection::Up, 240, 500));
  files.onEvent(InputEvent::swipe(tome::SwipeDirection::Up, 240, 500));
  TEST_ASSERT_EQUAL(2, files.page());  // Folder17..Folder20
  tapRow(files, 3);                    // Folder20
  TEST_ASSERT_EQUAL_STRING("/Folder20", files.path());
  files.handleBack();
  TEST_ASSERT_EQUAL(2, files.page());  // back where we were
}

void test_files_card_problems() {
  SystemStatus status = monday930pm();
  FakeCard card;
  card.status = tome::FileSource::Status::NoCard;
  tome::DirListing listing(fileStorage, 64);
  tome::FilesScreen files(status, card, listing);
  files.onEnter();
  TEST_ASSERT_EQUAL(tome::FileSource::Status::NoCard, files.lastStatus());
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, tapRow(files, 0).kind);
  Canvas canvas = portrait();
  files.draw(canvas);
  savePreview(canvas, "files-no-card.pbm");
  card.status = tome::FileSource::Status::Ok;  // card put in: opening Files again retries
  files.onEnter();
  TEST_ASSERT_EQUAL(11, listing.count());
  TEST_ASSERT_TRUE(Canvas::textWidth(tome::fonts::NotoSans24, "Put one in, then open Files again.") <= 432);
  TEST_ASSERT_TRUE(Canvas::textWidth(tome::fonts::NotoSans24, "Try another card (FAT32 or exFAT).") <= 432);
}

void test_files_display_path() {
  char out[128];
  tome::FilesScreen::displayPath("/", 432, out, sizeof(out));
  TEST_ASSERT_EQUAL_STRING("SD card", out);
  tome::FilesScreen::displayPath("/Books/Novels", 432, out, sizeof(out));
  TEST_ASSERT_EQUAL_STRING("SD card / Books / Novels", out);
  tome::FilesScreen::displayPath("/Books/Light novels/Shadow Slave/Volume 1", 300, out, sizeof(out));
  TEST_ASSERT_TRUE(Canvas::textWidth(tome::fonts::NotoSans24, out) <= 300);
  TEST_ASSERT_EQUAL(0, strncmp(out, "SD card / ...", 13));  // the start was dropped
  TEST_ASSERT_NOT_NULL(strstr(out, "Volume 1"));            // the current folder stays
}

void test_files_draws() {
  SystemStatus status = monday930pm();
  FakeCard card;
  tome::DirListing listing(fileStorage, 64);
  tome::FilesScreen files(status, card, listing);
  files.onEnter();
  Canvas canvas = portrait();
  files.draw(canvas);
  TEST_ASSERT_TRUE(anyBlack(canvas, {0, 736, 480, 64}));  // footer
  savePreview(canvas, "files.pbm");
  tapRow(files, 1);  // Books
  files.draw(canvas);
  savePreview(canvas, "files-books.pbm");
}


// ---------------------------------------------------------------- Library + Continue reading

namespace {

class FakeShelf : public Bookshelf {
 public:
  Status status = Status::Ok;
  std::vector<std::string> titles;
  std::vector<int> percents;
  int opened = -1;
  bool openWorks = true;
  const char* current = nullptr;
  int openCurrentCalls = 0;
  int refreshes = 0;
  int currentPct = -1;
  const char* chapter = nullptr;
  const char* author = "";
  // Covers: books with one cached; makeCover() adds books in `canMake`.
  std::vector<int> withCover;
  std::vector<int> canMake;
  std::vector<int> made;
  std::vector<uint8_t> coverPixels = std::vector<uint8_t>(static_cast<size_t>(kCoverWidth) * kCoverHeight, 90);

  Status refresh() override {
    ++refreshes;
    return status;
  }
  int count() const override { return static_cast<int>(titles.size()); }
  const char* title(int i) override { return titles[i].c_str(); }
  int percent(int i) override { return percents[i]; }
  bool open(int i) override {
    if (!openWorks) return false;
    opened = i;
    return true;
  }
  const char* currentTitle() override { return current; }
  int currentPercent() override { return currentPct; }
  const char* currentChapter() override { return chapter; }
  bool openCurrent() override {
    ++openCurrentCalls;
    return openWorks;
  }
  const char* currentAuthor() override { return author; }
  const Bitmap* homeCover = nullptr;
  const Bitmap* currentCover() override { return homeCover; }
  bool cover(int i, GrayImage& out) override {
    for (int b : withCover) {
      if (b != i) continue;
      out.width = kCoverWidth;
      out.height = kCoverHeight;
      out.pixels = coverPixels.data();
      return true;
    }
    return false;
  }
  bool makeCover(int i) override {
    made.push_back(i);
    for (int b : canMake) {
      if (b == i) {
        withCover.push_back(i);
        return true;
      }
    }
    return false;
  }
};

FakeShelf twelveBooks() {
  FakeShelf shelf;
  const char* names[] = {"Shadow Slave", "Pride and Prejudice", "A Very Long Book Title That Will Not Fit In The Row",
                         "Dracula", "Emma", "Frankenstein", "Great Expectations", "Hamlet", "Ivanhoe", "Jane Eyre",
                         "Kim", "Little Women"};
  for (int i = 0; i < 12; ++i) {
    shelf.titles.push_back(names[i]);
    shelf.percents.push_back(i == 0 ? 37 : i == 1 ? 100 : -1);
  }
  return shelf;
}

}  // namespace

void test_library_lists_books_and_opens_the_tapped_one() {
  SystemStatus status = monday930pm();
  FakeShelf shelf = twelveBooks();
  LibraryScreen library(status, shelf, screens::kReading);
  library.onEnter();
  TEST_ASSERT_EQUAL(1, shelf.refreshes);
  // It opens on the Featured page; swipe up for every book (as a list).
  library.setListView(true);
  TEST_ASSERT_TRUE(LibraryScreen::View::Featured == library.view());
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, library.onEvent(InputEvent::swipe(SwipeDirection::Up, 240, 600)).kind);
  TEST_ASSERT_TRUE(LibraryScreen::View::List == library.view());
  Canvas canvas = portrait();
  library.draw(canvas);
  savePreview(canvas, "library.pbm");

  const ListLayout l = LibraryScreen::layout(12);
  TEST_ASSERT_EQUAL(8, l.rowsPerPage);
  const Response r = library.onEvent(InputEvent::tap(200, l.rowTop(1) + 30));
  TEST_ASSERT_EQUAL(Response::Kind::Open, r.kind);
  TEST_ASSERT_EQUAL(screens::kReading, r.target);
  TEST_ASSERT_EQUAL(1, shelf.opened);

  // Page 2 by swiping up; a tap there opens book 8 + slot.
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, library.onEvent(InputEvent::swipe(SwipeDirection::Up, 240, 600)).kind);
  TEST_ASSERT_EQUAL(1, library.page());
  library.onEvent(InputEvent::tap(200, l.rowTop(2) + 30));
  TEST_ASSERT_EQUAL(10, shelf.opened);
}

void test_library_book_that_cant_open_says_so() {
  SystemStatus status = monday930pm();
  FakeShelf shelf = twelveBooks();
  shelf.openWorks = false;
  LibraryScreen library(status, shelf, screens::kReading);
  library.onEnter();
  const LibraryScreen::Area a = LibraryScreen::featuredArea();
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, library.onEvent(InputEvent::tap(a.x + 100, a.y + 100)).kind);
  TEST_ASSERT_TRUE(library.openFailed());
  TEST_ASSERT_EQUAL(2, shelf.refreshes);  // re-read: the card may have changed
}

void test_library_featured_page() {
  SystemStatus status = monday930pm();
  FakeShelf shelf = twelveBooks();  // book 0 at 37%: the current one
  shelf.author = "Guiltythree";
  shelf.chapter = "Chapter 212: The Crimson Spire";
  shelf.withCover = {0};
  shelf.canMake = {2};
  std::vector<uint8_t> scratch(LibraryScreen::kCoverScratchBytes);
  LibraryScreen library(status, shelf, screens::kReading);
  library.setCoverMemory(scratch.data());
  library.onEnter();
  Canvas canvas = portrait();
  library.draw(canvas);
  savePreview(canvas, "library-featured.pbm");
  TEST_ASSERT_TRUE(anyBlack(canvas, Rect{24, 116, 196, 294}));   // the big cover (grey: dithered dots)
  TEST_ASSERT_TRUE(anyBlack(canvas, Rect{240, 116, 216, 40}));   // NOW READING
  TEST_ASSERT_TRUE(anyBlack(canvas, Rect{24, 478, 432, 198}));   // the Recent covers

  // Recent books 1-3 had no cover: made one at a time while idle; book 2's
  // worked, so the page is drawn again after the last.
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, library.idle().kind);
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, library.idle().kind);
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, library.idle().kind);
  TEST_ASSERT_EQUAL(3u, shelf.made.size());
  library.draw(canvas);  // tried already: nothing more to make
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, library.idle().kind);
  TEST_ASSERT_EQUAL(3u, shelf.made.size());

  // Taps: the big cover continues book 0; a Recent cover opens its book.
  const LibraryScreen::Area big = LibraryScreen::featuredArea();
  TEST_ASSERT_EQUAL(Response::Kind::Open, library.onEvent(InputEvent::tap(big.x + 300, big.y + 250)).kind);
  TEST_ASSERT_EQUAL(0, shelf.opened);
  const LibraryScreen::Area r2 = LibraryScreen::recentArea(2);
  TEST_ASSERT_EQUAL(Response::Kind::Open, library.onEvent(InputEvent::tap(r2.x + 60, r2.y + 100)).kind);
  TEST_ASSERT_EQUAL(3, shelf.opened);

  // Swipe up: the grid; Back (or swipe down on its first page): Featured.
  library.onEvent(InputEvent::swipe(SwipeDirection::Up, 240, 600));
  TEST_ASSERT_TRUE(library.handleBack());
  TEST_ASSERT_TRUE(LibraryScreen::View::Featured == library.view());
  TEST_ASSERT_FALSE(library.handleBack());  // Featured: Back leaves the Library
  library.onEvent(InputEvent::swipe(SwipeDirection::Up, 240, 600));
  library.onEvent(InputEvent::swipe(SwipeDirection::Down, 240, 300));
  TEST_ASSERT_TRUE(LibraryScreen::View::Featured == library.view());
}

void test_library_grid() {
  SystemStatus status = monday930pm();
  FakeShelf shelf = twelveBooks();
  shelf.withCover = {0, 4};
  std::vector<uint8_t> scratch(LibraryScreen::kCoverScratchBytes);
  LibraryScreen library(status, shelf, screens::kReading);
  library.setCoverMemory(scratch.data());
  library.onEnter();
  library.onEvent(InputEvent::swipe(SwipeDirection::Up, 240, 600));
  TEST_ASSERT_TRUE(LibraryScreen::View::Grid == library.view());
  TEST_ASSERT_EQUAL(2, LibraryScreen::gridPageCount(12));
  TEST_ASSERT_EQUAL(1, LibraryScreen::gridPageCount(9));
  TEST_ASSERT_EQUAL(1, LibraryScreen::gridPageCount(0));
  Canvas canvas = portrait();
  library.draw(canvas);
  savePreview(canvas, "library-grid.pbm");

  // Nine covers, all on the screen, none overlapping, titles inside too.
  for (int slot = 0; slot < LibraryScreen::kGridPerPage; ++slot) {
    const LibraryScreen::Area a = LibraryScreen::gridArea(slot);
    TEST_ASSERT_TRUE(a.x >= 0 && a.x + a.w <= 480 && a.y + a.h <= 800);
    TEST_ASSERT_TRUE(anyBlack(canvas, Rect{a.x, a.y, a.w, 180}));
    if (slot % 3 != 2) TEST_ASSERT_TRUE(a.x + a.w < LibraryScreen::gridArea(slot + 1).x);
    if (slot < 6) TEST_ASSERT_TRUE(a.y + a.h <= LibraryScreen::gridArea(slot + 3).y);
  }
  // The 7 without covers are made while idle; the redraw comes after the last.
  for (int i = 0; i < 6; ++i) TEST_ASSERT_EQUAL(Response::Kind::Nothing, library.idle().kind);
  shelf.canMake = {1};
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, library.idle().kind);  // book 1, the last tried, worked
  TEST_ASSERT_EQUAL(7u, shelf.made.size());

  // A tap on a cover or its title opens that book.
  const LibraryScreen::Area a5 = LibraryScreen::gridArea(5);
  TEST_ASSERT_EQUAL(Response::Kind::Open, library.onEvent(InputEvent::tap(a5.x + 60, a5.y + 90)).kind);
  TEST_ASSERT_EQUAL(5, shelf.opened);
  library.onEvent(InputEvent::tap(a5.x + 60, a5.y + 200));
  TEST_ASSERT_EQUAL(5, shelf.opened);

  // Page 2: books 9-11; empty slots do nothing; no page 3.
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, library.onEvent(InputEvent::swipe(SwipeDirection::Up, 240, 600)).kind);
  TEST_ASSERT_EQUAL(1, library.page());
  canvas = portrait();
  library.draw(canvas);
  savePreview(canvas, "library-grid2.pbm");
  const LibraryScreen::Area a1 = LibraryScreen::gridArea(1);
  library.onEvent(InputEvent::tap(a1.x + 60, a1.y + 90));
  TEST_ASSERT_EQUAL(10, shelf.opened);
  const LibraryScreen::Area a4 = LibraryScreen::gridArea(4);
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, library.onEvent(InputEvent::tap(a4.x + 60, a4.y + 90)).kind);
  TEST_ASSERT_FALSE(anyBlack(canvas, Rect{a4.x, a4.y, a4.w, 180}));
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, library.onEvent(InputEvent::swipe(SwipeDirection::Up, 240, 600)).kind);
  // Down: page 1, then Featured.
  library.onEvent(InputEvent::swipe(SwipeDirection::Down, 240, 300));
  TEST_ASSERT_EQUAL(0, library.page());
  library.onEvent(InputEvent::swipe(SwipeDirection::Down, 240, 300));
  TEST_ASSERT_TRUE(LibraryScreen::View::Featured == library.view());
}

void test_library_nothing_opened_yet() {
  SystemStatus status = monday930pm();
  FakeShelf shelf = twelveBooks();
  shelf.percents[0] = -1;  // never opened: no current book
  LibraryScreen library(status, shelf, screens::kReading);
  library.onEnter();
  Canvas canvas = portrait();
  library.draw(canvas);
  savePreview(canvas, "library-new.pbm");
  // No Featured book: its area does nothing; the row shows books 0-2.
  const LibraryScreen::Area big = LibraryScreen::featuredArea();
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, library.onEvent(InputEvent::tap(big.x + 100, big.y + 100)).kind);
  const LibraryScreen::Area r0 = LibraryScreen::recentArea(0);
  library.onEvent(InputEvent::tap(r0.x + 60, r0.y + 100));
  TEST_ASSERT_EQUAL(0, shelf.opened);
}

void test_library_card_problems_and_empty() {
  SystemStatus status = monday930pm();
  const Bookshelf::Status problems[] = {Bookshelf::Status::NoCard, Bookshelf::Status::CardError,
                                        Bookshelf::Status::NoFolder, Bookshelf::Status::Ok};
  for (const Bookshelf::Status st : problems) {
    FakeShelf shelf;  // no books
    shelf.status = st;
    LibraryScreen library(status, shelf, screens::kReading);
    library.onEnter();
    Canvas canvas = portrait();
    library.draw(canvas);
    TEST_ASSERT_TRUE(anyBlack(canvas, Rect{24, 180, 432, 80}));  // the message
    TEST_ASSERT_EQUAL(Response::Kind::Nothing, library.onEvent(InputEvent::tap(200, 300)).kind);
    if (st == Bookshelf::Status::CardError) savePreview(canvas, "library-card-error.pbm");
  }
}

void test_home_card_continues_the_current_book() {
  SystemStatus status = monday930pm();
  HomeScreen home(status);
  FakeShelf shelf;
  home.setBookshelf(&shelf, screens::kReading);
  const Rect card = HomeScreen::bookCardArea();

  // No current book: the card opens the Library.
  Response r = home.onEvent(InputEvent::tap(middleX(card), middleY(card)));
  TEST_ASSERT_EQUAL(screens::kLibrary, r.target);

  // A current book: straight into the reader.
  shelf.current = "Shadow Slave";
  shelf.currentPct = 27;
  r = home.onEvent(InputEvent::tap(middleX(card), middleY(card)));
  TEST_ASSERT_EQUAL(Response::Kind::Open, r.kind);
  TEST_ASSERT_EQUAL(screens::kReading, r.target);
  Canvas canvas = portrait();
  home.draw(canvas);
  savePreview(canvas, "home-continue.pbm");

  // Its cover in the frame (flash copy): drawn, framed, text beside it.
  const int coverY = card.y + (card.h - tome::kHomeCoverHeight) / 2;
  const Rect inside{card.x + 10, coverY + 10, tome::kHomeCoverWidth - 20, tome::kHomeCoverHeight - 20};
  TEST_ASSERT_FALSE(anyBlack(canvas, inside));  // no cover yet: the empty frame
  std::vector<uint8_t> bits(tome::kHomeCoverBitsBytes, 0x55);  // a grey-ish pattern
  const Bitmap coverBits{tome::kHomeCoverWidth, tome::kHomeCoverHeight, bits.data()};
  shelf.homeCover = &coverBits;
  canvas = portrait();
  home.draw(canvas);
  TEST_ASSERT_TRUE(anyBlack(canvas, inside));
  savePreview(canvas, "home-cover.pbm");

  // The book is gone (other card): the Library instead.
  shelf.openWorks = false;
  r = home.onEvent(InputEvent::tap(middleX(card), middleY(card)));
  TEST_ASSERT_EQUAL(screens::kLibrary, r.target);
}

void test_home_card_progress_and_chapter() {
  SystemStatus status = monday930pm();
  HomeScreen home(status);
  FakeShelf shelf;
  home.setBookshelf(&shelf, screens::kReading);
  const Rect card = HomeScreen::bookCardArea();
  const int textX = card.x + 76 + 16;
  shelf.current = "Shadow Slave";

  // The bar fills with the percent: at 0% its inside is white, at 100% black.
  const Rect insideStart{textX + 4, card.y + 96, 8, 6};
  shelf.currentPct = 0;
  Canvas canvas = portrait();
  home.draw(canvas);
  TEST_ASSERT_FALSE(anyBlack(canvas, insideStart));
  shelf.currentPct = 100;
  canvas = portrait();
  home.draw(canvas);
  TEST_ASSERT_TRUE(anyBlack(canvas, insideStart));

  // Unknown percent: no bar at all.
  shelf.currentPct = -1;
  canvas = portrait();
  home.draw(canvas);
  TEST_ASSERT_FALSE(anyBlack(canvas, Rect{textX, card.y + 86, card.right() - textX, 24}));

  // With a chapter (EPUB): title, chapter, bar, all inside the card.
  shelf.currentPct = 42;
  shelf.chapter = "Chapter 12: The Dark Sea";
  canvas = portrait();
  home.draw(canvas);
  TEST_ASSERT_TRUE(anyBlack(canvas, Rect{textX, card.y + 70, 200, 20}));  // the chapter line
  TEST_ASSERT_FALSE(anyBlack(canvas, Rect{textX, card.bottom(), card.right() - textX, 6}));  // nothing below
  savePreview(canvas, "home-chapter.pbm");
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_shortcuts_open_their_screens);
  RUN_TEST(test_card_and_tiles);
  RUN_TEST(test_home_draws_the_chosen_picture);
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
  RUN_TEST(test_qs_steps);
  RUN_TEST(test_qs_keys_change_the_light);
  RUN_TEST(test_qs_bar_taps_jump_to_a_cell);
  RUN_TEST(test_qs_buttons);
  RUN_TEST(test_qs_closes_on_tap_below_or_swipe_up);
  RUN_TEST(test_qs_tap_areas_fit_and_do_not_overlap);
  RUN_TEST(test_qs_draws_over_home);
  RUN_TEST(test_settings_defaults_and_sleep_choices);
  RUN_TEST(test_settings_sanitize_fixes_bad_values);
  RUN_TEST(test_text_settings_lists_and_sanitize);
  RUN_TEST(test_settings_screen_sleep_keys);
  RUN_TEST(test_settings_screen_draws);
  RUN_TEST(test_datetime_steps_wrap);
  RUN_TEST(test_datetime_hour_stays_in_am_or_pm);
  RUN_TEST(test_datetime_day_kept_within_month);
  RUN_TEST(test_datetime_save_asks_main_and_goes_back);
  RUN_TEST(test_datetime_starts_from_fallback_when_clock_not_set);
  RUN_TEST(test_datetime_layout_and_draw);
  RUN_TEST(test_settings_date_row_opens_the_page);
  RUN_TEST(test_about_values);
  RUN_TEST(test_about_rows_fit);
  RUN_TEST(test_settings_about_row_opens_the_page);
  RUN_TEST(test_fit_text);
  RUN_TEST(test_files_lists_sorted_and_pages);
  RUN_TEST(test_files_opens_folders_and_back_goes_up);
  RUN_TEST(test_files_back_returns_to_the_folders_page);
  RUN_TEST(test_files_card_problems);
  RUN_TEST(test_files_display_path);
  RUN_TEST(test_files_draws);
  RUN_TEST(test_settings_picture_rows_open_the_pickers);
  RUN_TEST(test_picker_preview_and_use);
  RUN_TEST(test_picker_sleep_covers);
  RUN_TEST(test_picker_use_can_fail);
  RUN_TEST(test_picker_without_pictures);
  RUN_TEST(test_library_lists_books_and_opens_the_tapped_one);
  RUN_TEST(test_library_book_that_cant_open_says_so);
  RUN_TEST(test_library_featured_page);
  RUN_TEST(test_library_grid);
  RUN_TEST(test_library_nothing_opened_yet);
  RUN_TEST(test_library_card_problems_and_empty);
  RUN_TEST(test_home_card_continues_the_current_book);
  RUN_TEST(test_home_card_progress_and_chapter);
  return UNITY_END();
}
