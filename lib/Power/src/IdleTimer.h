// IdleTimer: "has nothing happened for N milliseconds?" for auto-sleep.
//
// Works with a millisecond counter that wraps around (Arduino's millis() goes
// back to 0 after ~49.7 days): it compares the time *elapsed* with unsigned
// subtraction, which stays correct across the wrap, instead of comparing two
// absolute times, which would not.
//
// Plain C++: builds and tests on the computer.

#pragma once

#include <cstdint>

namespace tome {

class IdleTimer {
 public:
  // timeoutMs 0 = never expires (the "Never" sleep setting).
  explicit IdleTimer(uint32_t timeoutMs) : timeoutMs_(timeoutMs) {}

  // Change the timeout (the "Sleep after" setting). Counting carries on from
  // the last activity.
  void setTimeout(uint32_t timeoutMs) { timeoutMs_ = timeoutMs; }

  // Something happened (a press, a tap): start counting again from `nowMs`.
  void activity(uint32_t nowMs) { lastMs_ = nowMs; }

  // True once `timeoutMs` have passed since the last activity.
  bool expired(uint32_t nowMs) const { return timeoutMs_ != 0 && nowMs - lastMs_ >= timeoutMs_; }

  // Milliseconds since the last activity.
  uint32_t idleMs(uint32_t nowMs) const { return nowMs - lastMs_; }

 private:
  uint32_t timeoutMs_;
  uint32_t lastMs_ = 0;
};

// Write a duration like "45 s", "3 min 07 s" or "2 h 05 min" into `out`.
void formatDuration(uint32_t seconds, char* out, unsigned outSize);

}  // namespace tome
