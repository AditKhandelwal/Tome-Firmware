#include "SettingsStore.h"

#include <Preferences.h>

namespace tome {

namespace {
constexpr char kNamespace[] = "tome";
// Keys: at most 15 characters (an NVS limit).
constexpr char kLightOn[] = "light_on";
constexpr char kBrightness[] = "brightness";
constexpr char kWarmth[] = "warmth";
constexpr char kSleepChoice[] = "sleep_choice";
constexpr char kTextSize[] = "text_size";
constexpr char kTextWeight[] = "text_weight";
constexpr char kTextSpacing[] = "text_spacing";
constexpr char kTextParagraph[] = "text_para";
constexpr char kTextMargin[] = "text_margin";
constexpr char kReadFooter[] = "read_footer";
constexpr char kReadRefresh[] = "read_refresh";
constexpr char kReadButtons[] = "read_buttons";
constexpr char kReadCorner[] = "read_corner";
}  // namespace

bool loadSettings(Settings& out) {
  out = Settings{};  // defaults first: anything missing keeps them
  Preferences store;
  // Read-write open: a read-only open fails while the namespace doesn't exist
  // yet (the very first boot), which would look like an error.
  if (!store.begin(kNamespace, /*readOnly=*/false)) return false;
  out.light.on = store.getUChar(kLightOn, out.light.on ? 1 : 0) != 0;
  out.light.brightness = store.getUChar(kBrightness, out.light.brightness);
  out.light.warmth = store.getUChar(kWarmth, out.light.warmth);
  out.sleepChoice = store.getUChar(kSleepChoice, out.sleepChoice);
  out.text.sizeChoice = store.getUChar(kTextSize, out.text.sizeChoice);
  out.text.weightChoice = store.getUChar(kTextWeight, out.text.weightChoice);
  out.text.spacingChoice = store.getUChar(kTextSpacing, out.text.spacingChoice);
  out.text.paragraphChoice = store.getUChar(kTextParagraph, out.text.paragraphChoice);
  out.text.marginChoice = store.getUChar(kTextMargin, out.text.marginChoice);
  out.reading.footerChoice = store.getUChar(kReadFooter, out.reading.footerChoice);
  out.reading.refreshChoice = store.getUChar(kReadRefresh, out.reading.refreshChoice);
  out.reading.nextButtonChoice = store.getUChar(kReadButtons, out.reading.nextButtonChoice);
  out.reading.cornerChoice = store.getUChar(kReadCorner, out.reading.cornerChoice);
  store.end();
  sanitize(out);
  return true;
}

bool saveSettings(const Settings& s) {
  Preferences store;
  if (!store.begin(kNamespace, /*readOnly=*/false)) return false;
  // putUChar returns the bytes written: 1 on success, 0 on failure. NVS skips
  // the flash write when the stored value is already the same.
  bool ok = store.putUChar(kLightOn, s.light.on ? 1 : 0) == 1;
  ok = store.putUChar(kBrightness, s.light.brightness) == 1 && ok;
  ok = store.putUChar(kWarmth, s.light.warmth) == 1 && ok;
  ok = store.putUChar(kSleepChoice, s.sleepChoice) == 1 && ok;
  ok = store.putUChar(kTextSize, s.text.sizeChoice) == 1 && ok;
  ok = store.putUChar(kTextWeight, s.text.weightChoice) == 1 && ok;
  ok = store.putUChar(kTextSpacing, s.text.spacingChoice) == 1 && ok;
  ok = store.putUChar(kTextParagraph, s.text.paragraphChoice) == 1 && ok;
  ok = store.putUChar(kTextMargin, s.text.marginChoice) == 1 && ok;
  ok = store.putUChar(kReadFooter, s.reading.footerChoice) == 1 && ok;
  ok = store.putUChar(kReadRefresh, s.reading.refreshChoice) == 1 && ok;
  ok = store.putUChar(kReadButtons, s.reading.nextButtonChoice) == 1 && ok;
  ok = store.putUChar(kReadCorner, s.reading.cornerChoice) == 1 && ok;
  store.end();
  return ok;
}

}  // namespace tome
