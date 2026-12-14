#include "AppsScreen.h"

#include "ScreenIds.h"
#include "Widgets.h"
#include "art/AppFiles.h"
#include "art/AppFlyleaf.h"
#include "art/AppKioku.h"
#include "art/AppSettings.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSans24Bold.h"
#include "fonts/NotoSerif32.h"

namespace tome {

namespace {

constexpr int kTitleBaseline = kStatusBarHeight + 56;  // same place as other screens' titles
constexpr int kGridTop = 128;
constexpr int kColumns = 3;
constexpr int kGap = 16;
constexpr int kTileW = (480 - 2 * kMargin - (kColumns - 1) * kGap) / kColumns;  // 133 px
constexpr int kTileH = 136;
constexpr int kBorder = 2;

struct Tile {
  const char* label;
  const Bitmap* icon;  // nullptr for a "later" tile
  int target;          // screen to open, or -1 for a "later" tile
  const char* note;    // "later" tiles only: the line under the name
  const char* note2;   // optional third line ("maybe later" is 134 px: too wide for one line)
};

const Tile kTiles[AppsScreen::kTileCount] = {
    {"Flyleaf", &images::AppFlyleaf, screens::kLibrary, nullptr, nullptr},
    {"Kioku", &images::AppKioku, screens::kKioku, nullptr, nullptr},
    {"Files", &images::AppFiles, screens::kFiles, nullptr, nullptr},
    {"Settings", &images::AppSettings, screens::kSettings, nullptr, nullptr},
    {"About", nullptr, -1, "later", nullptr},
    {"Calendar", nullptr, -1, "maybe", "later"},
};

}  // namespace

Rect AppsScreen::tileArea(int index) {
  const int col = index % kColumns;
  const int row = index / kColumns;
  return {kMargin + col * (kTileW + kGap), kGridTop + row * (kTileH + kGap), kTileW, kTileH};
}

int AppsScreen::targetAt(int x, int y) {
  for (int i = 0; i < kTileCount; ++i) {
    if (tileArea(i).contains(x, y)) return kTiles[i].target;
  }
  return -1;
}

Response AppsScreen::onEvent(const InputEvent& event) {
  if (event.type != EventType::Tap) return Response::nothing();
  const int target = targetAt(event.x, event.y);
  if (target < 0) return Response::nothing();
  return Response::open(static_cast<ScreenId>(target));
}

void AppsScreen::draw(Canvas& canvas) {
  using namespace fonts;
  canvas.clear();
  drawStatusBar(canvas, status_, /*withTime=*/true, /*withLine=*/true);
  canvas.drawText(NotoSerif32, kMargin, kTitleBaseline, "Apps");

  for (int i = 0; i < kTileCount; ++i) {
    const Rect a = tileArea(i);
    const Tile& t = kTiles[i];
    const int mid = a.x + a.w / 2;
    if (t.icon != nullptr) {
      // Icon over label, the pair centred in the tile.
      canvas.drawRect(a.x, a.y, a.w, a.h, kBorder);
      canvas.drawBitmap(*t.icon, mid - t.icon->width / 2, a.y + 22);
      drawTextCentered(canvas, NotoSans24Bold, mid, a.y + 108, t.label);
    } else {
      // "Coming later": dashed border, name and note, no icon.
      canvas.drawDashedRect(a.x, a.y, a.w, a.h, kBorder);
      if (t.note2 == nullptr) {
        drawTextCentered(canvas, NotoSans24Bold, mid, a.y + 64, t.label);
        drawTextCentered(canvas, NotoSans24, mid, a.y + 96, t.note);
      } else {
        drawTextCentered(canvas, NotoSans24Bold, mid, a.y + 48, t.label);
        drawTextCentered(canvas, NotoSans24, mid, a.y + 80, t.note);
        drawTextCentered(canvas, NotoSans24, mid, a.y + 108, t.note2);
      }
    }
  }
}

}  // namespace tome
