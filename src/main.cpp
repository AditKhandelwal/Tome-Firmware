// Tome firmware entry point.
//
// Bring-up test for the frontlight: two touch sliders, Brightness and Warmth.
//
//   Tap a bar     set that bar to where you tapped (and select it)
//   Right / Left  one step up / down on the selected bar
//                 (steps of 1 below 10%, so the dim end can be set exactly)
//   Home tap      select the other bar
//   Home hold     light off / on
//
// The light changes first and the screen refreshes after, so the light
// responds at once even though the e-ink redraw takes ~0.56 s.
// Every change is logged over serial.
//
// FreeInk's FrontlightManager drives the two LED strings with PWM. Its notes
// say cool = GPIO8 and warm = GPIO9 on the X4 Pro; this test checks that.
//
// The refresh test that was here before is in commit 5b75ee8.

#include <Arduino.h>
#include <BoardConfig.h>
#include <FreeInkDisplay.h>
#include <FrontlightManager.h>
#include <InputManager.h>
#include <XteinkDetect.h>
#include <freertos/queue.h>

#include "Canvas.h"
#include "InputEvent.h"
#include "Slider.h"
#include "TouchMapper.h"
#include "fonts/NotoSerif32.h"

namespace {

using Mode = freeink::FreeInkDisplay::RefreshMode;

freeink::FreeInkDisplay display(0, 0, 0, 0, 0, 0);  // pins come from BoardConfig::ACTIVE
InputManager input;
FrontlightManager light;
constexpr auto kRotation = tome::Canvas::Rotation::PortraitFlipped;  // upright on the X4 Pro
const tome::Font& kFont = tome::fonts::NotoSerif32;

// --- Producer: input task (side buttons, home key and taps) -----------------------

QueueHandle_t eventQueue = nullptr;
tome::TouchMapper* touchMapper = nullptr;

void send(const tome::InputEvent& e) { xQueueSend(eventQueue, &e, 0); }

void inputTask(void*) {
  for (;;) {
    input.update();
    if (input.wasPressed(InputManager::BTN_UP) || input.wasPressed(InputManager::BTN_LEFT))
      send(tome::InputEvent::press(tome::Button::Left));
    if (input.wasPressed(InputManager::BTN_DOWN) || input.wasPressed(InputManager::BTN_RIGHT))
      send(tome::InputEvent::press(tome::Button::Right));
    if (input.wasHomeKeyTapped()) send(tome::InputEvent::press(tome::Button::Home));
    if (input.wasHomeKeyLongPressed()) send(tome::InputEvent::longPress(tome::Button::Home));

    // Taps only. A drag along the bar arrives as a swipe, which this test
    // ignores (FreeInk's advice: check swipes first, so they don't count as taps).
    float nx, ny, nx1, ny1;
    if (input.wasSwipe(nx, ny, nx1, ny1)) {
      // ignored
    } else if (input.wasTouchTap(nx, ny)) {
      int x, y;
      touchMapper->toLogical(nx, ny, x, y);
      send(tome::InputEvent::tap(x, y));
    }
    vTaskDelay(pdMS_TO_TICKS(15));
  }
}

// --- Test state --------------------------------------------------------------------

enum Bar { BrightnessBar = 0, WarmthBar = 1 };

const tome::Slider kBars[2] = {
    {40, 200, 400, 60},  // Brightness
    {40, 410, 400, 60},  // Warmth (0 = cool, 100 = warm)
};
constexpr int kTapSlack = 30;  // fingers land ~20 px off on this screen

int values[2] = {30, 50};  // brightness %, warmth %
Bar selected = BrightnessBar;
bool lightOn = true;

// Send the current values to the LEDs.
void applyLight(const char* via) {
  light.setColorTemperature(static_cast<uint8_t>(values[WarmthBar]));
  light.setBrightness(static_cast<uint8_t>(lightOn ? values[BrightnessBar] : 0));
  Serial.printf("LIGHT brightness=%d warmth=%d on=%d via=%s\n", values[BrightnessBar],
                values[WarmthBar], lightOn ? 1 : 0, via);
}

// --- Drawing -----------------------------------------------------------------------

void fillRect(tome::Canvas& canvas, int x, int y, int w, int h) {
  for (int yy = y; yy < y + h; ++yy)
    for (int xx = x; xx < x + w; ++xx) canvas.setPixel(xx, yy, true);
}

// A bar: a 3 px outline, filled from the left up to the value.
void drawBar(tome::Canvas& canvas, const tome::Slider& s, int value) {
  constexpr int t = 3;
  fillRect(canvas, s.x, s.y, s.width, t);                 // top
  fillRect(canvas, s.x, s.y + s.height - t, s.width, t);  // bottom
  fillRect(canvas, s.x, s.y, t, s.height);                // left
  fillRect(canvas, s.x + s.width - t, s.y, t, s.height);  // right
  fillRect(canvas, s.x, s.y, s.fillWidth(value), s.height);
}

void show(Mode mode = freeink::FreeInkDisplay::FAST_REFRESH) {
  tome::Canvas canvas(display.getFrameBuffer(), display.getDisplayWidth(),
                      display.getDisplayHeight(), kRotation);
  canvas.clear();
  canvas.drawText(kFont, 40, 70, "Frontlight test");

  char label[40];
  snprintf(label, sizeof(label), "%sBrightness %d%%", selected == BrightnessBar ? "> " : "",
           values[BrightnessBar]);
  canvas.drawText(kFont, 40, 180, label);
  drawBar(canvas, kBars[BrightnessBar], values[BrightnessBar]);

  snprintf(label, sizeof(label), "%sWarmth %d%%", selected == WarmthBar ? "> " : "",
           values[WarmthBar]);
  canvas.drawText(kFont, 40, 390, label);
  drawBar(canvas, kBars[WarmthBar], values[WarmthBar]);
  canvas.drawText(kFont, 40, 510, "cool");
  canvas.drawText(kFont, 440 - tome::Canvas::textWidth(kFont, "warm"), 510, "warm");

  canvas.drawText(kFont, 40, 600, lightOn ? "Light: on" : "Light: off");
  canvas.drawText(kFont, 40, 700, "Tap a bar, or Left/Right");
  canvas.drawText(kFont, 40, 750, "Home: switch  Hold: off");

  display.displayBuffer(mode);
}

// --- Consumer ----------------------------------------------------------------------

void handle(const tome::InputEvent& e) {
  if (e.type == tome::EventType::Tap) {
    for (int b = 0; b < 2; ++b) {
      if (!kBars[b].contains(e.x, e.y, kTapSlack)) continue;
      selected = static_cast<Bar>(b);
      values[b] = kBars[b].valueAt(e.x);
      if (b == BrightnessBar) lightOn = true;  // touching brightness turns the light on
      Serial.printf("TAP x=%d y=%d -> bar=%d value=%d\n", e.x, e.y, b, values[b]);
      applyLight("tap");
      show();
      return;
    }
    Serial.printf("TAP x=%d y=%d (not on a bar)\n", e.x, e.y);
  } else if (e.type == tome::EventType::ButtonPress &&
             (e.button == tome::Button::Right || e.button == tome::Button::Left)) {
    values[selected] = tome::stepPercent(values[selected], e.button == tome::Button::Right);
    if (selected == BrightnessBar) lightOn = true;
    applyLight("button");
    show();
  } else if (e.type == tome::EventType::ButtonPress && e.button == tome::Button::Home) {
    selected = (selected == BrightnessBar) ? WarmthBar : BrightnessBar;
    show();
  } else if (e.type == tome::EventType::ButtonLongPress && e.button == tome::Button::Home) {
    lightOn = !lightOn;
    applyLight("hold");
    show();
  }
}

}  // namespace

void setup() {
  BoardConfig::holdPowerRails();
  Serial.begin(115200);
  delay(1500);  // give the computer a moment to open the USB serial port
  Serial.println("Tome: booting (frontlight test)");

  freeink::applyXteinkDisplayController();
  display.begin();

  input.begin();
  static tome::TouchMapper mapper(display.getDisplayWidth(), display.getDisplayHeight(), kRotation);
  touchMapper = &mapper;
  eventQueue = xQueueCreate(32, sizeof(tome::InputEvent));
  xTaskCreate(inputTask, "tome_input", 4096, nullptr, 2, nullptr);

  light.begin();
  Serial.printf("Tome: frontlight present=%d warm/cool=%d\n", light.present() ? 1 : 0,
                light.hasColorTemperature() ? 1 : 0);
  applyLight("boot");

  show(freeink::FreeInkDisplay::FULL_REFRESH);  // start from a clean screen
  Serial.println("Tome: ready");
}

void loop() {
  tome::InputEvent e;
  if (xQueueReceive(eventQueue, &e, 0) == pdTRUE) handle(e);
  delay(10);
}
