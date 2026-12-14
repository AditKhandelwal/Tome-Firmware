// Tome firmware entry point.
//
// Bring-up test for the microSD card:
//   1. Mount the card and time it.
//   2. List every folder and file to serial, one entry at a time (nothing is
//      collected into a big list), up to 4 folders deep.
//   3. Read the biggest file in 4 KB pieces and time it (how Flyleaf will read books).
//   4. Safe write: write 1 MB to /tome/test.tmp, switch it into place as
//      /tome/test.bin, then read it back and check every byte.
//
//   Right   run the whole test again
//
// Safeguards learned from CrossPoint's notes on real, damaged cards: a depth
// limit (a broken folder can contain itself), unreadable entries are skipped,
// and a name listed twice in one folder is logged and skipped.
// Hidden folders (like Xteink's XTData / XTCache) are listed but not opened.
//
// The frontlight test that was here before is in commit 472396b.

#include <Arduino.h>
#include <BoardConfig.h>
#include <FreeInkDisplay.h>
#include <FrontlightManager.h>
#include <InputManager.h>
#include <SDCardManager.h>
#include <XteinkDetect.h>
#include <freertos/queue.h>

#include <cstring>

#include "Canvas.h"
#include "FileNames.h"
#include "InputEvent.h"
#include "fonts/NotoSerif32.h"

namespace {

freeink::FreeInkDisplay display(0, 0, 0, 0, 0, 0);  // pins come from BoardConfig::ACTIVE
InputManager input;
FrontlightManager light;
constexpr auto kRotation = tome::Canvas::Rotation::PortraitFlipped;  // upright on the X4 Pro
const tome::Font& kFont = tome::fonts::NotoSerif32;

// --- Producer: input task (Right only) ---------------------------------------------

QueueHandle_t eventQueue = nullptr;

void inputTask(void*) {
  for (;;) {
    input.update();
    if (input.wasPressed(InputManager::BTN_DOWN) || input.wasPressed(InputManager::BTN_RIGHT)) {
      const tome::InputEvent e = tome::InputEvent::press(tome::Button::Right);
      xQueueSend(eventQueue, &e, 0);
    }
    vTaskDelay(pdMS_TO_TICKS(15));
  }
}

// --- Results -------------------------------------------------------------------------

constexpr int kMaxDepth = 4;     // folders below the root that are opened
constexpr int kSeenPerDir = 128;  // names remembered per folder for the duplicate check
constexpr int kTopShown = 6;      // top-level names shown on screen

struct Results {
  bool mounted = false;
  const char* mountError = "";
  unsigned long mountMs = 0;
  uint64_t totalBytes = 0, usedBytes = 0;
  unsigned long usedMs = 0;  // how long counting the used space took

  int folders = 0, files = 0, epubs = 0, hidden = 0;
  int skipped = 0, duplicates = 0, tooDeep = 0;
  unsigned long walkMs = 0;

  char biggestPath[512] = "";
  uint64_t biggestSize = 0;
  uint64_t readBytes = 0;
  unsigned long readMs = 0;

  bool writeOk = false;
  const char* writeStep = "";  // where the write test stopped, if it failed
  unsigned long writeMs = 0, replaceMs = 0, verifyMs = 0;

  char top[kTopShown][64] = {};
  int topCount = 0;
};
Results r;

// Shared buffers for the walk: one path and one name, reused for every entry.
char pathBuf[512];  // FAT limits each name to 255 characters, not the whole path
char nameBuf[256];
uint32_t seen[kMaxDepth + 1][kSeenPerDir];  // name fingerprints, one row per depth
uint8_t ioBuf[4096];                        // 4 KB: one piece of a read or write

const char* errorName(SDCardManager::StartupError e) {
  switch (e) {
    case SDCardManager::StartupError::None: return "none";
    case SDCardManager::StartupError::CardNotDetected: return "no card";
    case SDCardManager::StartupError::CardCommunicationFailure: return "card not answering";
    case SDCardManager::StartupError::VolumeMountFailed: return "can't mount (format?)";
    default: return "unknown";
  }
}

// --- 2. Walk ---------------------------------------------------------------------------

// List the entries of `dir`, whose path is pathBuf[0..pathLen), and walk into
// its folders. Recursion depth is capped at kMaxDepth.
void walk(FsFile& dir, size_t pathLen, int depth) {
  int seenCount = 0;
  FsFile entry;
  while (entry.openNext(&dir, O_RDONLY)) {
    if (entry.getName(nameBuf, sizeof(nameBuf)) == 0) {
      ++r.skipped;
      Serial.printf("SKIP unreadable name in %s\n", pathBuf);
      entry.close();
      continue;
    }

    // Duplicate check: same fingerprint already seen in this folder?
    const uint32_t h = tome::nameHash(nameBuf);
    bool dup = false;
    for (int i = 0; i < seenCount; ++i) dup = dup || seen[depth][i] == h;
    if (dup) {
      ++r.duplicates;
      Serial.printf("DUPLICATE %s/%s (skipped)\n", pathBuf, nameBuf);
      entry.close();
      continue;
    }
    if (seenCount < kSeenPerDir) seen[depth][seenCount++] = h;

    size_t len = pathLen;
    if (!tome::appendPath(pathBuf, sizeof(pathBuf), len, nameBuf)) {
      ++r.skipped;
      Serial.printf("SKIP path too long: %s/%s\n", pathBuf, nameBuf);
      entry.close();
      continue;
    }

    const bool isDir = entry.isDir();
    const bool isHidden = tome::isHiddenName(nameBuf) || entry.isHidden();
    char size[16] = "";
    if (!isDir) tome::formatSize(entry.fileSize(), size, sizeof(size));
    Serial.printf("%*s%s%s  %s%s\n", depth * 2, "", nameBuf, isDir ? "/" : "", size,
                  isHidden ? "  (hidden)" : "");

    if (depth == 0 && !isHidden && r.topCount < kTopShown) {
      snprintf(r.top[r.topCount++], sizeof(r.top[0]), "%s%s", nameBuf, isDir ? "/" : "");
    }

    if (isHidden) ++r.hidden;
    if (isDir) {
      ++r.folders;
      if (isHidden) {
        // listed, not opened
      } else if (depth + 1 > kMaxDepth) {
        ++r.tooDeep;
        Serial.printf("%*s(too deep, not opened)\n", depth * 2 + 2, "");
      } else {
        walk(entry, len, depth + 1);
      }
    } else {
      ++r.files;
      if (tome::hasExtension(nameBuf, ".epub")) ++r.epubs;
      if (!isHidden && entry.fileSize() > r.biggestSize) {
        r.biggestSize = entry.fileSize();
        strncpy(r.biggestPath, pathBuf, sizeof(r.biggestPath) - 1);
      }
    }
    entry.close();
    pathBuf[pathLen] = '\0';  // back to this folder's path
  }
}

// --- 3. Read speed ---------------------------------------------------------------------

constexpr uint64_t kReadCap = 8ull * 1024 * 1024;  // stop after 8 MB to keep the test short

void readTest() {
  if (r.biggestPath[0] == '\0') return;
  FsFile f = SdMan.open(r.biggestPath, O_RDONLY);
  if (!f) {
    Serial.printf("READ can't open %s\n", r.biggestPath);
    return;
  }
  const unsigned long start = millis();
  int n;
  while (r.readBytes < kReadCap && (n = f.read(ioBuf, sizeof(ioBuf))) > 0) r.readBytes += n;
  r.readMs = millis() - start;
  f.close();
  Serial.printf("READ %s: %llu bytes in %lu ms\n", r.biggestPath, r.readBytes, r.readMs);
}

// --- 4. Safe write -----------------------------------------------------------------------

constexpr int kWriteChunks = 256;  // 256 x 4 KB = 1 MB

// A different, predictable byte at every position, so a misplaced piece shows up.
uint8_t patternByte(uint32_t offset) { return static_cast<uint8_t>(offset * 7 + (offset >> 12)); }

void fillChunk(int chunk) {
  for (size_t i = 0; i < sizeof(ioBuf); ++i) ioBuf[i] = patternByte(chunk * sizeof(ioBuf) + i);
}

void writeTest() {
  r.writeStep = "mkdir";
  if (!SdMan.ensureDirectoryExists("/tome")) return;

  // a) Write the new copy under a temporary name. The real file is untouched,
  //    so a power cut here loses only the temporary file.
  r.writeStep = "write";
  unsigned long start = millis();
  FsFile f = SdMan.open("/tome/test.tmp", O_WRONLY | O_CREAT | O_TRUNC);
  if (!f) return;
  for (int c = 0; c < kWriteChunks; ++c) {
    fillChunk(c);
    if (f.write(ioBuf, sizeof(ioBuf)) != sizeof(ioBuf)) {
      f.close();
      return;
    }
  }
  const bool synced = f.sync();  // push everything out of SdFat's cache onto the card
  f.close();
  r.writeMs = millis() - start;
  if (!synced) return;

  // b) Switch it into place. FreeInk's replaceFile renames the old file to
  //    .bak, the new one into place, then deletes the .bak, and on the next
  //    call puts the .bak back if a power cut stopped it halfway.
  r.writeStep = "replace";
  start = millis();
  if (!SdMan.replaceFile("/tome/test.tmp", "/tome/test.bin")) return;
  r.replaceMs = millis() - start;

  // c) Read it back and check every byte.
  r.writeStep = "verify";
  start = millis();
  f = SdMan.open("/tome/test.bin", O_RDONLY);
  if (!f) return;
  bool same = f.fileSize() == static_cast<uint64_t>(kWriteChunks) * sizeof(ioBuf);
  uint8_t expected[sizeof(ioBuf)];
  for (int c = 0; same && c < kWriteChunks; ++c) {
    fillChunk(c);
    memcpy(expected, ioBuf, sizeof(ioBuf));
    same = f.read(ioBuf, sizeof(ioBuf)) == static_cast<int>(sizeof(ioBuf)) &&
           memcmp(ioBuf, expected, sizeof(ioBuf)) == 0;
  }
  f.close();
  r.verifyMs = millis() - start;
  if (!same) return;

  r.writeStep = "done";
  r.writeOk = true;
}

// --- Whole test --------------------------------------------------------------------------

void runTest() {
  r = Results();
  Serial.println("SD test: start");

  unsigned long start = millis();
  r.mounted = SdMan.begin();
  r.mountMs = millis() - start;
  r.mountError = errorName(SdMan.startupError());
  Serial.printf("MOUNT ok=%d ms=%lu error=%s\n", r.mounted ? 1 : 0, r.mountMs, r.mountError);
  if (!r.mounted) return;

  r.totalBytes = SdMan.sdTotalBytes();
  start = millis();
  r.usedBytes = SdMan.sdUsedBytes();
  r.usedMs = millis() - start;
  Serial.printf("SIZE total=%llu used=%llu (counting used took %lu ms)\n", r.totalBytes,
                r.usedBytes, r.usedMs);

  Serial.println("LIST /");
  start = millis();
  FsFile root = SdMan.open("/", O_RDONLY);
  if (root) {
    strcpy(pathBuf, "/");
    walk(root, 1, 0);
    root.close();
  }
  r.walkMs = millis() - start;
  Serial.printf("WALK folders=%d files=%d epubs=%d hidden=%d skipped=%d duplicates=%d tooDeep=%d ms=%lu\n",
                r.folders, r.files, r.epubs, r.hidden, r.skipped, r.duplicates, r.tooDeep, r.walkMs);

  readTest();
  writeTest();
  Serial.printf("WRITE ok=%d step=%s write_ms=%lu replace_ms=%lu verify_ms=%lu\n", r.writeOk ? 1 : 0,
                r.writeStep, r.writeMs, r.replaceMs, r.verifyMs);
}

// --- Screen ------------------------------------------------------------------------------

// KB per second; 0 if nothing was timed.
unsigned long kbPerSec(uint64_t bytes, unsigned long ms) {
  return ms == 0 ? 0 : static_cast<unsigned long>(bytes * 1000 / 1024 / ms);
}

// Shorten `text` (in place) until it fits `maxWidth` pixels.
void fitWidth(char* text, int maxWidth) {
  size_t len = strlen(text);
  while (len > 0 && tome::Canvas::textWidth(kFont, text) > maxWidth) text[--len] = '\0';
}

void show() {
  tome::Canvas canvas(display.getFrameBuffer(), display.getDisplayWidth(),
                      display.getDisplayHeight(), kRotation);
  canvas.clear();
  const int x = 20;
  int y = 50;
  auto line = [&](const char* text) {
    char buf[96];
    strncpy(buf, text, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    fitWidth(buf, canvas.width() - 2 * x);
    canvas.drawText(kFont, x, y, buf);
    y += kFont.lineHeight;
  };
  char s[96], a[16], b[16];

  line("SD card test");
  if (!r.mounted) {
    snprintf(s, sizeof(s), "Mount failed: %s", r.mountError);
    line(s);
  } else {
    snprintf(s, sizeof(s), "Mounted in %lu ms", r.mountMs);
    line(s);
    tome::formatSize(r.totalBytes, a, sizeof(a));
    tome::formatSize(r.usedBytes, b, sizeof(b));
    snprintf(s, sizeof(s), "%s, %s used", a, b);
    line(s);
    snprintf(s, sizeof(s), "%d folders, %d files", r.folders, r.files);
    line(s);
    snprintf(s, sizeof(s), "%d epub, %d hidden", r.epubs, r.hidden);
    line(s);
    snprintf(s, sizeof(s), "skip %d dup %d deep %d", r.skipped, r.duplicates, r.tooDeep);
    line(s);
    snprintf(s, sizeof(s), "Read %lu KB/s", kbPerSec(r.readBytes, r.readMs));
    line(s);
    if (r.writeOk) {
      snprintf(s, sizeof(s), "Write 1 MB: %lu KB/s", kbPerSec(1024 * 1024, r.writeMs));
    } else {
      snprintf(s, sizeof(s), "Write FAILED at %s", r.writeStep);
    }
    line(s);
    y += 10;
    for (int i = 0; i < r.topCount; ++i) line(r.top[i]);
  }
  canvas.drawText(kFont, x, 775, "Right: run again");
  display.displayBuffer(freeink::FreeInkDisplay::FULL_REFRESH);
}

}  // namespace

void setup() {
  BoardConfig::holdPowerRails();
  Serial.begin(115200);
  delay(1500);  // give the computer a moment to open the USB serial port
  Serial.println("Tome: booting (SD card test)");

  // SD first, before the display and the input task, as CrossPoint does.
  // (Tried while chasing a mount failure; the real cause was the card Xteink
  // ships with, which returns only 0xFF data to FreeInk's driver. See the log.)
  runTest();

  // Frontlight on, so the screen is easy to read (30% and an even warm/cool
  // mix, from the frontlight test). Started after the SD test to keep that unchanged.
  light.begin();
  light.setColorTemperature(50);
  light.setBrightness(30);

  freeink::applyXteinkDisplayController();
  display.begin();

  input.begin();
  eventQueue = xQueueCreate(8, sizeof(tome::InputEvent));
  xTaskCreate(inputTask, "tome_input", 4096, nullptr, 2, nullptr);

  show();
  Serial.println("Tome: ready. Right = run again");
}

void loop() {
  tome::InputEvent e;
  if (xQueueReceive(eventQueue, &e, 0) == pdTRUE) {
    runTest();
    show();
  }
  delay(10);
}
