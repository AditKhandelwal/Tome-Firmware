// Tome's input events: what the user did, in Tome's own terms.
//
// main.cpp turns FreeInk's button and touch reports into these, so the rest of
// Tome never depends on FreeInk. Touch positions are logical (portrait) pixels,
// the same coordinates Canvas draws in.
//
// Plain C++ only: no Arduino or FreeInk includes, so this builds and tests on
// the computer too.

#pragma once

#include <cstddef>
#include <cstdint>

namespace tome {

enum class Button : uint8_t { Left, Right, Power, Home };

enum class SwipeDirection : uint8_t { Up, Down, Left, Right };

enum class EventType : uint8_t {
  ButtonPress,      // a button was pressed
  ButtonLongPress,  // a button was held (only Home reports this for now)
  Tap,              // finger down and up in about the same place
  LongTouch,        // finger held still on the screen
  Swipe,            // finger moved quickly across the screen
};

struct InputEvent {
  EventType type;
  Button button = Button::Left;                     // ButtonPress, ButtonLongPress
  int16_t x = 0;                                    // Tap, LongTouch: logical pixels;
  int16_t y = 0;                                    //   Swipe: where the finger started
  SwipeDirection direction = SwipeDirection::Left;  // Swipe

  static InputEvent press(Button b) { return {EventType::ButtonPress, b}; }
  static InputEvent longPress(Button b) { return {EventType::ButtonLongPress, b}; }
  static InputEvent tap(int x, int y) {
    return {EventType::Tap, Button::Left, static_cast<int16_t>(x), static_cast<int16_t>(y)};
  }
  static InputEvent longTouch(int x, int y) {
    return {EventType::LongTouch, Button::Left, static_cast<int16_t>(x), static_cast<int16_t>(y)};
  }
  static InputEvent swipe(SwipeDirection d, int startX = 0, int startY = 0) {
    return {EventType::Swipe, Button::Left, static_cast<int16_t>(startX), static_cast<int16_t>(startY), d};
  }
};

const char* buttonName(Button b);
const char* directionName(SwipeDirection d);

// Writes a short description such as "Press Left", "Tap 240,700" or
// "Swipe up" into out (at most size bytes, always ending in '\0').
void describe(const InputEvent& event, char* out, size_t size);

}  // namespace tome
