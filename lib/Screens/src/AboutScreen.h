// AboutScreen: Settings > About. What's running and how the reader is doing.
//
//   Tome          0.2 (2698395)
//   Battery       87%, 4.12 V, charging
//   Display       UC8279
//   Chip          ESP32-S3 v0.2, 240 MHz
//   Free RAM      335 KB + 8189 KB PSRAM
//   Flash         16 MB
//   Awake for     12 min 03 s
//   Started by    deep-sleep wake
//   SD card       step 5
//
// Read-only. main.cpp fills an AboutInfo (screens never read hardware): the
// fixed facts once at boot, the changing ones (memory, awake time) before
// each redraw of this page. Battery comes from SystemStatus.
//
// Plain C++ only: builds and tests on the computer.

#pragma once

#include <cstdint>

#include "Screen.h"
#include "SystemStatus.h"

namespace tome {

struct AboutInfo {
  const char* version = "?";      // hand-set, e.g. "0.2"
  const char* commit = "?";       // from git at build time, e.g. "2698395" or "...-dirty"
  const char* display = "?";      // the panel controller FreeInk found, e.g. "UC8279"
  const char* chipModel = "?";    // "ESP32-S3"
  int chipRevision = 0;           // ESP-IDF style: major * 100 + minor (2 = v0.2)
  int cpuMhz = 0;
  int flashMb = 0;
  uint32_t freeInternalKb = 0;
  uint32_t freePsramKb = 0;
  uint32_t awakeSeconds = 0;      // since this boot or wake
  const char* startedBy = "?";    // "deep-sleep wake", "power-on"...
};

class AboutScreen : public Screen {
 public:
  AboutScreen(const SystemStatus& status, const AboutInfo& info) : status_(status), info_(info) {}

  Response onEvent(const InputEvent&) override { return Response::nothing(); }
  bool hasBackButton() const override { return true; }
  void draw(Canvas& canvas) override;

  // The value text of each row, in order (for tests and drawing).
  static constexpr int kRows = 9;
  static const char* label(int row);
  static void value(int row, const AboutInfo& info, const SystemStatus& status, char* out, unsigned size);

 private:
  const SystemStatus& status_;
  const AboutInfo& info_;
};

}  // namespace tome
