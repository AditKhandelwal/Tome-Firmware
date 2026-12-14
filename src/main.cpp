// Tome firmware entry point.
//
// Bring-up test for the battery: is the gauge's percentage believable, does the
// voltage match it, and does the charging signal follow the USB cable?
//
// Every 10 s it reads FreeInk's BatteryMonitor (CW2017 gauge at I2C 0x63 for
// % and mV, GPIO21 for charging) and logs a BATTERY line over serial. The
// screen is redrawn when something visible changes.
//
//   Right   redraw now
//
// No input task here, on purpose: the gauge shares the I2C bus with the touch
// chip, and two tasks talking on one bus at once can garble each other's
// messages. loop() reads the buttons and the battery one after the other.
//
// The SD card test that was here before is in commit 405d003.

#include <Arduino.h>
#include <BatteryMonitor.h>
#include <BoardConfig.h>
#include <FreeInkDisplay.h>
#include <FrontlightManager.h>
#include <InputManager.h>
#include <XteinkDetect.h>

#include "Canvas.h"
#include "fonts/NotoSerif32.h"

namespace {

freeink::FreeInkDisplay display(0, 0, 0, 0, 0, 0);  // pins come from BoardConfig::ACTIVE
InputManager input;
FrontlightManager light;
BatteryMonitor battery;  // the X4 Pro profile picks the CW2017 gauge and GPIO21
constexpr auto kRotation = tome::Canvas::Rotation::PortraitFlipped;  // upright on the X4 Pro
const tome::Font& kFont = tome::fonts::NotoSerif32;

constexpr unsigned long kSampleMs = 10000;

// What the screen currently shows, to redraw only on a visible change.
struct Shown {
  bool valid = false;
  uint16_t percent = 0;
  uint16_t millivolts = 0;
  bool chargingKnown = false;
  bool charging = false;
};

BatteryMonitor::Status last;
Shown shown;
int samples = 0;
int chargeChanges = 0;
unsigned long lastSampleMs = 0;

const char* chargingText(const BatteryMonitor::Status& s) {
  if (!s.chargingKnown) return "unknown";
  return s.charging ? "yes" : "no";
}

void sample() {
  const bool hadSample = samples > 0;
  const bool wasCharging = last.charging;
  last = battery.readStatus();
  ++samples;
  if (hadSample && last.chargingKnown && last.charging != wasCharging) {
    ++chargeChanges;
    Serial.printf("CHARGE %s at %lu s\n", last.charging ? "started" : "stopped", millis() / 1000);
  }
  Serial.printf("BATTERY t=%lu s pct=%u%s mv=%u%s fromVoltage=%u%% charging=%s gpio21=%d\n",
                millis() / 1000, last.percentage, last.percentageKnown ? "" : "(?)",
                last.millivolts, last.millivoltsKnown ? "" : "(?)",
                BatteryMonitor::percentageFromMillivolts(last.millivolts), chargingText(last),
                digitalRead(BoardConfig::ACTIVE.batteryChargeStatus));
}

bool visibleChange() {
  if (!shown.valid) return true;
  const int mvDelta = static_cast<int>(last.millivolts) - static_cast<int>(shown.millivolts);
  return last.percentage != shown.percent || last.charging != shown.charging ||
         last.chargingKnown != shown.chargingKnown || mvDelta >= 20 || mvDelta <= -20;
}

void show(freeink::FreeInkDisplay::RefreshMode mode) {
  tome::Canvas canvas(display.getFrameBuffer(), display.getDisplayWidth(),
                      display.getDisplayHeight(), kRotation);
  canvas.clear();
  const int x = 30;
  int y = 70;
  char s[64];
  auto line = [&](const char* text) {
    canvas.drawText(kFont, x, y, text);
    y += kFont.lineHeight + 10;
  };

  line("Battery test");
  y += 20;
  if (last.percentageKnown) {
    snprintf(s, sizeof(s), "Gauge: %u%%", last.percentage);
  } else {
    snprintf(s, sizeof(s), "Gauge: no reading");
  }
  line(s);
  snprintf(s, sizeof(s), "Voltage: %u mV", last.millivolts);
  line(s);
  snprintf(s, sizeof(s), "From voltage: %u%%", BatteryMonitor::percentageFromMillivolts(last.millivolts));
  line(s);
  snprintf(s, sizeof(s), "Charging: %s", chargingText(last));
  line(s);
  y += 20;
  snprintf(s, sizeof(s), "Samples: %d", samples);
  line(s);
  snprintf(s, sizeof(s), "Charge changes: %d", chargeChanges);
  line(s);
  snprintf(s, sizeof(s), "Up: %lu min", millis() / 60000);
  line(s);

  canvas.drawText(kFont, x, 730, "Plug / unplug the cable");
  canvas.drawText(kFont, x, 775, "Right: redraw");
  display.displayBuffer(mode);

  shown.valid = true;
  shown.percent = last.percentage;
  shown.millivolts = last.millivolts;
  shown.charging = last.charging;
  shown.chargingKnown = last.chargingKnown;
}

}  // namespace

void setup() {
  BoardConfig::holdPowerRails();
  Serial.begin(115200);
  delay(1500);  // give the computer a moment to open the USB serial port
  Serial.println("Tome: booting (battery test)");

  light.begin();
  light.setColorTemperature(50);
  light.setBrightness(30);

  freeink::applyXteinkDisplayController();
  display.begin();
  input.begin();

  sample();
  lastSampleMs = millis();
  show(freeink::FreeInkDisplay::FULL_REFRESH);
  Serial.println("Tome: ready. Plug / unplug the cable; Right = redraw");
}

void loop() {
  input.update();
  const bool redrawNow =
      input.wasPressed(InputManager::BTN_DOWN) || input.wasPressed(InputManager::BTN_RIGHT);

  if (millis() - lastSampleMs >= kSampleMs) {
    lastSampleMs = millis();
    sample();
    if (visibleChange()) show(freeink::FreeInkDisplay::FAST_REFRESH);
  }
  if (redrawNow) {
    sample();
    show(freeink::FreeInkDisplay::FAST_REFRESH);
  }
  delay(15);
}
