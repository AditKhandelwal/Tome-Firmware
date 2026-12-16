// The number of every screen, in the order main.cpp lists them for the
// Navigator. Screens open each other by these numbers.

#pragma once

#include "Screen.h"

namespace tome::screens {

enum : ScreenId {
  kHome = 0,
  kFiles,
  kLibrary,
  kKioku,
  kSettings,
  kApps,
  kDateTime,  // Settings > Date and time
  kAbout,     // Settings > About
  kHomePicker,   // Settings > Home picture
  kSleepPicker,  // Settings > Sleep picture
  kReading,      // Flyleaf's reading page
  kContents,     // the book's table of contents (reading menu)
  kBookmarks,    // the book's bookmarks (reading menu)
  kCount,  // keep last: how many screens there are
};

}  // namespace tome::screens
