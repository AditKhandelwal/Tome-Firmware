// Tome firmware entry point.
//
// Bring-up test for boot time: how long each start-up step takes, from a
// reset and from a wake out of deep sleep.
//
//   Power   sleep; Power again wakes, and the new boot is timed
//
// Unlike earlier tests there is no 1.5 s wait for the serial port, so the
// numbers are what a reader would feel. Lines printed before the computer
// reconnects are lost, so loop() repeats the BOOT table every 5 s for a minute.
//
// Two clocks:
//   esp_timer_get_time()  microseconds since our app started (after the ROM and
//                         the bootloader), the timeline's zero
//   esp_rtc_get_time_us() the chip's RTC counter. If it restarts at reset, its
//                         value at app start is the ROM + bootloader time. If it
//                         doesn't (it keeps counting through deep sleep), the
//                         number is large and means nothing: shown as "n/a".
//
// The clock test that was here before is in commit 7a75c2b.

#include <Arduino.h>
#include <BoardConfig.h>
#include <FreeInkDisplay.h>
#include <FrontlightManager.h>
#include <InputManager.h>
#include <PowerManager.h>
#include <Rtc.h>
#include <XteinkDetect.h>
#include <esp_rtc_time.h>
#include <esp_sleep.h>
#include <esp_timer.h>

#include "Canvas.h"
#include "Timeline.h"
#include "fonts/NotoSerif32.h"
// The picture is a local file, kept out of git (see .gitignore): draw it only if present.
#if __has_include("images/TestPhoto.h")
#include "images/TestPhoto.h"
#define TOME_HAS_TEST_PHOTO 1
#endif

namespace {

freeink::FreeInkDisplay display(0, 0, 0, 0, 0, 0);  // pins come from BoardConfig::ACTIVE
InputManager input;
FrontlightManager light;
Rtc clockChip;
constexpr auto kRotation = tome::Canvas::Rotation::PortraitFlipped;  // upright on the X4 Pro
const tome::Font& kFont = tome::fonts::NotoSerif32;

tome::Timeline timeline;
uint64_t rtcAtAppStartUs = 0;  // RTC counter when the app started
bool wokeFromSleep = false;

// Just for fun: the user's test picture in the bottom-right corner of every screen
// (made on the computer by tools/imageconvert.py; SD card images are Phase 5).
void drawPhoto(tome::Canvas& canvas) {
#ifdef TOME_HAS_TEST_PHOTO
  const tome::Bitmap& p = tome::images::TestPhoto;
  canvas.drawBitmap(p, canvas.width() - p.width - 8, canvas.height() - p.height - 8);
#else
  (void)canvas;
#endif
}

uint64_t nowUs() { return static_cast<uint64_t>(esp_timer_get_time()); }

// ROM + bootloader time, if the RTC counter restarted at this reset.
bool preAppMs(unsigned long& ms) {
  if (wokeFromSleep || rtcAtAppStartUs > 5000000) return false;  // over 5 s: not since reset
  ms = static_cast<unsigned long>(rtcAtAppStartUs / 1000);
  return true;
}

void printTable() {
  unsigned long pre = 0;
  const bool havePre = preAppMs(pre);
  Serial.printf("BOOT from=%s total_app=%lu ms before_app=%s%lu ms rtc_at_app_start=%llu us\n",
                wokeFromSleep ? "wake" : "reset", static_cast<unsigned long>(timeline.totalUs() / 1000),
                havePre ? "" : "n/a ", havePre ? pre : 0UL, rtcAtAppStartUs);
  char line[48];
  for (int i = 0; i < timeline.count(); ++i) {
    timeline.formatStep(i, line, sizeof(line));
    Serial.printf("  %s\n", line);
  }
}

// The start-up screen: what a real boot would draw first.
void drawStartScreen() {
  tome::Canvas canvas(display.getFrameBuffer(), display.getDisplayWidth(),
                      display.getDisplayHeight(), kRotation);
  canvas.clear();
  canvas.drawText(kFont, 30, 70, "Boot time test");
  canvas.drawText(kFont, 30, 130, wokeFromSleep ? "(woke from sleep)" : "(started from reset)");
  drawPhoto(canvas);
}

// After timing: the results, drawn with a fast refresh (not part of the timing).
void showResults() {
  tome::Canvas canvas(display.getFrameBuffer(), display.getDisplayWidth(),
                      display.getDisplayHeight(), kRotation);
  canvas.clear();
  char s[64];
  int y = 50;
  snprintf(s, sizeof(s), "Boot from %s", wokeFromSleep ? "wake" : "reset");
  canvas.drawText(kFont, 20, y, s);
  y += 46;
  unsigned long pre = 0;
  if (preAppMs(pre)) {
    snprintf(s, sizeof(s), "before app %5lu ms", pre);
    canvas.drawText(kFont, 20, y, s);
    y += 40;
  }
  for (int i = 0; i < timeline.count(); ++i) {
    timeline.formatStep(i, s, sizeof(s));
    canvas.drawText(kFont, 20, y, s);
    y += 40;
  }
  snprintf(s, sizeof(s), "total app %lu ms", static_cast<unsigned long>(timeline.totalUs() / 1000));
  canvas.drawText(kFont, 20, y + 10, s);
  canvas.drawText(kFont, 20, 775, "Power: sleep");
  drawPhoto(canvas);
  display.displayBuffer(freeink::FreeInkDisplay::FAST_REFRESH);
}

[[noreturn]] void goToSleep() {
  tome::Canvas canvas(display.getFrameBuffer(), display.getDisplayWidth(),
                      display.getDisplayHeight(), kRotation);
  canvas.clear();
  canvas.drawText(kFont, 30, 70, "Sleeping");
  canvas.drawText(kFont, 30, 130, "Press Power to wake");
  drawPhoto(canvas);
  display.displayBuffer(freeink::FreeInkDisplay::FULL_REFRESH);
  Serial.println("SLEEP");
  Serial.flush();
  light.prepareForDeepSleep();
  display.deepSleep();
  freeink::PowerManager::powerDownRailsForSleep();
  freeink::PowerManager::deepSleepUntilPowerButton();
}

bool powerReleasedSinceBoot = false;

}  // namespace

void setup() {
  // Zero of the timeline = app start (esp_timer starts at 0 there).
  rtcAtAppStartUs = esp_rtc_get_time_us() - nowUs();
  timeline.start(0);
  timeline.mark("app init", nowUs());  // app start -> setup(): Arduino/IDF init

  wokeFromSleep = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1;

  BoardConfig::holdPowerRails();
  timeline.mark("power rails", nowUs());

  Serial.begin(115200);
  timeline.mark("serial", nowUs());

  // A real boot reads the clock chip to set the time.
  Rtc::DateTime now;
  clockChip.begin();
  clockChip.now(now);
  timeline.mark("clock chip", nowUs());

  light.begin();
  light.setColorTemperature(50);
  light.setBrightness(30);
  timeline.mark("frontlight", nowUs());

  freeink::applyXteinkDisplayController();
  timeline.mark("display detect", nowUs());

  display.begin();
  timeline.mark("display.begin", nowUs());

  input.begin();
  timeline.mark("input.begin", nowUs());

  drawStartScreen();
  timeline.mark("draw", nowUs());

  display.displayBuffer(freeink::FreeInkDisplay::FULL_REFRESH);
  timeline.mark("full refresh", nowUs());

  printTable();
  showResults();
}

void loop() {
  input.update();
  if (!input.isPressed(InputManager::BTN_POWER)) powerReleasedSinceBoot = true;
  if (powerReleasedSinceBoot && input.wasPressed(InputManager::BTN_POWER)) goToSleep();

  // Repeat the table for the first minute, so the log catches it after USB reconnects.
  static unsigned long lastPrint = 0;
  if (millis() < 60000 && millis() - lastPrint >= 5000) {
    lastPrint = millis();
    printTable();
  }
  delay(15);
}
