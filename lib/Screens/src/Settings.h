// Settings: everything Tome remembers about how you like it, in one struct.
//
// main.cpp owns one Settings. Screens change it through a reference (quick
// settings changes `light`, the Settings screen changes `sleepChoice`), and
// main.cpp saves it to the chip's NVS store when it has changed (see
// src/SettingsStore.cpp). Values read back from storage go through
// sanitize() first, so a damaged or out-of-range value can't break anything:
// it falls back to the default.
//
// Plain C++ only: builds and tests on the computer.

#pragma once

#include <cstdint>

#include "LightSettings.h"
#include "ReadingSettings.h"
#include "TextSettings.h"

namespace tome {

struct Settings {
  LightSettings light;
  TextSettings text;  // the reading text (reading menu > Text)
  ReadingSettings reading;  // the reading page (reading menu > Settings)

  // "Sleep after": an index into the choices below (not minutes), so -/+ just
  // move along the list. Default 2 = 5 minutes.
  static constexpr int kSleepChoices = 7;
  static constexpr uint8_t kDefaultSleepChoice = 2;
  uint8_t sleepChoice = kDefaultSleepChoice;

  // Minutes for a choice: 1, 2, 5, 10, 15, 30, then 0 = never.
  static uint16_t sleepMinutes(int choice);
  // The auto-sleep timeout in ms for the current choice (0 = never).
  uint32_t sleepMs() const;

  bool operator==(const Settings& o) const {
    return light == o.light && sleepChoice == o.sleepChoice && text == o.text &&
           reading == o.reading;
  }
  bool operator!=(const Settings& o) const { return !(*this == o); }
};

// Put every out-of-range value back to its default (or nearest valid value).
// Returns true if anything was changed.
bool sanitize(Settings& s);

// "5 min" or "Never" for a sleep choice, into out (always ends in '\0').
void formatSleepChoice(int choice, char* out, unsigned size);

}  // namespace tome
