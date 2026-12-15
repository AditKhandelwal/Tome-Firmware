// SettingsScreen: the Settings list (from the mockup's Settings artboard).
//
//   DISPLAY   Full refresh every          (later: with Flyleaf, Phase 3)
//   PICTURES  Home picture                (later: step 7)
//             While asleep, show          (later: step 6)
//   POWER     Sleep after        [-] 5 min [+]
//   SYSTEM    Date and time               9:30 PM >  (opens the Date and time page)
//             About                               >  (opens the About page)
//
// Rows that work have a solid line under them and a bold value; rows that
// come later have a dashed line and say when, so the whole layout is there
// from the start and rows switch on as their features land. Brightness and
// warmth live in quick settings, not here.
//
// Plain C++ only: builds and tests on the computer.

#pragma once

#include "Rect.h"
#include "Screen.h"
#include "Settings.h"
#include "SystemStatus.h"

namespace tome {

class SettingsScreen : public Screen {
 public:
  SettingsScreen(const SystemStatus& status, Settings& settings) : status_(status), settings_(settings) {}

  Response onEvent(const InputEvent& event) override;
  bool hasBackButton() const override { return true; }
  void draw(Canvas& canvas) override;

  // Tap areas, exposed for tests.
  static Rect sleepMinusArea();
  static Rect sleepPlusArea();
  static Rect dateTimeRowArea();
  static Rect aboutRowArea();
  static Rect homePictureRowArea();
  static Rect sleepPictureRowArea();

 private:
  const SystemStatus& status_;
  Settings& settings_;  // owned by main.cpp, which saves it when you leave
};

}  // namespace tome
