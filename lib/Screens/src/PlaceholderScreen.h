// PlaceholderScreen: stands in for a screen that isn't built yet.
//
// Shows the status bar, a title and one line saying when the real screen
// comes. It ignores taps, so the only ways out are the Back gestures and the
// Home key: exactly what step 1 needs to test on the device.
//
// Plain C++ only.

#pragma once

#include "Screen.h"
#include "SystemStatus.h"

namespace tome {

class PlaceholderScreen : public Screen {
 public:
  PlaceholderScreen(const SystemStatus& status, const char* title, const char* note)
      : status_(status), title_(title), note_(note) {}

  Response onEvent(const InputEvent&) override { return Response::nothing(); }
  bool hasBackButton() const override { return true; }
  void draw(Canvas& canvas) override;

 private:
  const SystemStatus& status_;
  const char* title_;  // string literals: they live for the whole program
  const char* note_;
};

}  // namespace tome
