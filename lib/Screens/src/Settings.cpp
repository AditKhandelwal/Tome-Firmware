#include "Settings.h"

#include <cstdio>

namespace tome {

namespace {
const uint16_t kSleepMinutes[Settings::kSleepChoices] = {1, 2, 5, 10, 15, 30, 0};
}  // namespace

uint16_t Settings::sleepMinutes(int choice) {
  if (choice < 0 || choice >= kSleepChoices) choice = kDefaultSleepChoice;
  return kSleepMinutes[choice];
}

uint32_t Settings::sleepMs() const { return static_cast<uint32_t>(sleepMinutes(sleepChoice)) * 60u * 1000u; }

bool sanitize(Settings& s) {
  const Settings before = s;
  const LightSettings defaults;
  if (s.light.brightness < 1 || s.light.brightness > 100) s.light.brightness = defaults.brightness;
  if (s.light.warmth > 100) s.light.warmth = defaults.warmth;
  if (s.sleepChoice >= Settings::kSleepChoices) s.sleepChoice = Settings::kDefaultSleepChoice;
  sanitize(s.text);
  sanitize(s.reading);
  return s != before;
}

void formatSleepChoice(int choice, char* out, unsigned size) {
  if (size == 0) return;
  const uint16_t minutes = Settings::sleepMinutes(choice);
  if (minutes == 0) {
    snprintf(out, size, "Never");
  } else {
    snprintf(out, size, "%u min", static_cast<unsigned>(minutes));
  }
}

}  // namespace tome
