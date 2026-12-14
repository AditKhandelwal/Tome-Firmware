// Tome firmware entry point.
//
// Bring-up test: start the display, draw "Hello from Tome" with Tome's own
// Canvas and font, and refresh the screen once. Then print a heartbeat over
// USB serial so we can see the program is still running.

#include <Arduino.h>
#include <BoardConfig.h>
#include <FreeInkDisplay.h>
#include <XteinkDetect.h>

#include "Canvas.h"
#include "fonts/NotoSerif32.h"

namespace {

// Pins come from FreeInk's X4 Pro board profile (BoardConfig::ACTIVE), so the
// constructor arguments are unused placeholders.
freeink::FreeInkDisplay display(0, 0, 0, 0, 0, 0);

// Checked on the device (2026-12-13): Portrait shows upside down on the
// X4 Pro, so PortraitFlipped is upright.
constexpr auto kRotation = tome::Canvas::Rotation::PortraitFlipped;

// Print what chip and memory Tome is running on. ESP is the Arduino-ESP32
// helper object for asking the chip about itself.
void logChipInfo() {
  Serial.printf("Tome: chip %s rev %u, %u cores at %u MHz\n", ESP.getChipModel(),
                ESP.getChipRevision(), ESP.getChipCores(), ESP.getCpuFreqMHz());
  Serial.printf("Tome: flash %u MB, PSRAM %u MB\n", ESP.getFlashChipSize() / (1024 * 1024),
                ESP.getPsramSize() / (1024 * 1024));
  Serial.printf("Tome: free RAM %u KB (internal), %u KB (PSRAM)\n", ESP.getFreeHeap() / 1024,
                ESP.getFreePsram() / 1024);
  Serial.printf("Tome: ESP-IDF %s\n", ESP.getSdkVersion());
}

// Draw text centered horizontally, with its baseline at y.
void drawCentered(tome::Canvas& canvas, int baselineY, const char* text) {
  const int x = (canvas.width() - tome::Canvas::textWidth(tome::fonts::NotoSerif32, text)) / 2;
  canvas.drawText(tome::fonts::NotoSerif32, x, baselineY, text);
}

}  // namespace

void setup() {
  // 1. Turn on the board's power rails (on the X4 Pro this powers the screen).
  BoardConfig::holdPowerRails();

  Serial.begin(115200);
  delay(1500);  // give the computer a moment to open the USB serial port
  Serial.println("Tome: booting");
  logChipInfo();

  // 2. Find out which screen controller this unit has, then start the display.
  const bool switched = freeink::applyXteinkDisplayController();
  display.begin();
  Serial.printf("Tome: display controller %s (switched: %s), %ux%u\n",
                display.getControllerName() ? display.getControllerName() : "unknown",
                switched ? "yes" : "no", display.getDisplayWidth(), display.getDisplayHeight());

  // 3. Draw into the framebuffer with Tome's Canvas.
  tome::Canvas canvas(display.getFrameBuffer(), display.getDisplayWidth(),
                      display.getDisplayHeight(), kRotation);
  canvas.clear();
  drawCentered(canvas, 340, "Tome is alive!");
  drawCentered(canvas, 400, "Phase 1: the display works");
  drawCentered(canvas, 460, "Next up: buttons & touch");

  // A small mark in the logical top-left corner, to check rotation.
  canvas.drawText(tome::fonts::NotoSerif32, 10, 40, "^ top");

  // 4. Send the framebuffer to the panel. A full refresh flashes black and
  //    white a few times but leaves no ghosting.
  display.displayBuffer(freeink::FreeInkDisplay::FULL_REFRESH);
  Serial.println("Tome: screen refreshed");
}

void loop() {
  // The e-ink screen keeps its image with no power, so there's nothing to redraw.
  Serial.printf("Tome: running, uptime %lu s\n", millis() / 1000);
  delay(5000);
}
