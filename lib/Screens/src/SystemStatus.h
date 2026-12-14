// SystemStatus: the device facts screens show (time, battery).
//
// main.cpp fills this from the clock chip and the battery gauge; screens only
// read it. That keeps every screen free of hardware code, so screens build and
// test on the computer with a made-up status.
//
// Plain C++ only.

#pragma once

#include "CalendarTime.h"

namespace tome {

struct SystemStatus {
  bool timeValid = false;   // false until the clock chip has been read (or if it lost power)
  CivilTime now;            // local time from the clock chip
  int batteryPercent = -1;  // 0..100, or -1 if the gauge couldn't be read
  bool charging = false;    // cable plugged in (GPIO21; may stay on when full)
  int batteryMillivolts = -1;  // cell voltage, or -1 if unknown (About page only: a change in
                               // it alone doesn't redraw the screen, see main.cpp)
};

}  // namespace tome
