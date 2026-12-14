// Tome firmware entry point.
//
// Bring-up test for the clock chip (BM8563 at I2C 0x51, through FreeInk's Rtc).
//
//   Screen       the clock chip's time, redrawn each minute
//   Power        sleep; Power again wakes, and the wake screen compares how
//                long the clock chip and the ESP32's own clock say it slept
//
// Serial commands (sent by tools/clock.py, one per line):
//   SET 2026-12-13 21:30:05   set the clock chip; replies "OK SET ..." or "ERR ..."
//   GET                       waits for the chip's next whole second, then
//                             replies "RTC 2026-12-13 21:30:06" at that moment,
//                             so the computer can measure the offset to ~ms
//
// No input task: the clock chip, touch and battery gauge share one I2C bus, so
// loop() talks to them one at a time. No auto-sleep, so clock.py can always
// reach the reader. The ESP32 clock is NOT set from the chip here, on purpose:
// the sleep comparison needs the two to run independently.
//
// The sleep test that was here before is in commit 39ba3d8.

#include <Arduino.h>
#include <BoardConfig.h>
#include <FreeInkDisplay.h>
#include <FrontlightManager.h>
#include <InputManager.h>
#include <PowerManager.h>
#include <Rtc.h>
#include <XteinkDetect.h>
#include <esp_sleep.h>
#include <sys/time.h>

#include <cstring>

#include "CalendarTime.h"
#include "Canvas.h"
#include "fonts/NotoSerif32.h"

namespace {

freeink::FreeInkDisplay display(0, 0, 0, 0, 0, 0);  // pins come from BoardConfig::ACTIVE
InputManager input;
FrontlightManager light;
Rtc clockChip;
constexpr auto kRotation = tome::Canvas::Rotation::PortraitFlipped;  // upright on the X4 Pro
const tome::Font& kFont = tome::fonts::NotoSerif32;

// --- Kept through deep sleep -------------------------------------------------------

constexpr uint32_t kRtcMagic = 0x546F6D65;  // "Tome"
struct SleepRecord {
  uint32_t magic;
  uint32_t sleeps;
  int64_t chipSecAtSleep;  // clock chip, seconds since 1970, at a whole-second tick
  int64_t espUsAtSleep;    // ESP32 clock, microseconds, at that same moment
};
RTC_DATA_ATTR SleepRecord saved;

// --- Clock helpers ------------------------------------------------------------------

tome::CivilTime toCivil(const Rtc::DateTime& d) {
  tome::CivilTime t;
  t.year = d.year;
  t.month = d.month;
  t.day = d.day;
  t.hour = d.hour;
  t.minute = d.minute;
  t.second = d.second;
  return t;
}

Rtc::DateTime toDateTime(const tome::CivilTime& t) {
  Rtc::DateTime d;
  d.year = static_cast<uint16_t>(t.year);
  d.month = static_cast<uint8_t>(t.month);
  d.day = static_cast<uint8_t>(t.day);
  d.hour = static_cast<uint8_t>(t.hour);
  d.minute = static_cast<uint8_t>(t.minute);
  d.second = static_cast<uint8_t>(t.second);
  d.weekday = static_cast<uint8_t>(tome::weekdayOf(t));
  return d;
}

int64_t espMicros() {
  timeval tv;
  gettimeofday(&tv, nullptr);
  return static_cast<int64_t>(tv.tv_sec) * 1000000 + tv.tv_usec;
}

// Read the chip, then poll it every 2 ms until the seconds digit changes, and
// return the time right at that tick. The chip only counts whole seconds; the
// tick is the one moment we know its time to within a few milliseconds.
bool readOnTick(tome::CivilTime& out) {
  Rtc::DateTime first;
  if (!clockChip.now(first)) return false;
  const unsigned long start = millis();
  Rtc::DateTime d;
  while (millis() - start < 1100) {
    if (!clockChip.now(d)) return false;
    if (d.second != first.second) {
      out = toCivil(d);
      return true;
    }
    delay(2);
  }
  return false;  // no tick within 1.1 s: the chip is not counting
}

// --- Screen ---------------------------------------------------------------------------

const char* const kWeekdays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

bool woke = false;
double wakeChipSec = 0, wakeEspSec = 0;  // how long each clock says the sleep was
int shownMinute = -1;

void show(freeink::FreeInkDisplay::RefreshMode mode) {
  tome::Canvas canvas(display.getFrameBuffer(), display.getDisplayWidth(),
                      display.getDisplayHeight(), kRotation);
  canvas.clear();
  const int x = 30;
  char s[64];

  canvas.drawText(kFont, x, 70, "Clock test");
  Rtc::DateTime d;
  if (!clockChip.present()) {
    canvas.drawText(kFont, x, 170, "Clock chip not found");
  } else if (!clockChip.now(d)) {
    canvas.drawText(kFont, x, 170, "Clock not set");
    canvas.drawText(kFont, x, 220, "(run tools/clock.py set)");
  } else {
    const tome::CivilTime t = toCivil(d);
    snprintf(s, sizeof(s), "%02d:%02d", t.hour, t.minute);
    canvas.drawText(kFont, x, 170, s);
    snprintf(s, sizeof(s), "%s %04d-%02d-%02d", kWeekdays[tome::weekdayOf(t)], t.year, t.month, t.day);
    canvas.drawText(kFont, x, 220, s);
    shownMinute = t.minute;
  }

  if (woke) {
    canvas.drawText(kFont, x, 340, "Last sleep:");
    snprintf(s, sizeof(s), "Clock chip: %.1f s", wakeChipSec);
    canvas.drawText(kFont, x, 390, s);
    snprintf(s, sizeof(s), "ESP32: %.1f s", wakeEspSec);
    canvas.drawText(kFont, x, 440, s);
    if (wakeChipSec > 0) {
      snprintf(s, sizeof(s), "ESP32 off by %+.2f%%", (wakeEspSec - wakeChipSec) * 100.0 / wakeChipSec);
      canvas.drawText(kFont, x, 490, s);
    }
  }
  canvas.drawText(kFont, x, 775, "Power: sleep");
  display.displayBuffer(mode);
}

// --- Serial commands ------------------------------------------------------------------

char lineBuf[64];
size_t lineLen = 0;

void handleLine(const char* line) {
  tome::CivilTime t;
  char iso[24];
  if (strncmp(line, "SET ", 4) == 0) {
    if (!tome::parseSetCommand(line, t)) {
      Serial.println("ERR bad SET (want: SET YYYY-MM-DD HH:MM:SS)");
    } else if (!clockChip.set(toDateTime(t))) {
      Serial.println("ERR clock chip write failed");
    } else {
      tome::formatIso(t, iso, sizeof(iso));
      Serial.printf("OK SET %s\n", iso);
      show(freeink::FreeInkDisplay::FAST_REFRESH);
    }
  } else if (strcmp(line, "GET") == 0) {
    if (readOnTick(t)) {
      tome::formatIso(t, iso, sizeof(iso));
      Serial.printf("RTC %s\n", iso);
    } else {
      Serial.println("RTC NOTSET");
    }
  } else if (line[0] != '\0') {
    Serial.printf("ERR unknown command: %s\n", line);
  }
}

void readSerial() {
  while (Serial.available()) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\r') continue;
    if (c == '\n') {
      lineBuf[lineLen] = '\0';
      handleLine(lineBuf);
      lineLen = 0;
    } else if (lineLen < sizeof(lineBuf) - 1) {
      lineBuf[lineLen++] = c;
    }
  }
}

// --- Sleep ----------------------------------------------------------------------------

[[noreturn]] void goToSleep() {
  const char* lines[] = {"Sleeping", "Press Power to wake"};
  tome::Canvas canvas(display.getFrameBuffer(), display.getDisplayWidth(),
                      display.getDisplayHeight(), kRotation);
  canvas.clear();
  canvas.drawText(kFont, 30, 70, lines[0]);
  canvas.drawText(kFont, 30, 130, lines[1]);
  display.displayBuffer(freeink::FreeInkDisplay::FULL_REFRESH);

  // Note both clocks at the same instant: a whole-second tick of the chip.
  tome::CivilTime t;
  if (readOnTick(t)) {
    saved.chipSecAtSleep = tome::toEpochSeconds(t);
    saved.espUsAtSleep = espMicros();
  } else {
    saved.chipSecAtSleep = 0;
  }
  saved.sleeps++;
  Serial.printf("SLEEP sleeps=%lu\n", static_cast<unsigned long>(saved.sleeps));
  Serial.flush();

  light.prepareForDeepSleep();
  display.deepSleep();
  freeink::PowerManager::powerDownRailsForSleep();
  freeink::PowerManager::deepSleepUntilPowerButton();
}

bool powerReleasedSinceBoot = false;

}  // namespace

void setup() {
  const bool wokeByButton = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1;
  if (saved.magic != kRtcMagic) {
    saved = SleepRecord{};
    saved.magic = kRtcMagic;
  }

  BoardConfig::holdPowerRails();
  Serial.begin(115200);
  if (!wokeByButton) delay(1500);  // give the computer a moment to open the serial port
  Serial.println("Tome: booting (clock test)");

  const bool chipFound = clockChip.begin();
  Rtc::DateTime d;
  const bool running = chipFound && clockChip.now(d);
  Serial.printf("CLOCK found=%d running=%d\n", chipFound ? 1 : 0, running ? 1 : 0);

  // Compare the two clocks across the sleep we just woke from.
  tome::CivilTime t;
  if (wokeByButton && saved.chipSecAtSleep != 0 && readOnTick(t)) {
    const int64_t espUs = espMicros();
    woke = true;
    wakeChipSec = static_cast<double>(tome::toEpochSeconds(t) - saved.chipSecAtSleep);
    wakeEspSec = static_cast<double>(espUs - saved.espUsAtSleep) / 1e6;
    Serial.printf("WAKE chip=%.3f s esp=%.3f s\n", wakeChipSec, wakeEspSec);
  }

  light.begin();
  light.setColorTemperature(50);
  light.setBrightness(30);

  freeink::applyXteinkDisplayController();
  display.begin();
  input.begin();
  show(freeink::FreeInkDisplay::FULL_REFRESH);
  Serial.println("Tome: ready. Commands: SET YYYY-MM-DD HH:MM:SS, GET");
}

void loop() {
  input.update();
  if (!input.isPressed(InputManager::BTN_POWER)) powerReleasedSinceBoot = true;
  if (powerReleasedSinceBoot && input.wasPressed(InputManager::BTN_POWER)) goToSleep();

  readSerial();

  // Redraw when the minute changes (checked once a second).
  static unsigned long lastCheck = 0;
  if (millis() - lastCheck >= 1000) {
    lastCheck = millis();
    Rtc::DateTime d;
    if (clockChip.now(d) && d.minute != shownMinute) show(freeink::FreeInkDisplay::FAST_REFRESH);
  }
  delay(15);
}
