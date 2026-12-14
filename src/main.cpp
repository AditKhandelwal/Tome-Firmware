// Tome firmware entry point.
//
// Bring-up test for input: buttons, the home key and the touchscreen.
//
//   1. Guided test: five targets (four corners and the center). Tap each cross;
//      Tome logs where the target was and where the tap landed, then works out
//      whether the touch layer is mirrored compared with the display.
//   2. Free mode: every input event is shown on screen and logged over serial.
//
// Input is read by Tome's own background task (the "producer"), which turns
// FreeInk's reports into Tome InputEvents and puts them in a queue. loop() (the
// "consumer") takes them out after each screen refresh, so nothing is lost
// while the e-ink panel is busy.

#include <Arduino.h>
#include <BoardConfig.h>
#include <FreeInkDisplay.h>
#include <InputManager.h>
#include <XteinkDetect.h>
#include <freertos/queue.h>

#include <cstdlib>
#include <cstring>

#include "Canvas.h"
#include "InputEvent.h"
#include "TouchMapper.h"
#include "fonts/NotoSerif32.h"

namespace {

// --- Hardware --------------------------------------------------------------------

// Pins come from FreeInk's X4 Pro board profile (BoardConfig::ACTIVE), so the
// constructor arguments are unused placeholders.
freeink::FreeInkDisplay display(0, 0, 0, 0, 0, 0);
InputManager input;

// Checked on the device (2026-12-13): Portrait shows upside down on the
// X4 Pro, so PortraitFlipped is upright.
constexpr auto kRotation = tome::Canvas::Rotation::PortraitFlipped;

const tome::Font& kFont = tome::fonts::NotoSerif32;

// --- Producer: the input task ------------------------------------------------------

// What goes through the queue: Tome's event plus FreeInk's raw touch
// positions (0..1, physical frame), kept for the log and the mirror check.
struct QueuedEvent {
  tome::InputEvent event;
  float nx0 = 0, ny0 = 0;  // tap / long touch position, or swipe start
  float nx1 = 0, ny1 = 0;  // swipe end
};

QueueHandle_t eventQueue = nullptr;
tome::TouchMapper* touchMapper = nullptr;

void send(const QueuedEvent& q) {
  // Wait 0 ticks: if the queue is ever full, drop the event rather than
  // block the input task.
  xQueueSend(eventQueue, &q, 0);
}

void sendTouch(tome::InputEvent (*make)(int, int), float nx, float ny) {
  int x, y;
  touchMapper->toLogical(nx, ny, x, y);
  QueuedEvent q{make(x, y)};
  q.nx0 = nx;
  q.ny0 = ny;
  send(q);
}

// Runs forever on its own FreeRTOS task, every 15 ms.
void inputTask(void*) {
  for (;;) {
    input.update();  // FreeInk reads the buttons and the touch chip

    // Side buttons. FreeInk's X4 Pro profile reports Left as UP and Right as
    // DOWN (previous / next page); accept LEFT / RIGHT too in case that changes.
    if (input.wasPressed(InputManager::BTN_UP) || input.wasPressed(InputManager::BTN_LEFT))
      send({tome::InputEvent::press(tome::Button::Left)});
    if (input.wasPressed(InputManager::BTN_DOWN) || input.wasPressed(InputManager::BTN_RIGHT))
      send({tome::InputEvent::press(tome::Button::Right)});
    if (input.wasPressed(InputManager::BTN_POWER))
      send({tome::InputEvent::press(tome::Button::Power)});

    // Home key: a touch-sensitive spot read by the touch chip, not a button.
    if (input.wasHomeKeyTapped()) send({tome::InputEvent::press(tome::Button::Home)});
    if (input.wasHomeKeyLongPressed()) send({tome::InputEvent::longPress(tome::Button::Home)});

    // Touchscreen. A long touch fires while the finger is still down;
    // suppressing the rest of that contact stops it also counting as a tap.
    float nx, ny, nx1, ny1;
    if (input.wasTouchLongPress(nx, ny)) {
      sendTouch(tome::InputEvent::longTouch, nx, ny);
      input.suppressTouchContact();
    }
    // Check swipes before taps (FreeInk's advice): a swipe also ends a touch.
    if (input.wasSwipe(nx, ny, nx1, ny1)) {
      QueuedEvent q{tome::InputEvent::swipe(touchMapper->swipeDirection(nx, ny, nx1, ny1))};
      q.nx0 = nx;
      q.ny0 = ny;
      q.nx1 = nx1;
      q.ny1 = ny1;
      send(q);
    } else if (input.wasTouchTap(nx, ny)) {
      sendTouch(tome::InputEvent::tap, nx, ny);
    }

    vTaskDelay(pdMS_TO_TICKS(15));  // sleep this task; other tasks run meanwhile
  }
}

// --- Drawing helpers ---------------------------------------------------------------

void drawCentered(tome::Canvas& canvas, int baselineY, const char* text) {
  const int x = (canvas.width() - tome::Canvas::textWidth(kFont, text)) / 2;
  canvas.drawText(kFont, x, baselineY, text);
}

void fillRect(tome::Canvas& canvas, int x, int y, int w, int h) {
  for (int yy = y; yy < y + h; ++yy)
    for (int xx = x; xx < x + w; ++xx) canvas.setPixel(xx, yy, true);
}

// A plus sign centered on (x, y).
void drawCross(tome::Canvas& canvas, int x, int y, int size, int thickness) {
  fillRect(canvas, x - size, y - thickness / 2, 2 * size + 1, thickness);
  fillRect(canvas, x - thickness / 2, y - size, thickness, 2 * size + 1);
}

// --- Guided test -------------------------------------------------------------------

struct Target {
  const char* name;
  int x, y;  // logical pixels
};

constexpr Target kTargets[] = {
    {"top left", 50, 50},
    {"top right", 430, 50},
    {"bottom left", 50, 750},
    {"bottom right", 430, 750},
    {"center", 240, 400},
};
constexpr int kTargetCount = sizeof(kTargets) / sizeof(kTargets[0]);

// Raw positions of the tap on each target, for the mirror check.
float tapNx[kTargetCount];
float tapNy[kTargetCount];
int targetIndex = 0;  // == kTargetCount once the guided test is done

// Mirror check result, shown in free mode.
bool bestMirrorX = false;
bool bestMirrorY = false;
int bestError = 0;

void runMirrorCheck(int width, int height) {
  Serial.println("RESULT: mirror check (average distance from targets, pixels)");
  int best = -1;
  for (int combo = 0; combo < 4; ++combo) {
    const bool mx = combo & 1;
    const bool my = combo & 2;
    tome::TouchMapper mapper(width, height, kRotation, mx, my);
    long total = 0;
    for (int i = 0; i < kTargetCount; ++i) {
      int x, y;
      mapper.toLogical(tapNx[i], tapNy[i], x, y);
      total += std::abs(x - kTargets[i].x) + std::abs(y - kTargets[i].y);
    }
    const int average = static_cast<int>(total / kTargetCount);
    Serial.printf("RESULT:   mirrorX=%d mirrorY=%d -> %d px\n", mx, my, average);
    if (best < 0 || average < best) {
      best = average;
      bestMirrorX = mx;
      bestMirrorY = my;
    }
  }
  bestError = best;
  Serial.printf("RESULT: best is mirrorX=%d mirrorY=%d (%d px average)\n", bestMirrorX, bestMirrorY,
                bestError);
}

// --- Free mode history ---------------------------------------------------------------

constexpr int kHistory = 9;
char history[kHistory][40];  // newest first
int historyCount = 0;
int lastTapX = -1, lastTapY = -1;

void remember(const char* text) {
  for (int i = kHistory - 1; i > 0; --i) std::strcpy(history[i], history[i - 1]);
  std::strncpy(history[0], text, sizeof(history[0]) - 1);
  history[0][sizeof(history[0]) - 1] = '\0';
  if (historyCount < kHistory) ++historyCount;
}

// --- Screens -------------------------------------------------------------------------

void drawGuidedScreen(tome::Canvas& canvas) {
  const Target& t = kTargets[targetIndex];
  char line[48];
  drawCentered(canvas, 300, "Input test");
  snprintf(line, sizeof(line), "Tap the cross (%d/%d)", targetIndex + 1, kTargetCount);
  drawCentered(canvas, 360, line);
  drawCentered(canvas, 470, t.name);
  drawCross(canvas, t.x, t.y, 22, 4);
}

void drawFreeScreen(tome::Canvas& canvas) {
  char line[48];
  drawCentered(canvas, 50, "Input test: free mode");
  snprintf(line, sizeof(line), "Mirror X %s, Y %s (%d px)", bestMirrorX ? "yes" : "no",
           bestMirrorY ? "yes" : "no", bestError);
  drawCentered(canvas, 100, line);
  for (int x = 30; x < canvas.width() - 30; ++x) canvas.setPixel(x, 120, true);

  int y = 170;
  for (int i = 0; i < historyCount; ++i) {
    canvas.drawText(kFont, 30, y, history[i]);
    y += kFont.lineHeight;
  }
  if (lastTapX >= 0) drawCross(canvas, lastTapX, lastTapY, 16, 3);
}

void redraw(freeink::FreeInkDisplay::RefreshMode mode) {
  tome::Canvas canvas(display.getFrameBuffer(), display.getDisplayWidth(),
                      display.getDisplayHeight(), kRotation);
  canvas.clear();
  if (targetIndex < kTargetCount) {
    drawGuidedScreen(canvas);
  } else {
    drawFreeScreen(canvas);
  }
  display.displayBuffer(mode);
}

// --- Consumer: handle one event ----------------------------------------------------

void handle(const QueuedEvent& q) {
  char text[40];
  tome::describe(q.event, text, sizeof(text));

  // Log line: the event, plus FreeInk's raw position for touches.
  if (q.event.type == tome::EventType::Swipe) {
    Serial.printf("EVENT: %s  raw %.3f,%.3f -> %.3f,%.3f\n", text, q.nx0, q.ny0, q.nx1, q.ny1);
  } else if (q.event.type == tome::EventType::Tap || q.event.type == tome::EventType::LongTouch) {
    Serial.printf("EVENT: %s  raw %.3f,%.3f\n", text, q.nx0, q.ny0);
  } else {
    Serial.printf("EVENT: %s\n", text);
  }

  if (targetIndex < kTargetCount) {
    // Guided test: only taps count; everything else is just logged.
    if (q.event.type != tome::EventType::Tap) return;
    const Target& t = kTargets[targetIndex];
    tapNx[targetIndex] = q.nx0;
    tapNy[targetIndex] = q.ny0;
    Serial.printf("TARGET %d/%d %s: target %d,%d  tap %d,%d  off by %d,%d\n", targetIndex + 1,
                  kTargetCount, t.name, t.x, t.y, q.event.x, q.event.y, q.event.x - t.x,
                  q.event.y - t.y);
    ++targetIndex;
    if (targetIndex == kTargetCount) {
      runMirrorCheck(display.getDisplayWidth(), display.getDisplayHeight());
      Serial.println("Guided test done, free mode now");
    }
    return;
  }

  remember(text);
  if (q.event.type == tome::EventType::Tap || q.event.type == tome::EventType::LongTouch) {
    lastTapX = q.event.x;
    lastTapY = q.event.y;
  }
}

}  // namespace

void setup() {
  // 1. Turn on the board's power rails (on the X4 Pro this powers the screen).
  BoardConfig::holdPowerRails();

  Serial.begin(115200);
  delay(1500);  // give the computer a moment to open the USB serial port
  Serial.println("Tome: booting (input test)");

  // 2. Display.
  freeink::applyXteinkDisplayController();
  display.begin();
  Serial.printf("Tome: display controller %s\n",
                display.getControllerName() ? display.getControllerName() : "unknown");

  // 3. Input: FreeInk's InputManager, read by Tome's own task.
  input.begin();
  Serial.printf("Tome: touch %s\n", input.hasTouch() ? "found" : "NOT found");
  static tome::TouchMapper mapper(display.getDisplayWidth(), display.getDisplayHeight(), kRotation);
  touchMapper = &mapper;
  eventQueue = xQueueCreate(32, sizeof(QueuedEvent));
  // Priority 2 is above loop()'s 1, so input is read even while loop() is busy.
  xTaskCreate(inputTask, "tome_input", 4096, nullptr, 2, nullptr);

  // 4. First screen: a full refresh clears anything left from before.
  redraw(freeink::FreeInkDisplay::FULL_REFRESH);
  Serial.println("Tome: ready, tap the first cross");
}

void loop() {
  // Take every waiting event, then redraw once. While the panel refreshes,
  // new events pile up in the queue and are handled next time round.
  QueuedEvent q;
  bool changed = false;
  while (xQueueReceive(eventQueue, &q, 0) == pdTRUE) {
    handle(q);
    changed = true;
  }
  if (changed) redraw(freeink::FreeInkDisplay::FAST_REFRESH);
  delay(10);
}
