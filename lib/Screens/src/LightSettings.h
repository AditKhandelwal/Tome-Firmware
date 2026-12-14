// LightSettings: what the frontlight should be doing.
//
// Quick settings changes it; main.cpp owns it and sends any change to the
// frontlight (screens never touch hardware). main.cpp keeps it in RTC memory,
// so it survives deep sleep; surviving a power-off needs the Settings file
// (step 4).
//
// Plain C++ only.

#pragma once

#include <cstdint>

namespace tome {

struct LightSettings {
  bool on = true;
  uint8_t brightness = 10;  // % (1..100); 10 is comfortable at night (Phase 1)
  uint8_t warmth = 50;      // % warm (0 = all cool, 100 = all warm)

  bool operator==(const LightSettings& o) const {
    return on == o.on && brightness == o.brightness && warmth == o.warmth;
  }
  bool operator!=(const LightSettings& o) const { return !(*this == o); }
};

}  // namespace tome
