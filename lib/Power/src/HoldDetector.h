// HoldDetector: notices when a button has been held down for a set time.
//
// Used for the Power button: hold 1.5 s to sleep, and hold 1.5 s to wake (a
// shorter press is ignored, so a bump in a bag doesn't turn the reader on).
//
// Feed it the time and the button's state as often as you like; update()
// returns true once per press, at the moment the hold reaches holdMs. Letting
// go starts over. Time is millis()-style and wrap-safe (unsigned subtraction).
//
// Plain C++ only: builds and tests on the computer.

#pragma once

#include <cstdint>

namespace tome {

class HoldDetector {
 public:
  explicit HoldDetector(uint32_t holdMs) : holdMs_(holdMs) {}

  // True exactly once per press: the first call where the button has been
  // down for at least holdMs.
  bool update(uint32_t now, bool pressed);

  // True while the button is down (whether or not it has fired yet).
  bool down() const { return down_; }

 private:
  uint32_t holdMs_;
  bool down_ = false;
  bool fired_ = false;
  uint32_t since_ = 0;  // when the current press started
};

}  // namespace tome
