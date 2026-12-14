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
  kCount,  // keep last: how many screens there are
};

}  // namespace tome::screens
