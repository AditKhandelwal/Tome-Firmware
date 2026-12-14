// SettingsStore: keeps tome::Settings in the chip's NVS store (internal flash).
//
// NVS is ESP-IDF's key-value store: each value is written in a way a power
// cut can't half-finish (it's either the old value or the new one), and it
// spreads writes over its 20 KB so the flash doesn't wear out. Tome uses its
// own namespace, "tome" (FreeInk uses "hw_calib", "freeink_epd" and
// "freeink-hid"). One key per value: a value added later is simply missing
// from an older store and loads as its default.
//
// Device only (uses Arduino's Preferences); the logic it relies on
// (defaults, sanitize) lives in lib/Screens/Settings and is tested there.

#pragma once

#include "Settings.h"

namespace tome {

// Read the stored settings into `out`. Missing or broken values get their
// defaults. Returns false if the store couldn't be opened (then `out` is all
// defaults).
bool loadSettings(Settings& out);

// Write every value. Returns false if the store couldn't be written.
bool saveSettings(const Settings& settings);

}  // namespace tome
