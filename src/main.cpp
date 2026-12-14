// Tome firmware entry point.
//
// Bring-up test for deep sleep and wake.
//
//   Power        go to sleep now
//   (60 s idle)  go to sleep by itself
//   Power while asleep: wake up
//
// Deep sleep switches almost everything off; waking is a full restart, so
// setup() runs again. Only "RTC memory" (marked RTC_DATA_ATTR) survives, and
// the chip's low-power clock keeps counting, so the wake screen can show how
// long it slept and how much battery that used. The e-ink screen keeps the
// sleep screen with no power at all.
//
// The battery test that was here before is in commit 1c93082.

#include <Arduino.h>
#include <BatteryMonitor.h>
#include <BoardConfig.h>
#include <FreeInkDisplay.h>
#include <FrontlightManager.h>
#include <InputManager.h>
#include <PowerManager.h>
#include <XteinkDetect.h>
#include <esp_sleep.h>
#include <sys/time.h>

#include "Canvas.h"
#include "IdleTimer.h"
#include "fonts/NotoSerif32.h"

namespace {

freeink::FreeInkDisplay display(0, 0, 0, 0, 0, 0);  // pins come from BoardConfig::ACTIVE
InputManager input;
FrontlightManager light;
BatteryMonitor battery;
constexpr auto kRotation = tome::Canvas::Rotation::PortraitFlipped;  // upright on the X4 Pro
const tome::Font& kFont = tome::fonts::NotoSerif32;

constexpr uint32_t kIdleSleepMs = 60000;
tome::IdleTimer idle(kIdleSleepMs);

// --- Kept through deep sleep (RTC memory) -----------------------------------------

// RTC_DATA_ATTR memory is reset to zero on every normal start (power-on,
// reset, upload) and kept only through a deep-sleep wake. The magic number is
// a cheap extra check that the record really was saved by this firmware.
constexpr uint32_t kRtcMagic = 0x546F6D65;  // "Tome"

struct SleepRecord {
  uint32_t magic;
  uint32_t boots;          // every start, including wakes
  uint32_t sleeps;         // times Tome went to sleep
  int64_t sleptAtSec;      // clock time when it went to sleep
  int16_t batteryBefore;   // gauge % just before sleeping, -1 if unknown
  uint32_t lastWakeMs;     // previous wake: restart -> screen drawn
  bool lastSleepWasIdle;   // true = auto-sleep, false = Power button
};
RTC_DATA_ATTR SleepRecord rtc;

int64_t nowSec() {
  timeval tv;
  gettimeofday(&tv, nullptr);
  return tv.tv_sec;
}

int batteryPercent() {
  uint16_t pct = 0;
  return battery.readPercentageChecked(pct) ? pct : -1;
}

const char* wakeName(esp_sleep_wakeup_cause_t cause) {
  switch (cause) {
    case ESP_SLEEP_WAKEUP_EXT1: return "Power button";
    case ESP_SLEEP_WAKEUP_UNDEFINED: return "reset / power on";
    default: return "other";
  }
}

// --- Drawing ----------------------------------------------------------------------

void drawLines(const char* const* lines, int count) {
  tome::Canvas canvas(display.getFrameBuffer(), display.getDisplayWidth(),
                      display.getDisplayHeight(), kRotation);
  canvas.clear();
  int y = 70;
  for (int i = 0; i < count; ++i) {
    if (lines[i][0] != '\0') canvas.drawText(kFont, 30, y, lines[i]);
    y += kFont.lineHeight + 8;
  }
  display.displayBuffer(freeink::FreeInkDisplay::FULL_REFRESH);
}

void showWakeScreen(esp_sleep_wakeup_cause_t cause, bool woke) {
  char l[9][48];
  snprintf(l[0], sizeof(l[0]), "Awake");
  snprintf(l[1], sizeof(l[1]), "Woke by: %s", wakeName(cause));
  snprintf(l[2], sizeof(l[2]), "Boot %lu, sleeps %lu", static_cast<unsigned long>(rtc.boots),
           static_cast<unsigned long>(rtc.sleeps));
  if (woke) {
    char d[24];
    tome::formatDuration(static_cast<uint32_t>(nowSec() - rtc.sleptAtSec), d, sizeof(d));
    snprintf(l[3], sizeof(l[3]), "Slept: %s (%s)", d, rtc.lastSleepWasIdle ? "idle" : "button");
    const int after = batteryPercent();
    snprintf(l[4], sizeof(l[4]), "Battery: %d%% -> %d%%", rtc.batteryBefore, after);
    snprintf(l[5], sizeof(l[5]), "Last wake: %lu ms", static_cast<unsigned long>(rtc.lastWakeMs));
  } else {
    snprintf(l[3], sizeof(l[3]), "Battery: %d%%", batteryPercent());
    l[4][0] = l[5][0] = '\0';
  }
  l[6][0] = '\0';
  snprintf(l[7], sizeof(l[7]), "Power: sleep");
  snprintf(l[8], sizeof(l[8]), "Sleeps after 60 s idle");
  const char* lines[9];
  for (int i = 0; i < 9; ++i) lines[i] = l[i];
  drawLines(lines, 9);
}

// --- Going to sleep -----------------------------------------------------------------

[[noreturn]] void goToSleep(bool becauseIdle) {
  rtc.sleeps++;
  rtc.lastSleepWasIdle = becauseIdle;
  rtc.batteryBefore = static_cast<int16_t>(batteryPercent());
  Serial.printf("SLEEP reason=%s battery=%d%% sleeps=%lu\n", becauseIdle ? "idle" : "button",
                rtc.batteryBefore, static_cast<unsigned long>(rtc.sleeps));

  // 1. The sleep screen. E-ink keeps it with no power.
  const char* lines[] = {"Sleeping", "", "Press Power to wake"};
  drawLines(lines, 3);

  // 2. Switch things off, in FreeInk's order: light, display controller,
  //    then the power rails (touch, SD), then the chip itself.
  Serial.flush();
  light.prepareForDeepSleep();
  display.deepSleep();
  freeink::PowerManager::powerDownRailsForSleep();

  // 3. Clock time last, right before sleeping, so "slept for" is accurate.
  rtc.sleptAtSec = nowSec();

  // Waits for the Power button to be let go (or the same press would wake it
  // straight away), arms Power as the wake source, and sleeps. Never returns:
  // waking is a restart.
  freeink::PowerManager::deepSleepUntilPowerButton();
}

bool powerReleasedSinceBoot = false;

}  // namespace

void setup() {
  const auto cause = esp_sleep_get_wakeup_cause();
  const bool woke = cause == ESP_SLEEP_WAKEUP_EXT1 && rtc.magic == kRtcMagic;
  if (rtc.magic != kRtcMagic) {
    rtc = SleepRecord{};
    rtc.magic = kRtcMagic;
    rtc.batteryBefore = -1;
  }
  rtc.boots++;

  BoardConfig::holdPowerRails();
  Serial.begin(115200);
  // The 1.5 s wait for the serial port is only for a normal start, so the
  // wake time measures what a reader would feel.
  if (!woke) delay(1500);
  Serial.printf("Tome: booting (sleep test) wake=%s boot=%lu\n", wakeName(cause),
                static_cast<unsigned long>(rtc.boots));

  light.begin();
  light.setColorTemperature(50);
  light.setBrightness(30);

  freeink::applyXteinkDisplayController();
  display.begin();
  input.begin();

  showWakeScreen(cause, woke);
  const uint32_t wakeMs = millis();
  if (woke) rtc.lastWakeMs = wakeMs;
  Serial.printf("AWAKE screen drawn %lu ms after start\n", static_cast<unsigned long>(wakeMs));

  idle.activity(millis());
}

void loop() {
  input.update();
  const uint32_t now = millis();

  // The press that woke the chip may still be held: only accept Power after
  // it has been seen released once.
  if (!input.isPressed(InputManager::BTN_POWER)) powerReleasedSinceBoot = true;
  if (powerReleasedSinceBoot && input.wasPressed(InputManager::BTN_POWER)) goToSleep(false);

  float nx, ny;
  if (input.wasAnyPressed() || input.wasTouchTap(nx, ny) || input.wasHomeKeyTapped()) {
    idle.activity(now);
  }
  if (idle.expired(now)) goToSleep(true);
  delay(15);
}
