#include "AboutScreen.h"

#include <cstdio>

#include "IdleTimer.h"  // formatDuration
#include "Widgets.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSans24Bold.h"
#include "fonts/NotoSerif32.h"

namespace tome {

namespace {
constexpr int kTitleBaseline = kStatusBarHeight + 56;
constexpr int kListTop = 124;
constexpr int kRowH = 56;
const char* const kLabels[AboutScreen::kRows] = {"Tome",        "Battery",   "Display",
                                                 "Chip",        "Free RAM",    "Flash",
                                                 "Awake for",   "Started by", "SD card"};
}  // namespace

const char* AboutScreen::label(int row) { return (row >= 0 && row < kRows) ? kLabels[row] : ""; }

void AboutScreen::value(int row, const AboutInfo& info, const SystemStatus& status, char* out, unsigned size) {
  if (size == 0) return;
  out[0] = '\0';
  switch (row) {
    case 0: snprintf(out, size, "%s (%s)", info.version, info.commit); break;
    case 1: {
      if (status.batteryPercent < 0) {
        snprintf(out, size, "unknown");
        break;
      }
      int n = snprintf(out, size, "%d%%", status.batteryPercent);
      if (status.batteryMillivolts > 0 && n > 0 && static_cast<unsigned>(n) < size) {
        n += snprintf(out + n, size - n, ", %d.%02d V", status.batteryMillivolts / 1000,
                      (status.batteryMillivolts % 1000) / 10);
      }
      if (status.charging && n > 0 && static_cast<unsigned>(n) < size) snprintf(out + n, size - n, ", charging");
      break;
    }
    case 2: snprintf(out, size, "%s", info.display); break;
    case 3:
      snprintf(out, size, "%s v%d.%d, %d MHz", info.chipModel, info.chipRevision / 100, info.chipRevision % 100,
               info.cpuMhz);
      break;
    case 4:
      snprintf(out, size, "%lu KB + %lu KB PSRAM", static_cast<unsigned long>(info.freeInternalKb),
               static_cast<unsigned long>(info.freePsramKb));
      break;
    case 5: snprintf(out, size, "%d MB", info.flashMb); break;
    case 6: formatDuration(info.awakeSeconds, out, size); break;
    case 7: snprintf(out, size, "%s", info.startedBy); break;
    case 8: snprintf(out, size, "step 5"); break;  // the SD card is mounted from step 5 (Files)
    default: break;
  }
}

void AboutScreen::draw(Canvas& canvas) {
  using namespace fonts;
  canvas.clear();
  drawStatusBar(canvas, status_, /*withTime=*/true, /*withLine=*/true);
  canvas.drawText(NotoSerif32, kMargin, kTitleBaseline, "About");
  char text[48];
  for (int row = 0; row < kRows; ++row) {
    const int top = kListTop + row * kRowH;
    canvas.drawText(NotoSans24, kMargin, top + 37, kLabels[row]);
    value(row, info_, status_, text, sizeof(text));
    drawTextRight(canvas, NotoSans24Bold, canvas.width() - kMargin, top + 37, text);
    canvas.fillRect(kMargin, top + kRowH - 1, canvas.width() - 2 * kMargin, 1);  // thin line
  }
}

}  // namespace tome
