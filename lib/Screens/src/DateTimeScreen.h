// DateTimeScreen: set the clock on the reader (Settings > Date and time).
//
//   Hour    [-]  9   [+]
//   Minute  [-] 30   [+]
//           [ AM | PM ]
//   Day     [-] 14   [+]
//   Month   [-] Dec  [+]
//   Year    [-] 2026 [+]
//   Monday December 14, 9:30 PM
//   [          Save          ]
//
// It edits a copy (the "draft"), filled in with the current time when the
// page opens. Nothing changes until Save, which asks main.cpp to write the
// draft to the clock chip with seconds at :00, then goes back. Back cancels.
// Values wrap around (minute 59 -> 00, Dec -> Jan); the day is kept within
// the month (Jan 31 -> Feb becomes Feb 28/29). Steps of 1 (user's choice).
//
// Plain C++ only: builds and tests on the computer. Writing the chip is
// main.cpp's job (only its I/O task touches the I2C bus).

#pragma once

#include "CalendarTime.h"
#include "Rect.h"
#include "Screen.h"
#include "SystemStatus.h"

namespace tome {

// A request from the page to main.cpp: "set the clock to `time`".
struct ClockSetRequest {
  bool pending = false;
  CivilTime time;
};

class DateTimeScreen : public Screen {
 public:
  DateTimeScreen(const SystemStatus& status, ClockSetRequest& request)
      : status_(status), request_(request) {}

  void onEnter() override;
  Response onEvent(const InputEvent& event) override;
  bool hasBackButton() const override { return true; }
  void draw(Canvas& canvas) override;

  // The rows with -/+ keys, top to bottom.
  enum Field { kHour = 0, kMinute, kDay, kMonth, kYear, kFieldCount };
  static Rect minusArea(Field f);
  static Rect plusArea(Field f);
  static Rect amArea();
  static Rect pmArea();
  static Rect saveArea();

  // One -/+ step on a field, with the wrap and day rules above. Years stay
  // within 2000..2099 (what the clock chip can hold).
  static CivilTime step(CivilTime t, Field f, bool up);
  // Switch to AM (pm = false) or PM, keeping the hour on the dial.
  static CivilTime setPm(CivilTime t, bool pm);

  // Where the page starts when the clock isn't set: 2026-01-01 12:00 PM.
  static CivilTime fallbackTime();

  const CivilTime& draft() const { return draft_; }  // for tests

 private:
  const SystemStatus& status_;
  ClockSetRequest& request_;  // owned by main.cpp
  CivilTime draft_;
};

}  // namespace tome
