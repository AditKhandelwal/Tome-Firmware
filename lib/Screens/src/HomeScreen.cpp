#include "HomeScreen.h"

#include <cstdio>

#include "ScreenIds.h"
#include "Widgets.h"
#include "art/HomeDefault.h"
#include "art/IconApps.h"
#include "art/IconFiles.h"
#include "art/IconKioku.h"
#include "art/IconLibrary.h"
#include "art/IconSettings.h"
#include "fonts/NotoSans22Bold.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSans24Bold.h"
#include "fonts/NotoSans26.h"
#include "fonts/NotoSans30.h"
#include "fonts/NotoSans30Bold.h"
#include "fonts/NotoSerifDigits96.h"

namespace tome {

namespace {

// Vertical positions, logical pixels (see the mockup's Home artboard).
constexpr int kClockBaseline = 132;   // bottom of the big digits
constexpr int kDateBaseline = 178;
constexpr int kPictureTop = 196;      // 432 x 176 picture
constexpr int kCardTop = 390;         // "continue reading", 120 tall
constexpr int kCardHeight = 120;
constexpr int kCoverW = 76, kCoverH = 112;
constexpr int kProgressHeight = 14;  // the Continue reading bar
constexpr int kProgressGap = 10;     // between the bar and its percent
constexpr int kShortcutTop = 526;     // five shortcuts, 104 tall
constexpr int kShortcutHeight = 104;
constexpr int kShortcutsLeft = 0;     // 5 columns across the whole 480 px: "Settings" needs 93
constexpr int kShortcutWidth = 480 / HomeScreen::kShortcutCount;  // 96 px
constexpr int kTileTop = 646;         // two tiles, 132 tall
constexpr int kTileHeight = 132;
constexpr int kTileGap = 12;
constexpr int kTileWidth = (480 - 2 * kMargin - kTileGap) / 2;  // 210 px

struct Shortcut {
  const char* label;
  const Bitmap* icon;
  ScreenId target;
};

const Shortcut kShortcuts[HomeScreen::kShortcutCount] = {
    {"Files", &images::IconFiles, screens::kFiles},
    {"Library", &images::IconLibrary, screens::kLibrary},
    {"Kioku", &images::IconKioku, screens::kKioku},
    {"Settings", &images::IconSettings, screens::kSettings},
    {"Apps", &images::IconApps, screens::kApps},
};

}  // namespace

Rect HomeScreen::shortcutArea(int index) {
  return {kShortcutsLeft + index * kShortcutWidth, kShortcutTop, kShortcutWidth, kShortcutHeight};
}

// A bar with the percent after it, on the text line ending at `baselineY`.
// The bar's length doesn't change with the number ("100%" room is kept).
void HomeScreen::drawProgress(Canvas& canvas, int x, int baselineY, int width, int percent) {
  if (percent < 0) return;  // unknown: nothing rather than a wrong bar
  char text[8];
  snprintf(text, sizeof(text), "%d%%", percent > 100 ? 100 : percent);
  const int barW = width - Canvas::textWidth(fonts::NotoSans22Bold, "100%") - kProgressGap;
  const int barY = baselineY - 14;
  canvas.drawRect(x, barY, barW, kProgressHeight, 2);
  const int inside = barW - 4;
  canvas.fillRect(x + 2, barY + 2, inside * (percent > 100 ? 100 : percent) / 100, kProgressHeight - 4);
  canvas.drawText(fonts::NotoSans22Bold, x + barW + kProgressGap, baselineY, text);
}

Rect HomeScreen::bookCardArea() { return {kMargin, kCardTop, 480 - 2 * kMargin, kCardHeight}; }

Rect HomeScreen::readingTileArea() { return {kMargin, kTileTop, kTileWidth, kTileHeight}; }

Rect HomeScreen::kiokuTileArea() {
  return {kMargin + kTileWidth + kTileGap, kTileTop, kTileWidth, kTileHeight};
}

int HomeScreen::targetAt(int x, int y) {
  for (int i = 0; i < kShortcutCount; ++i) {
    if (shortcutArea(i).contains(x, y)) return kShortcuts[i].target;
  }
  if (bookCardArea().contains(x, y)) return screens::kLibrary;  // no book yet: the library
  if (kiokuTileArea().contains(x, y)) return screens::kKioku;
  // Until its stats widget exists (Phase 6), the Reading tile opens the
  // library too, so no part of Home is a dead spot (user's choice, 2026-12-14).
  if (readingTileArea().contains(x, y)) return screens::kLibrary;
  return -1;
}

const Bitmap& HomeScreen::builtInPicture() { return images::HomeDefault; }

Response HomeScreen::onEvent(const InputEvent& event) {
  if (event.type != EventType::Tap) return Response::nothing();
  // The Continue reading card opens the current book at its saved page.
  if (bookCardArea().contains(event.x, event.y) && shelf_ != nullptr && shelf_->currentTitle() != nullptr) {
    if (shelf_->openCurrent()) return Response::open(readerId_);
    // Gone (deleted, another card): the Library instead.
  }
  const int target = targetAt(event.x, event.y);
  if (target < 0) return Response::nothing();
  return Response::open(static_cast<ScreenId>(target));
}

void HomeScreen::draw(Canvas& canvas) {
  using namespace fonts;
  canvas.clear();
  const int centerX = canvas.width() / 2;

  drawStatusBar(canvas, status_, /*withTime=*/false, /*withLine=*/false);

  // Big clock: "9:30" in the 96 px digits, "PM" smaller beside it, centred as a pair.
  char time[8] = "";  // stays empty if the clock isn't set: a bar is drawn instead
  char date[32] = "Clock not set";
  if (status_.timeValid) {
    formatTime12(status_.now, time, sizeof(time));
    formatLongDate(status_.now, date, sizeof(date));
  }
  constexpr int kAmPmGap = 10;
  const char* suffix = status_.timeValid ? amPm(status_.now) : "";
  const int clockW = Canvas::textWidth(NotoSerifDigits96, time);
  const int suffixW = Canvas::textWidth(NotoSans30, suffix);
  const int clockX = centerX - (clockW + kAmPmGap + suffixW) / 2;
  const int afterClock = canvas.drawText(NotoSerifDigits96, clockX, kClockBaseline, time);
  if (!status_.timeValid) {
    // The digits font has no '-', so the "no time" mark is a plain bar.
    canvas.fillRect(centerX - 60, kClockBaseline - 36, 120, 8);
  }
  canvas.drawText(NotoSans30, afterClock + kAmPmGap, kClockBaseline, suffix);
  drawTextCentered(canvas, NotoSans26, centerX, kDateBaseline, date);

  canvas.drawBitmap(picture_ != nullptr ? *picture_ : images::HomeDefault, kMargin, kPictureTop);

  // Continue reading: the current book (cover picture in Phase 5), or an
  // invitation to the Library.
  const Rect card = bookCardArea();
  canvas.drawRect(card.x, card.y + (kCardHeight - kCoverH) / 2, kCoverW, kCoverH, 2);  // empty cover
  const int textX = card.x + kCoverW + 16;
  canvas.drawText(NotoSans22Bold, textX, card.y + 28, "CONTINUE READING");
  const char* title = shelf_ != nullptr ? shelf_->currentTitle() : nullptr;
  if (title != nullptr) {
    const int textW = card.right() - textX;
    const char* chapter = shelf_->currentChapter();
    if (chapter == nullptr) {  // label / title / progress
      drawTitleText(canvas, titleGlyphs_, NotoSans30Bold, textX, card.y + 70, textW, title);
      drawProgress(canvas, textX, card.y + 106, textW, shelf_->currentPercent());
    } else {  // a tighter four lines: the chapter under the title
      drawTitleText(canvas, titleGlyphs_, NotoSans30Bold, textX, card.y + 62, textW, title);
      drawTitleText(canvas, chapterGlyphs_, NotoSans24, textX, card.y + 90, textW, chapter);
      drawProgress(canvas, textX, card.y + 116, textW, shelf_->currentPercent());
    }
  } else {
    canvas.drawText(NotoSans30Bold, textX, card.y + 70, "No book yet");
    canvas.drawText(NotoSans24, textX, card.y + 106, "Tap to open the library");
  }

  // Shortcuts: icon over label, centred in each column.
  for (int i = 0; i < kShortcutCount; ++i) {
    const Rect a = shortcutArea(i);
    const int mid = a.x + a.w / 2;
    const Bitmap& icon = *kShortcuts[i].icon;
    canvas.drawBitmap(icon, mid - icon.width / 2, a.y + 12);
    drawTextCentered(canvas, NotoSans24, mid, a.y + 88, kShortcuts[i].label);
  }

  // Tiles: Reading on the left, Kioku on the right (user's order, 2026-12-14).
  // Notes take two lines: one line of 24 px text doesn't fit a 210 px tile.
  const Rect reading = readingTileArea();
  canvas.drawRect(reading.x, reading.y, reading.w, reading.h, 2);
  canvas.drawText(NotoSans24Bold, reading.x + 16, reading.y + 38, "Reading");
  canvas.drawText(NotoSans24, reading.x + 16, reading.bottom() - 52, "Reading stats");
  canvas.drawText(NotoSans24, reading.x + 16, reading.bottom() - 20, "in Phase 6");

  const Rect kioku = kiokuTileArea();
  canvas.drawRect(kioku.x, kioku.y, kioku.w, kioku.h, 2);
  canvas.drawText(NotoSans24Bold, kioku.x + 16, kioku.y + 38, "Kioku");
  canvas.drawText(NotoSans24, kioku.x + 16, kioku.bottom() - 52, "Flashcards");
  canvas.drawText(NotoSans24, kioku.x + 16, kioku.bottom() - 20, "in Phase 4");
}

}  // namespace tome
