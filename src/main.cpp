// Tome firmware entry point.
//
// Bring-up test for e-ink refresh modes: how fast FAST / HALF / FULL refreshes
// are, and how many page turns it takes before ghosting gets annoying.
//
//   Right       next page, using the current refresh mode
//   Left        switch mode: FAST -> HALF -> FULL -> FAST
//   Home tap    one full refresh (wipes ghosting)
//   Home hold   "ghosting is annoying now": logs the count since the last full
//
// Pages A and B alternate like page turns. A black box moves every page: it is
// the worst case for ghosting. Each refresh is timed and logged over serial.
//
// Input comes from Tome's own background task (see the input test, commit
// 88a7b4f): it turns FreeInk's reports into Tome InputEvents in a queue.

#include <Arduino.h>
#include <BoardConfig.h>
#include <FreeInkDisplay.h>
#include <InputManager.h>
#include <XteinkDetect.h>
#include <freertos/queue.h>

#include "Canvas.h"
#include "InputEvent.h"
#include "fonts/NotoSerif32.h"

namespace {

using Mode = freeink::FreeInkDisplay::RefreshMode;

freeink::FreeInkDisplay display(0, 0, 0, 0, 0, 0);  // pins come from BoardConfig::ACTIVE
InputManager input;
constexpr auto kRotation = tome::Canvas::Rotation::PortraitFlipped;  // upright on the X4 Pro
const tome::Font& kFont = tome::fonts::NotoSerif32;

// --- Producer: input task (buttons and home key only for this test) ---------------

QueueHandle_t eventQueue = nullptr;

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
    vTaskDelay(pdMS_TO_TICKS(15));
  }
}

// --- Test pages --------------------------------------------------------------------

const char* const kPageA[] = {
    "The lighthouse keeper",  "climbed the narrow stairs",
    "each night at dusk. He",  "counted every step, and",
    "the count never changed:", "one hundred and twelve.",
    "Ships passed in the dark", "without knowing his name,",
    "but they knew his light,", "and that was enough.",
};
const char* const kPageB[] = {
    "In the morning the sea",  "was flat and grey, and",
    "gulls argued over the",   "harbor wall. He made tea",
    "in a dented kettle and",  "wrote one line in the",
    "logbook: All quiet. Then", "he slept until noon,",
    "dreaming of stairs that", "went on forever.",
};
constexpr int kLines = sizeof(kPageA) / sizeof(kPageA[0]);

const char* modeName(Mode m) {
  switch (m) {
    case freeink::FreeInkDisplay::FAST_REFRESH: return "FAST";
    case freeink::FreeInkDisplay::HALF_REFRESH: return "HALF";
    case freeink::FreeInkDisplay::FULL_REFRESH: return "FULL";
  }
  return "?";
}

Mode nextMode(Mode m) {
  switch (m) {
    case freeink::FreeInkDisplay::FAST_REFRESH: return freeink::FreeInkDisplay::HALF_REFRESH;
    case freeink::FreeInkDisplay::HALF_REFRESH: return freeink::FreeInkDisplay::FULL_REFRESH;
    default: return freeink::FreeInkDisplay::FAST_REFRESH;
  }
}

// --- Test state --------------------------------------------------------------------

Mode mode = freeink::FreeInkDisplay::FAST_REFRESH;
int pageNumber = 0;        // even = page A, odd = page B
int sinceFull = 0;         // refreshes since the last FULL
unsigned long lastMs = 0;  // how long the last refresh took

void fillRect(tome::Canvas& canvas, int x, int y, int w, int h) {
  for (int yy = y; yy < y + h; ++yy)
    for (int xx = x; xx < x + w; ++xx) canvas.setPixel(xx, yy, true);
}

void drawPage(tome::Canvas& canvas) {
  const char* const* page = (pageNumber % 2 == 0) ? kPageA : kPageB;
  int y = 60;
  for (int i = 0; i < kLines; ++i) {
    canvas.drawText(kFont, 30, y, page[i]);
    y += kFont.lineHeight;
  }
  // The moving black box: a new spot every page, so old spots can ghost.
  const int boxX = 30 + (pageNumber * 97) % 300;
  const int boxY = 520 + (pageNumber * 53) % 140;
  fillRect(canvas, boxX, boxY, 120, 60);

  char footer[48];
  snprintf(footer, sizeof(footer), "%s  %lu ms  #%d  p%d", modeName(mode), lastMs, sinceFull,
           pageNumber + 1);
  for (int x = 30; x < canvas.width() - 30; ++x) canvas.setPixel(x, 730, true);
  canvas.drawText(kFont, 30, 775, footer);
}

// Draw the page and refresh with `refreshMode`, timing how long it takes.
void show(Mode refreshMode) {
  tome::Canvas canvas(display.getFrameBuffer(), display.getDisplayWidth(),
                      display.getDisplayHeight(), kRotation);
  canvas.clear();
  drawPage(canvas);
  const unsigned long start = millis();
  display.displayBuffer(refreshMode);
  lastMs = millis() - start;
  sinceFull = (refreshMode == freeink::FreeInkDisplay::FULL_REFRESH) ? 0 : sinceFull + 1;
  Serial.printf("REFRESH mode=%s ms=%lu sinceFull=%d page=%d\n", modeName(refreshMode), lastMs,
                sinceFull, pageNumber + 1);
  // The footer shows the time of the previous refresh; this one is in the log.
}

void handle(const tome::InputEvent& e) {
  if (e.type == tome::EventType::ButtonPress && e.button == tome::Button::Right) {
    ++pageNumber;
    show(mode);
  } else if (e.type == tome::EventType::ButtonPress && e.button == tome::Button::Left) {
    mode = nextMode(mode);
    Serial.printf("MODE %s\n", modeName(mode));
    show(mode);
  } else if (e.type == tome::EventType::ButtonPress && e.button == tome::Button::Home) {
    Serial.println("CLEAN full refresh");
    show(freeink::FreeInkDisplay::FULL_REFRESH);
  } else if (e.type == tome::EventType::ButtonLongPress && e.button == tome::Button::Home) {
    Serial.printf("GHOST annoying: mode=%s after %d refreshes since full\n", modeName(mode),
                  sinceFull);
  }
}

}  // namespace

void setup() {
  BoardConfig::holdPowerRails();
  Serial.begin(115200);
  delay(1500);  // give the computer a moment to open the USB serial port
  Serial.println("Tome: booting (refresh test)");

  freeink::applyXteinkDisplayController();
  display.begin();
  Serial.printf("Tome: display controller %s\n",
                display.getControllerName() ? display.getControllerName() : "unknown");

  input.begin();
  eventQueue = xQueueCreate(32, sizeof(tome::InputEvent));
  xTaskCreate(inputTask, "tome_input", 4096, nullptr, 2, nullptr);

  show(freeink::FreeInkDisplay::FULL_REFRESH);
  Serial.println("Tome: ready. Right = next page, Left = mode, Home = clean, hold Home = ghosting annoying");
}

void loop() {
  tome::InputEvent e;
  // Handle one event at a time: each page turn is its own timed refresh.
  if (xQueueReceive(eventQueue, &e, 0) == pdTRUE) handle(e);
  delay(10);
}
