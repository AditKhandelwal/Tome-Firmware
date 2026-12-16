// Tome firmware entry point.
//
// Phase 2, step 1: the real app loop with the Home screen.
//
// Two tasks share the work:
//
//   I/O task (priority 2, every 15 ms)
//     The only code that talks over I2C, where the touch chip, the clock chip
//     and the battery gauge all sit. One owner means two reads can never
//     collide on the bus. It turns buttons and touches into InputEvents, reads
//     the clock once a second and the battery every 30 s, and puts what it
//     finds on one queue.
//
//   loop() (priority 1)
//     Takes messages off the queue: Power -> sleep, other input -> the
//     Navigator, a new minute or battery % -> redraw. Then, if the Navigator
//     asks, draws the current screen and refreshes the panel (full for a new
//     screen, fast for a redraw). Events that arrive during a refresh wait in
//     the queue, so a press during the ~1.4 s wake refresh is not lost.
//
// Sleep: hold Power 1 s, or 5 minutes without input. Wake: hold Power 1 s.
// Any press wakes the chip (that's hardware), so a wake first checks the
// button: let go early and it goes straight back to sleep without touching
// the screen; held 1 s, it boots to Home. The frontlight comes on during the
// hold so you can tell the press registered.
//
// The boot time test that was here before is in commit 1620cff.

#include <Arduino.h>
#include <BatteryMonitor.h>
#include <BoardConfig.h>
#include <FreeInkDisplay.h>
#include <FrontlightManager.h>
#include <InputManager.h>
#include <PowerManager.h>
#include <Rtc.h>
#include <XteinkDetect.h>
#include <esp_heap_caps.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/queue.h>

#include "AboutScreen.h"
#include "AppsScreen.h"
#include "Canvas.h"
#include "DateTimeScreen.h"
#include "FilesScreen.h"
#include "BitmapGlyphSource.h"
#include "FileNames.h"
#include "FontTest.h"
#include "FtGlyphSource.h"
#include "GlyphCache.h"
#include "BookmarksScreen.h"
#include "ContentsScreen.h"
#include "LibraryScreen.h"
#include "CoverMaker.h"
#include "SdBookshelf.h"
#include "MemoryByteReader.h"
#include "ZipTest.h"
#include "ReadingScreen.h"
#include "SdByteReader.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSerif32.h"
#include "HoldDetector.h"
#include "HomeScreen.h"
#include "IdleTimer.h"
#include "InputEvent.h"
#include "Navigator.h"
#include "LightSettings.h"
#include "PlaceholderScreen.h"
#include "PicturePickerScreen.h"
#include "PictureStore.h"
#include "QuickSettings.h"
#include "SdFileSource.h"
#include "SdPictureLibrary.h"
#include "Settings.h"
#include "SettingsScreen.h"
#include "SettingsStore.h"
#include "ScreenIds.h"
#include "SystemStatus.h"
#include "TouchMapper.h"
#include "Widgets.h"
#include "art/SleepDefault.h"
// A personal sleep picture, if one has been made with
// `python tools/imageconvert.py <picture> 480 SleepPicture` (lib/Text/src/images/ is gitignored).
// Without it, the built-in default is used. Picking pictures on the reader comes in step 7.
#if __has_include("images/SleepPicture.h")
#include "images/SleepPicture.h"
#define TOME_SLEEP_PICTURE tome::images::SleepPicture
#else
#define TOME_SLEEP_PICTURE tome::images::SleepDefault
#endif

namespace {

// --- Hardware ------------------------------------------------------------------------

// Pins come from FreeInk's X4 Pro board profile, so these arguments are unused.
freeink::FreeInkDisplay display(0, 0, 0, 0, 0, 0);
InputManager input;
FrontlightManager light;
Rtc clockChip;          // BM8563 at I2C 0x51
BatteryMonitor battery; // CW2017 gauge at I2C 0x63, charging signal on GPIO21

// PortraitFlipped is upright on the X4 Pro (checked 2026-12-13).
constexpr auto kRotation = tome::Canvas::Rotation::PortraitFlipped;

constexpr uint32_t kPowerHoldMs = 1000;            // hold Power this long to sleep
// To wake, Tome only starts timing once it's running; the chip's own start-up
// (ROM + bootloader, unmeasured, typically 0.2-0.4 s) has already passed
// while you held. 700 ms here makes the whole hold feel like ~1 s.
constexpr uint32_t kWakeHoldMs = 700;
constexpr uint32_t kClockReadMs = 1000;            // catch the minute change within 1 s
constexpr uint32_t kBatteryReadMs = 30 * 1000;

// Settings (light, sleep after...), loaded from the chip's NVS store at boot.
// Quick settings and the Settings screen change `settings`; maybeSaveSettings()
// writes it back once you've finished changing things.
tome::Settings settings;
tome::Settings settingsSaved;                // what the store holds now
tome::LightSettings lightApplied;            // what the frontlight was last set to

// Send settings.light to the frontlight. It's PWM on GPIO8/9, not I2C, so
// loop() may do this (the I/O task owns only the I2C bus).
void applyLight() {
  light.setColorTemperature(settings.light.warmth);
  light.setBrightness(settings.light.on ? settings.light.brightness : 0);  // 0 = off
  lightApplied = settings.light;
}

// Write the settings to NVS if they changed. Called when you're done changing
// them (quick settings closed, Settings screen left) and before sleep, so a
// run of -/+ taps is one write, not one per tap.
void saveSettingsNow(const char* why) {
  if (settings == settingsSaved) return;
  const uint32_t start = micros();
  const bool ok = tome::saveSettings(settings);
  if (ok) settingsSaved = settings;
  Serial.printf("SETTINGS saved (%s): %s in %lu us\n", why, ok ? "ok" : "FAILED",
                static_cast<unsigned long>(micros() - start));
}

// --- Messages from the I/O task to loop() ----------------------------------------------

struct Message {
  enum class Kind : uint8_t { Input, Status } kind;
  tome::InputEvent event;     // Kind::Input
  tome::SystemStatus status;  // Kind::Status: the whole new status
};

QueueHandle_t queue = nullptr;
// The other way, loop() -> I/O task: "set the clock to this time" (from the
// Date and time page). The clock chip is on I2C, which only the I/O task uses.
QueueHandle_t clockQueue = nullptr;
// And I/O task -> loop(): serial commands that touch files (PICTURE ...),
// since only loop() uses the SD card and the flash file system.
constexpr size_t kCommandMax = 128;
QueueHandle_t commandQueue = nullptr;
TaskHandle_t ioTaskHandle = nullptr;
tome::TouchMapper* touchMapper = nullptr;

void sendInput(const tome::InputEvent& event) {
  Message m{Message::Kind::Input, event, {}};
  xQueueSend(queue, &m, 0);  // 0 = don't wait: drop the event if the queue is ever full
}

// --- Reading the clock and battery (I/O task and setup only) -----------------------------

tome::CivilTime toCivil(const Rtc::DateTime& d) {
  tome::CivilTime t;
  t.year = d.year;
  t.month = d.month;
  t.day = d.day;
  t.hour = d.hour;
  t.minute = d.minute;
  t.second = d.second;
  return t;
}

Rtc::DateTime toDateTime(const tome::CivilTime& t) {
  Rtc::DateTime d;
  d.year = static_cast<uint16_t>(t.year);
  d.month = static_cast<uint8_t>(t.month);
  d.day = static_cast<uint8_t>(t.day);
  d.hour = static_cast<uint8_t>(t.hour);
  d.minute = static_cast<uint8_t>(t.minute);
  d.second = static_cast<uint8_t>(t.second);
  d.weekday = static_cast<uint8_t>(tome::weekdayOf(t));  // the chip stores it too
  return d;
}

void readClock(tome::SystemStatus& s) {
  Rtc::DateTime d;
  s.timeValid = clockChip.present() && clockChip.now(d);  // false if the chip lost power
  if (s.timeValid) s.now = toCivil(d);
}

// Read the chip, then poll it every 2 ms until the seconds digit changes, and
// return the time right at that tick. The chip only counts whole seconds; the
// tick is the one moment we know its time to within a few milliseconds.
// Blocks the I/O task for up to 1.1 s: only for GET, a tool from the computer.
bool readOnTick(tome::CivilTime& out) {
  Rtc::DateTime first;
  if (!clockChip.now(first)) return false;
  const uint32_t start = millis();
  Rtc::DateTime d;
  while (millis() - start < 1100) {
    if (!clockChip.now(d)) return false;
    if (d.second != first.second) {
      out = toCivil(d);
      return true;
    }
    delay(2);
  }
  return false;  // no tick within 1.1 s: the chip isn't counting
}

// Commands from tools/clock.py over USB serial (I/O task only: they use the
// clock chip):
//   SET YYYY-MM-DD HH:MM:SS -> sets the chip, replies "OK SET <time>" or "ERR ..."
//   GET                     -> replies "RTC <time>" at a tick, or "RTC NOTSET"
void handleSerialLine(const char* line, tome::SystemStatus& reading) {
  tome::CivilTime t;
  char iso[24];
  if (strncmp(line, "SET ", 4) == 0) {
    if (!tome::parseSetCommand(line, t)) {
      Serial.println("ERR bad SET (want: SET YYYY-MM-DD HH:MM:SS)");
    } else if (!clockChip.set(toDateTime(t))) {
      Serial.println("ERR clock chip write failed");
    } else {
      tome::formatIso(t, iso, sizeof(iso));
      Serial.printf("OK SET %s\n", iso);
      readClock(reading);  // screens show the new time at once
    }
  } else if (strcmp(line, "GET") == 0) {
    if (readOnTick(t)) {
      tome::formatIso(t, iso, sizeof(iso));
      Serial.printf("RTC %s\n", iso);
    } else {
      Serial.println("RTC NOTSET");
    }
  } else if (strncmp(line, "PICTURE ", 8) == 0 || strncmp(line, "FONTTEST ", 9) == 0 ||
             strncmp(line, "READAT ", 7) == 0 || strncmp(line, "ZIPTEST ", 8) == 0 ||
             strncmp(line, "EPUBINFO ", 9) == 0 || strncmp(line, "EPUBREAD ", 9) == 0 ||
             strncmp(line, "COVERTEST ", 10) == 0) {
    char command[kCommandMax] = {};
    strncpy(command, line, sizeof(command) - 1);
    if (xQueueSend(commandQueue, command, 0) != pdTRUE) Serial.println("ERR busy");
  } else if (line[0] != '\0') {
    Serial.printf("ERR unknown command: %s\n", line);
  }
}

void readBattery(tome::SystemStatus& s) {
  const BatteryMonitor::Status b = battery.readStatus();
  // Trust the gauge's own %: the voltage table assumes a 4.2 V cell (Phase 1 note).
  if (b.percentageKnown) s.batteryPercent = b.percentage;  // keep the last good value on a failed read
  s.charging = b.chargingKnown && b.charging;
  if (b.millivoltsKnown) s.batteryMillivolts = b.millivolts;
}

// True if the screens would show something different (seconds don't count).
// The voltage is left out on purpose: it wobbles by a few mV at every reading,
// and redrawing Home for that every 30 s would waste battery. The About page
// picks up the latest voltage at its next redraw (at least once a minute).
bool shownDifferently(const tome::SystemStatus& a, const tome::SystemStatus& b) {
  return a.timeValid != b.timeValid || a.now.minute != b.now.minute || a.now.hour != b.now.hour ||
         a.now.day != b.now.day || a.batteryPercent != b.batteryPercent || a.charging != b.charging;
}

// --- I/O task ---------------------------------------------------------------------------

void sendTouch(tome::InputEvent (*make)(int, int), float nx, float ny) {
  int x, y;
  touchMapper->toLogical(nx, ny, x, y);
  sendInput(make(x, y));
}

void ioTask(void* startStatus) {
  tome::SystemStatus reading = *static_cast<tome::SystemStatus*>(startStatus);
  tome::SystemStatus sent = reading;
  uint32_t lastClockRead = millis();
  uint32_t lastBatteryRead = millis();
  // On a wake, Power is still held from the hold that woke us: ignore it
  // until it has been let go once, or the reader would fall straight back asleep.
  bool powerReleased = false;
  tome::HoldDetector powerHold(kPowerHoldMs);

  for (;;) {
    input.update();  // FreeInk reads the buttons and the touch chip

    const bool powerDown = input.isPressed(InputManager::BTN_POWER);
    if (!powerDown) powerReleased = true;
    if (powerReleased && powerHold.update(millis(), powerDown))
      sendInput(tome::InputEvent::longPress(tome::Button::Power));  // held 1 s: sleep
    // FreeInk's X4 Pro profile reports Left as UP and Right as DOWN.
    if (input.wasPressed(InputManager::BTN_UP) || input.wasPressed(InputManager::BTN_LEFT))
      sendInput(tome::InputEvent::press(tome::Button::Left));
    if (input.wasPressed(InputManager::BTN_DOWN) || input.wasPressed(InputManager::BTN_RIGHT))
      sendInput(tome::InputEvent::press(tome::Button::Right));
    if (input.wasHomeKeyTapped()) sendInput(tome::InputEvent::press(tome::Button::Home));
    if (input.wasHomeKeyLongPressed()) sendInput(tome::InputEvent::longPress(tome::Button::Home));

    float nx, ny, nx1, ny1;
    if (input.wasTouchLongPress(nx, ny)) {
      sendTouch(tome::InputEvent::longTouch, nx, ny);
      input.suppressTouchContact();  // so the same touch doesn't also count as a tap
    }
    if (input.wasSwipe(nx, ny, nx1, ny1)) {  // swipes before taps (FreeInk's advice)
      int x, y;
      touchMapper->toLogical(nx, ny, x, y);  // where it started: the Back edge swipe needs it
      sendInput(tome::InputEvent::swipe(touchMapper->swipeDirection(nx, ny, nx1, ny1), x, y));
    } else if (input.wasTouchTap(nx, ny)) {
      sendTouch(tome::InputEvent::tap, nx, ny);
    }

    // Serial commands from the computer (tools/clock.py), one line at a time.
    // Same size as a command queue slot, so a forwarded line is never cut.
    // A longer line is dropped with an error, not cut short: a cut line can
    // still parse and do the wrong thing.
    static char lineBuf[kCommandMax];
    static size_t lineLen = 0;
    static bool tooLong = false;
    while (Serial.available()) {
      const char c = static_cast<char>(Serial.read());
      if (c == '\r') continue;
      if (c == '\n') {
        lineBuf[lineLen] = '\0';
        if (tooLong) {
          Serial.printf("ERR line too long (max %u characters)\n", static_cast<unsigned>(sizeof(lineBuf) - 1));
        } else {
          handleSerialLine(lineBuf, reading);
        }
        lineLen = 0;
        tooLong = false;
        lastClockRead = millis();
      } else if (lineLen < sizeof(lineBuf) - 1) {
        lineBuf[lineLen++] = c;
      } else {
        tooLong = true;
      }
    }

    tome::CivilTime newTime;
    if (xQueueReceive(clockQueue, &newTime, 0) == pdTRUE) {
      const bool ok = clockChip.set(toDateTime(newTime));
      readClock(reading);  // read it back: Home shows the new time at once
      lastClockRead = millis();
      Serial.printf("CLOCK set to %04d-%02d-%02d %02d:%02d: %s, reads back %s\n", newTime.year,
                    newTime.month, newTime.day, newTime.hour, newTime.minute, ok ? "ok" : "FAILED",
                    reading.timeValid ? "valid" : "NOT valid");
    }

    const uint32_t now = millis();
    if (now - lastClockRead >= kClockReadMs) {  // unsigned subtraction: safe when millis() wraps
      lastClockRead = now;
      readClock(reading);
    }
    if (now - lastBatteryRead >= kBatteryReadMs) {
      lastBatteryRead = now;
      readBattery(reading);
    }
    if (shownDifferently(reading, sent)) {
      sent = reading;
      Message m{Message::Kind::Status, {}, reading};
      xQueueSend(queue, &m, 0);
    }

    vTaskDelay(pdMS_TO_TICKS(15));  // let loop() and others run
  }
}

// --- Screens ------------------------------------------------------------------------------

tome::SystemStatus status;  // loop()'s copy; screens read it when they draw

tome::HomeScreen home(status);
// Files: one folder's entries at a time. The room for them (1000 x ~144 bytes)
// is taken from PSRAM in setup(); until then the listing holds nothing.
constexpr int kMaxListed = 1000;
tome::DirListing fileListing(nullptr, 0);
tome::SdFileSource sdFiles;
tome::FilesScreen filesScreen(status, sdFiles, fileListing);

// The chosen Home and sleep pictures (copies in flash; see PictureStore).
// Their bits live in PSRAM, taken in setup(): Home's stays loaded for the
// minute redraws, the sleep one is read just before sleeping.
tome::PictureStore pictures;
uint8_t* homeBits = nullptr;
uint8_t* sleepBits = nullptr;
tome::Bitmap homePicture{};

void loadHomePicture() {
  home.setPicture(pictures.load(tome::PictureKind::Home, homeBits, homePicture) ? &homePicture : nullptr);
}

// The pickers (Settings > Home picture / Sleep picture). They share the
// Files listing (Files re-reads its folder whenever it's opened) and the
// sleep picture's buffer for previews (only used again when going to sleep,
// which reloads it).
void pictureChanged(tome::PictureKind kind) {
  if (kind == tome::PictureKind::Home) loadHomePicture();
}
tome::SdPictureLibrary pictureLibrary(sdFiles, pictures, tome::HomeScreen::builtInPicture(), TOME_SLEEP_PICTURE,
                                      pictureChanged);
tome::PicturePickerScreen homePicker(status, tome::PictureKind::Home, pictureLibrary, fileListing);
tome::PicturePickerScreen sleepPicker(status, tome::PictureKind::Sleep, pictureLibrary, fileListing);
// Flyleaf. The reader's font: the first time the Library or a book is
// opened, a font from /tome/fonts (Literata.ttf if it's there, else the first
// .ttf/.otf) through FreeType, or the built-in serif (English only) if there's
// none. The same font is opened a second time at a fixed 26 px for book
// titles (Library, Home), so titles show in any language, and a third time at
// 22 px for the Home card's chapter line. Each has its own glyph cache in
// PSRAM, made in setup().
constexpr char kFontsFolder[] = "/tome/fonts";
constexpr int kTitleFontPx = 26;
constexpr int kChapterFontPx = 22;  // the UI's smallest size
constexpr size_t kReaderCacheBytes = 1024 * 1024;
constexpr size_t kTitleCacheBytes = 256 * 1024;
constexpr size_t kChapterCacheBytes = 128 * 1024;  // one line of text
constexpr size_t kFallbackCacheBytes = 128 * 1024;
tome::FtGlyphSource readerFontSource;
tome::FtGlyphSource titleFontSource;
tome::FtGlyphSource chapterFontSource;
tome::BitmapGlyphSource fallbackFontSource(tome::fonts::NotoSerif32);
tome::GlyphCache* readerGlyphs = nullptr;    // made in setup()
tome::GlyphCache* titleGlyphs = nullptr;     // made in setup()
tome::GlyphCache* chapterGlyphs = nullptr;   // made in setup()
tome::GlyphCache* fallbackGlyphs = nullptr;  // made in setup()
bool readerFontTried = false;
char readerFontPath[200] = "";  // the reading font's file, once found

bool isFontFile(const tome::DirEntry& e) {
  return !e.isDir && (tome::hasExtension(e.name, ".ttf") || tome::hasExtension(e.name, ".otf"));
}

tome::SdByteReader bookFile;
tome::ReadingScreen readingScreen(status);
tome::GlyphCache* loadReaderFont();
tome::SdBookshelf bookshelf(status, sdFiles, fileListing, bookFile, readingScreen, loadReaderFont);
// Library covers (and COVERTEST). coverBook is the cover maker's own EPUB:
// the reader's open book stays open.
tome::CoverMaker coverMaker;
tome::EpubBook coverBook;
tome::LibraryScreen libraryScreen(status, bookshelf, tome::screens::kReading);
tome::ContentsScreen contentsScreen(status, readingScreen);
tome::BookmarksScreen bookmarksScreen(status, readingScreen);

// The reading screen changed the open book's marks: save them to the card.
class MarksSaver : public tome::BookmarkSaver {
 public:
  void saveBookmarks() override { bookshelf.saveMarks(); }
};
MarksSaver marksSaver;

// Uses the shared fileListing: call it before listing anything else.
tome::GlyphCache* loadReaderFont() {
  if (!readerFontTried) {
    readerFontTried = true;
    if (readerGlyphs != nullptr && sdFiles.list(kFontsFolder, fileListing) == tome::FileSource::Status::Ok) {
      fileListing.keepOnly(isFontFile);
      int pick = -1;
      for (int i = 0; i < fileListing.count(); ++i) {
        if (strcasecmp(fileListing.at(i).name, "Literata.ttf") == 0) pick = i;
      }
      if (pick < 0 && fileListing.count() > 0) pick = 0;
      if (pick >= 0) {
        char* path = readerFontPath;
        snprintf(readerFontPath, sizeof(readerFontPath), "%s/%s", kFontsFolder, fileListing.at(pick).name);
        const uint32_t start = millis();
        const tome::TextSettings& text = settings.text;  // the reading menu's Text panel
        if (readerFontSource.open(path, text.sizePx(), text.fontWeight(), text.cutPercent())) {
          readerGlyphs->clear();  // slots sized for this font
          Serial.printf("READER font %s %d px %s opened in %lu ms (%d cache slots)\n", path, text.sizePx(),
                        text.weightName(), static_cast<unsigned long>(millis() - start), readerGlyphs->slots());
        }
        if (titleGlyphs != nullptr && titleFontSource.open(path, kTitleFontPx, 400, 50)) {
          titleGlyphs->clear();
          libraryScreen.setTitleGlyphs(titleGlyphs);
          contentsScreen.setGlyphs(titleGlyphs);
          bookmarksScreen.setGlyphs(titleGlyphs);
          home.setTitleGlyphs(titleGlyphs);
        }
        const size_t internalBefore = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
        if (chapterGlyphs != nullptr && chapterFontSource.open(path, kChapterFontPx, 400, 50)) {
          chapterGlyphs->clear();
          home.setChapterGlyphs(chapterGlyphs);
          libraryScreen.setSmallGlyphs(chapterGlyphs);  // titles under the small covers
          readingScreen.setMenuFonts(titleGlyphs, chapterGlyphs);
          Serial.printf("CHAPTER font %d px: %ld bytes of internal RAM\n", kChapterFontPx,
                        static_cast<long>(internalBefore) - static_cast<long>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)));
        }
      }
    }
  }
  return readerFontSource.isOpen() ? readerGlyphs : fallbackGlyphs;
}

// The reading menu's Text panel: reopen the reading font in the new size /
// weight (settings.text has already changed), and save the choice.
class ReaderFontLoader : public tome::TextFontLoader {
 public:
  tome::GlyphCache* loadTextFont(const tome::TextSettings& text) override {
    if (readerGlyphs == nullptr || readerFontPath[0] == '\0') return nullptr;  // built-in font: no sizes
    const uint32_t start = millis();
    if (!readerFontSource.open(readerFontPath, text.sizePx(), text.fontWeight(), text.cutPercent())) {
      return fallbackGlyphs;  // logged by open(); keep reading in the built-in font
    }
    readerGlyphs->clear();
    Serial.printf("TEXT %d px %s: font reopened in %lu ms (%d cache slots)\n", text.sizePx(), text.weightName(),
                  static_cast<unsigned long>(millis() - start), readerGlyphs->slots());
    saveSettingsNow("text");
    return readerGlyphs;
  }
  void textChanged(const tome::TextSettings&) override { saveSettingsNow("layout"); }
  void readingChanged() override { saveSettingsNow("reading"); }
};
ReaderFontLoader readerFontLoader;

tome::PlaceholderScreen kiokuScreen(status, "Kioku", "Flashcards come in Phase 4");
tome::SettingsScreen settingsScreen(status, settings);
tome::AppsScreen appsScreen(status);
tome::ClockSetRequest clockRequest;  // filled by the Date and time page's Save
tome::DateTimeScreen dateTimeScreen(status, clockRequest);
tome::AboutInfo aboutInfo;  // filled in setup() and before each About redraw
tome::AboutScreen aboutScreen(status, aboutInfo);

// Tome's version, set by hand (0.2 = Phase 2); the git commit comes from
// tools/version.py at build time.
constexpr char kVersion[] = "0.3.6";  // 0.{phase}.{step}: Phase 3 (Flyleaf), step 6 (EPUB) done
#ifndef TOME_COMMIT
#define TOME_COMMIT "unknown"
#endif
tome::QuickSettings quickSettings(status, settings.light);  // the pull-down overlay

// In ScreenIds order: screens[kFiles] is the Files screen, and so on.
tome::Screen* const screenList[tome::screens::kCount] = {
    &home, &filesScreen, &libraryScreen, &kiokuScreen, &settingsScreen, &appsScreen, &dateTimeScreen,
    &aboutScreen, &homePicker, &sleepPicker, &readingScreen, &contentsScreen,
    &bookmarksScreen,
};
tome::Navigator navigator(screenList, tome::screens::kCount, tome::screens::kHome);

tome::IdleTimer idle(0);  // timeout set from settings in setup()

tome::Canvas makeCanvas() {
  return tome::Canvas(display.getFrameBuffer(), display.getDisplayWidth(), display.getDisplayHeight(),
                      kRotation);
}

// The About page's changing numbers (not I2C: plain chip calls, fine in loop()).
void updateAboutInfo() {
  aboutInfo.freeInternalKb = ESP.getFreeHeap() / 1024;
  aboutInfo.freePsramKb = ESP.getFreePsram() / 1024;
  aboutInfo.awakeSeconds = static_cast<uint32_t>(esp_timer_get_time() / 1000000);
}

void refreshIfNeeded() {
  const tome::Refresh refresh = navigator.takeRefresh();
  if (refresh != tome::Refresh::None && navigator.current() == tome::screens::kAbout) updateAboutInfo();
  if (refresh == tome::Refresh::None) return;
  tome::Canvas canvas = makeCanvas();
  const uint32_t drawStart = millis();
  navigator.draw(canvas);
  const uint32_t drawMs = millis() - drawStart;
  const uint32_t start = millis();
  display.displayBuffer(refresh == tome::Refresh::Full ? freeink::FreeInkDisplay::FULL_REFRESH
                                                       : freeink::FreeInkDisplay::FAST_REFRESH);
  Serial.printf("DRAW screen=%u %s: drawing %lu ms, panel %lu ms\n", navigator.current(),
                refresh == tome::Refresh::Full ? "full" : "fast", static_cast<unsigned long>(drawMs),
                static_cast<unsigned long>(millis() - start));
}

[[noreturn]] void goToSleep(const char* why) {
  light.setBrightness(0);  // off at once, so you feel the hold "took" (the picture takes ~1.5 s)
  saveSettingsNow("sleep");  // e.g. sleeping straight from quick settings
  Serial.printf("SLEEP (%s)\n", why);
  Serial.flush();
  // Stop the I/O task first: nothing may use I2C or the panel while shutting down.
  vTaskSuspend(ioTaskHandle);

  // Sleep screen: just a picture, no text (user's choice, 2026-12-14). A book
  // cover if one was chosen (its flash copy; made from the card first if the
  // book changed, ~1-1.5 s with the light already off), else the picture
  // chosen (in flash), else the built-in one.
  tome::Bitmap sleepPicture{};
  const uint32_t coverStart = millis();
  const bool cover = pictureLibrary.sleepScreen(sleepBits, sleepPicture);
  if (cover) Serial.printf("SLEEP cover ready in %lu ms\n", static_cast<unsigned long>(millis() - coverStart));
  sdFiles.unmount();  // the card's bus pins would otherwise feed it power while asleep
  if (!cover && !pictures.load(tome::PictureKind::Sleep, sleepBits, sleepPicture)) sleepPicture = TOME_SLEEP_PICTURE;
  tome::Canvas canvas = makeCanvas();
  canvas.clear();
  canvas.drawBitmap(sleepPicture, 0, 0);
  display.displayBuffer(freeink::FreeInkDisplay::FULL_REFRESH);

  // Same order as the Phase 1 sleep test.
  light.prepareForDeepSleep();
  display.deepSleep();
  freeink::PowerManager::powerDownRailsForSleep();
  freeink::PowerManager::deepSleepUntilPowerButton();
}

// Why the chip started this time, for the "ready" log line. "power-on" after a
// deep sleep means power was lost while asleep (RTC memory is gone too).
const char* resetReasonName() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   return "power-on";
    case ESP_RST_DEEPSLEEP: return "deep-sleep wake";
    case ESP_RST_EXT:       return "reset pin";
    case ESP_RST_SW:        return "software restart";
    case ESP_RST_PANIC:     return "crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:       return "watchdog";
    case ESP_RST_BROWNOUT:  return "brownout (low voltage)";
    case ESP_RST_USB:       return "USB reset";
    default:                return "other";
  }
}

// After a wake by the Power button: true once it has been held kWakeHoldMs,
// false as soon as it is let go before that. Reads the pin directly, because
// nothing else (input, display) has been started yet.
bool powerHeldLongEnough() {
  const int8_t pin = BoardConfig::ACTIVE.input.power;
  if (pin < 0) return true;  // no power pin on this board: nothing to check
  const bool activeHigh = BoardConfig::ACTIVE.input.powerActiveHigh;
  pinMode(pin, activeHigh ? INPUT_PULLDOWN : INPUT_PULLUP);
  tome::HoldDetector hold(kWakeHoldMs);
  hold.update(0, true);  // the press began about when this app started (millis() = 0)
  for (;;) {
    const bool down = digitalRead(pin) == (activeHigh ? HIGH : LOW);
    if (hold.update(millis(), down)) return true;
    if (!down) return false;
    delay(10);
  }
}

}  // namespace

void setup() {
  BoardConfig::holdPowerRails();  // power for the screen and the rest of the board
  Serial.begin(115200);           // no wait for the computer: boot speed matters more

  // Settings first: the wake hold below lights the frontlight at your brightness.
  const uint32_t loadStart = micros();
  const bool loaded = tome::loadSettings(settings);
  const uint32_t loadUs = micros() - loadStart;
  settingsSaved = settings;
  idle.setTimeout(settings.sleepMs());

  if (auto* room = static_cast<tome::DirEntry*>(
          heap_caps_malloc(kMaxListed * sizeof(tome::DirEntry), MALLOC_CAP_SPIRAM))) {
    fileListing = tome::DirListing(room, kMaxListed);
  } else {
    Serial.println("Files: no PSRAM for the listing");  // Files then shows every folder as empty
  }
  // The reader's glyph caches (made once, kept for good).
  if (auto* room = static_cast<uint8_t*>(heap_caps_malloc(kReaderCacheBytes, MALLOC_CAP_SPIRAM))) {
    readerGlyphs = new tome::GlyphCache(readerFontSource, room, kReaderCacheBytes);
  }
  if (auto* room = static_cast<uint8_t*>(heap_caps_malloc(kFallbackCacheBytes, MALLOC_CAP_SPIRAM))) {
    fallbackGlyphs = new tome::GlyphCache(fallbackFontSource, room, kFallbackCacheBytes);
  }
  if (auto* room = static_cast<uint8_t*>(heap_caps_malloc(kTitleCacheBytes, MALLOC_CAP_SPIRAM))) {
    titleGlyphs = new tome::GlyphCache(titleFontSource, room, kTitleCacheBytes);
  }
  if (auto* room = static_cast<uint8_t*>(heap_caps_malloc(kChapterCacheBytes, MALLOC_CAP_SPIRAM))) {
    chapterGlyphs = new tome::GlyphCache(chapterFontSource, room, kChapterCacheBytes);
  }
  if (readerGlyphs == nullptr || fallbackGlyphs == nullptr || titleGlyphs == nullptr || chapterGlyphs == nullptr) {
    Serial.println("Reader: no PSRAM for the glyph caches");
  }
  if (auto* room = static_cast<uint8_t*>(heap_caps_malloc(tome::BookPager::kMemoryBytes, MALLOC_CAP_SPIRAM))) {
    readingScreen.setSectionMemory(room, tome::BookPager::kMemoryBytes);
    readingScreen.setTextSettings(&settings.text, &readerFontLoader);
    readingScreen.setReadingSettings(&settings.reading);
    readingScreen.setContentsScreen(tome::screens::kContents);
    readingScreen.setBookmarks(bookshelf.marks(), &marksSaver);  // nullptr (no PSRAM): no bookmarks
    readingScreen.setBookmarksScreen(tome::screens::kBookmarks);
  } else {
    Serial.println("Reader: no PSRAM for the section");
  }
  // The current book (name + title) from NVS: Home's card needs no card read.
  bookshelf.loadCurrent();
  bookshelf.setCovers(&coverMaker, &coverBook, &pictures);
  pictureLibrary.setBooks(&bookshelf, &coverMaker, &coverBook);  // the sleep picker's book covers
  if (auto* room = static_cast<uint8_t*>(
          heap_caps_malloc(tome::LibraryScreen::kCoverScratchBytes, MALLOC_CAP_SPIRAM))) {
    libraryScreen.setCoverMemory(room);  // none: placeholders only
  }
  home.setBookshelf(&bookshelf, tome::screens::kReading);
  // A title outside ASCII needs the card font on Home; plain ASCII titles use
  // the built-in font, so boot stays quick and the card is left alone.
  if (const char* t = bookshelf.currentTitle()) {
    for (const char* c = t; *c; ++c) {
      if (static_cast<uint8_t>(*c) >= 0x80) {
        loadReaderFont();
        break;
      }
    }
  }
  homeBits = static_cast<uint8_t*>(heap_caps_malloc(tome::pictureBytes(tome::PictureKind::Home), MALLOC_CAP_SPIRAM));
  sleepBits = static_cast<uint8_t*>(heap_caps_malloc(tome::pictureBytes(tome::PictureKind::Sleep), MALLOC_CAP_SPIRAM));
  pictures.begin();
  loadHomePicture();
  homePicker.setPreviewBuffer(sleepBits);  // big enough for either kind
  sleepPicker.setPreviewBuffer(sleepBits);

  light.begin();
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1) {  // woken by the Power button
    // "I felt that": light on while you hold, at your brightness (even if you
    // had it switched off; applyLight() below puts that back).
    light.setColorTemperature(settings.light.warmth);
    light.setBrightness(settings.light.brightness);
    if (!powerHeldLongEnough()) {
      // A short press: back to sleep. The sleep picture is still on the panel.
      light.prepareForDeepSleep();
      freeink::PowerManager::powerDownRailsForSleep();
      freeink::PowerManager::deepSleepUntilPowerButton();
    }
  }
  applyLight();

  // Read the clock and battery once now, so the first Home screen has them.
  clockChip.begin();
  readClock(status);
  readBattery(status);

  freeink::applyXteinkDisplayController();  // detect this unit's panel controller
  display.begin();

  // The About page's fixed facts.
  aboutInfo.version = kVersion;
  aboutInfo.commit = TOME_COMMIT;
  aboutInfo.display = display.getControllerName();
  aboutInfo.chipModel = ESP.getChipModel();
  aboutInfo.chipRevision = ESP.getChipRevision();
  aboutInfo.cpuMhz = static_cast<int>(ESP.getCpuFreqMHz());
  aboutInfo.flashMb = static_cast<int>(ESP.getFlashChipSize() / (1024 * 1024));
  aboutInfo.startedBy = resetReasonName();

  input.begin();
  static tome::TouchMapper mapper(display.getDisplayWidth(), display.getDisplayHeight(), kRotation);
  touchMapper = &mapper;

  queue = xQueueCreate(32, sizeof(Message));
  clockQueue = xQueueCreate(2, sizeof(tome::CivilTime));
  commandQueue = xQueueCreate(2, kCommandMax);
  static tome::SystemStatus startStatus = status;  // static: must outlive setup() for the task
  // Priority 2 is above loop()'s 1, so input is read even while loop() is busy.
  xTaskCreate(ioTask, "tome_io", 4096, &startStatus, 2, &ioTaskHandle);

  navigator.setOverlay(&quickSettings);
  navigator.start();  // Home, with a full refresh
  idle.activity(millis());
  refreshIfNeeded();
  Serial.printf("SETTINGS loaded: %s in %lu us (light %s %u%% %u%% warm, sleep choice %u)\n",
                loaded ? "ok" : "FAILED, using defaults", static_cast<unsigned long>(loadUs),
                settings.light.on ? "on" : "off", settings.light.brightness, settings.light.warmth,
                settings.sleepChoice);
  Serial.printf("Tome: ready in %lu ms (started by %s, reason %d; clock %s, battery %d%%)\n",
                static_cast<unsigned long>(esp_timer_get_time() / 1000), resetReasonName(),
                static_cast<int>(esp_reset_reason()), status.timeValid ? "ok" : "NOT SET",
                status.batteryPercent);
}

// "PICTURE home|sleep /tome/images/x.bmp" or "PICTURE home|sleep builtin",
// sent over serial (the I/O task passes it here). For testing the picture
// store before the picker screen exists, and handy from the computer later.
// While a FONTTEST page is on the screen, normal redraws (clock ticks) wait
// until the next tap or button.
bool holdScreen = false;

// COVERTEST /tome/books/x.epub: makes the book's cover again (the cache in
// /tome/.cache) and shows it at the Library's sizes: Featured 196 x 294,
// Recent 132 x 198, the grid 120 x 180. Tap or a button goes back.

void handleCoverTest(const char* path) {
  if (sdFiles.mount() != tome::FileSource::Status::Ok) {
    Serial.println("ERR COVERTEST: no card");
    return;
  }
  // The book's id, as the Library makes it: name + size + last-changed time.
  FsFile f = SDCardManager::getInstance().open(path);
  if (!f) {
    Serial.printf("ERR COVERTEST: can't open %s\n", path);
    return;
  }
  uint16_t date = 0, time = 0;
  f.getModifyDateTime(&date, &time);
  const uint64_t size = f.fileSize();
  f.close();
  const char* slash = strrchr(path, '/');
  char id[tome::kBookIdChars];
  tome::bookId(slash != nullptr ? slash + 1 : path, size, (static_cast<uint32_t>(date) << 16) | time, id);

  const uint32_t start = millis();
  const tome::CoverMaker::Result result = coverMaker.ensure(coverBook, path, id, /*remake=*/true);
  Serial.printf("COVERTEST %s (id %s): %s in %lu ms\n", path, id, tome::CoverMaker::describe(result),
                static_cast<unsigned long>(millis() - start));

  tome::Canvas canvas = makeCanvas();
  canvas.clear();
  canvas.drawText(tome::fonts::NotoSans24, 24, 40, tome::CoverMaker::describe(result));
  tome::GrayImage cover;
  const uint32_t drawStart = millis();
  if (coverMaker.load(id, cover)) {
    static uint8_t* scratch = static_cast<uint8_t*>(heap_caps_malloc(132 * 198, MALLOC_CAP_SPIRAM));
    if (scratch != nullptr) {
      tome::drawCover(canvas, cover, 24, 70, tome::kCoverWidth, tome::kCoverHeight, scratch);
      tome::drawCover(canvas, cover, 240, 70, 132, 198, scratch);
      tome::drawCover(canvas, cover, 240, 300, 120, 180, scratch);
    }
    Serial.printf("COVERTEST drawn (load + 3 sizes) in %lu ms\n", static_cast<unsigned long>(millis() - drawStart));
  }
  display.displayBuffer(freeink::FreeInkDisplay::FULL_REFRESH);
  holdScreen = true;
}

void handleFontTest(const char* line) {
  tome::Canvas canvas = makeCanvas();
  if (!tome::runFontTest(line, canvas, sdFiles)) return;
  display.displayBuffer(freeink::FreeInkDisplay::FULL_REFRESH);
  holdScreen = true;
  Serial.println("OK FONTTEST (tap or press a button to go back)");
}

void handlePictureCommand(const char* line) {
  char which[8] = "", path[kCommandMax] = "";
  if (sscanf(line, "PICTURE %7s %127s", which, path) != 2 ||
      (strcmp(which, "home") != 0 && strcmp(which, "sleep") != 0)) {
    Serial.println("ERR bad PICTURE (want: PICTURE home|sleep /path/on/card.bmp|builtin)");
    return;
  }
  const tome::PictureKind kind = which[0] == 'h' ? tome::PictureKind::Home : tome::PictureKind::Sleep;
  if (strcmp(path, "builtin") == 0) {
    pictures.useBuiltIn(kind);
  } else if (const char* why = pictures.use(kind, path, sdFiles)) {
    Serial.printf("ERR PICTURE %s: %s\n", which, why);
    return;
  }
  Serial.printf("OK PICTURE %s %s\n", which, path);
  if (kind == tome::PictureKind::Home) {
    loadHomePicture();
    if (navigator.current() == tome::screens::kHome) navigator.redrawCurrent();
  }
}

// EPUBREAD <chapter> <path>: one EPUB chapter, converted, in the reading
// screen (EPUB step 6c test; the real EPUB opening is step 6d).
void handleEpubRead(const char* line) {
  if (sdFiles.mount() != tome::FileSource::Status::Ok) {
    Serial.println("ERR EPUBREAD: no card");
    return;
  }
  static tome::MemoryByteReader chapterText;
  static char title[128];
  uint32_t length = 0;
  const uint8_t* text = tome::loadEpubChapter(line, &length, title, sizeof(title));
  if (text == nullptr) return;
  bookshelf.detach();  // don't save this test's place into the current book
  chapterText.set(text, length);
  readingScreen.setGlyphs(loadReaderFont());
  readingScreen.setIndentParagraphs(true);
  readingScreen.openBook(&chapterText, title, 0);
  if (navigator.current() == tome::screens::kReading) {
    readingScreen.onEnter();
    navigator.redrawCurrent();
  } else {
    navigator.open(tome::screens::kReading);
  }
  Serial.println("OK EPUBREAD");
}

// READAT <byte>: jump the open book to the page holding that byte (a test
// command, to measure opening at a saved place without paging there).
void handleReadAt(const char* line) {
  unsigned long position = 0;
  if (sscanf(line, "READAT %lu", &position) != 1 || !bookFile.isOpen() ||
      navigator.current() != tome::screens::kReading) {
    Serial.println("ERR want: READAT <byte> while a book is open in the reader");
    return;
  }
  const uint32_t start = millis();
  readingScreen.openBook(&bookFile, "", static_cast<uint32_t>(position));
  readingScreen.onEnter();
  const tome::BookPager& pager = readingScreen.pager();
  Serial.printf("OK READAT %lu -> section %d page %d (byte %lu) in %lu ms\n", position, pager.section() + 1,
                pager.pageInSection() + 1, static_cast<unsigned long>(readingScreen.position()),
                static_cast<unsigned long>(millis() - start));
  navigator.redrawCurrent();
}

void loop() {
  // Handle everything waiting, then draw once.
  bool busy = false;  // input or a command this time round
  Message m;
  while (xQueueReceive(queue, &m, 0) == pdTRUE) {
    if (m.kind == Message::Kind::Status) {
      status = m.status;
      navigator.statusChanged();  // the time or battery shown has changed
      continue;
    }
    idle.activity(millis());
    busy = true;
    if (holdScreen) {  // any input ends the font test page
      holdScreen = false;
      navigator.redrawCurrent();
    }
    if (m.event.type == tome::EventType::ButtonLongPress && m.event.button == tome::Button::Power) {
      goToSleep("power button");
    }
    char text[40];
    tome::describe(m.event, text, sizeof(text));
    const uint32_t handleStart = millis();
    navigator.handle(m.event);
    Serial.printf("EVENT %s -> screen %u%s (%lu ms)\n", text, navigator.current(),
                  navigator.overlayOpen() ? " (quick settings)" : "",
                  static_cast<unsigned long>(millis() - handleStart));
    if (navigator.current() == tome::screens::kReading) {
      const tome::GlyphCache* cache = readerFontSource.isOpen() ? readerGlyphs : fallbackGlyphs;
      const tome::GlyphCache::Stats g = cache ? cache->stats() : tome::GlyphCache::Stats{};
      const tome::BookPager& pager = readingScreen.pager();
      Serial.printf("READER section %d/%d page %d (%d known%s) at byte %lu of %lu; book reads %lu (%lu ms); "
                    "glyphs %lu hits %lu misses\n",
                    pager.section() + 1, pager.sectionCount(), pager.pageInSection() + 1, pager.pagesKnown(),
                    pager.sectionComplete() ? ", all" : "", static_cast<unsigned long>(readingScreen.position()),
                    static_cast<unsigned long>(bookFile.size()),
                    static_cast<unsigned long>(bookFile.reads), static_cast<unsigned long>(bookFile.micros / 1000),
                    static_cast<unsigned long>(g.hits), static_cast<unsigned long>(g.misses));
      bookshelf.savePosition(readingScreen.position(), readingScreen.chapter(), readingScreen.bookPercent());  // every turn: a power cut loses nothing
    }
    if (settings.light != lightApplied) {
      // Light first, before the ~0.5 s redraw: you see the change right away.
      applyLight();
      Serial.printf("LIGHT %s %u%% %u%% warm\n", settings.light.on ? "on" : "off",
                    settings.light.brightness, settings.light.warmth);
    }
    idle.setTimeout(settings.sleepMs());
    if (clockRequest.pending) {
      clockRequest.pending = false;
      xQueueSend(clockQueue, &clockRequest.time, 0);  // the I/O task writes the chip
    }
    // Done changing things? (Not while quick settings or the Settings screen is open.)
    if (!navigator.overlayOpen() && navigator.current() != tome::screens::kSettings) {
      saveSettingsNow("done changing");
    }
    if (navigator.takeSleepRequest()) goToSleep("quick settings");
  }

  char command[kCommandMax];
  while (xQueueReceive(commandQueue, command, 0) == pdTRUE) {
    busy = true;
    if (strncmp(command, "FONTTEST ", 9) == 0) {
      handleFontTest(command);
    } else if (strncmp(command, "READAT ", 7) == 0) {
      handleReadAt(command);
    } else if (strncmp(command, "ZIPTEST ", 8) == 0) {
      tome::runZipTest(command + 8, sdFiles);
    } else if (strncmp(command, "EPUBINFO ", 9) == 0) {
      tome::runEpubInfo(command + 9, sdFiles);
    } else if (strncmp(command, "EPUBREAD ", 9) == 0) {
      handleEpubRead(command);
    } else if (strncmp(command, "COVERTEST ", 10) == 0) {
      handleCoverTest(command + 10);
    } else {
      handlePictureCommand(command);
    }
  }


  if (holdScreen) {
    navigator.takeRefresh();  // drop redraws while the font test page is up
  } else {
    refreshIfNeeded();
    // Nothing to do: the screen's slow background work (the Library makes one
    // missing cover, 0.6-1 s). Input that arrives meanwhile waits in the queue.
    if (!busy) navigator.idle();  // its redraw, if any, comes next time round
  }
  if (idle.expired(millis())) goToSleep("idle");
  delay(10);
}
