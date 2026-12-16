#include "ReadingMenu.h"

#include "Widgets.h"
#include "art/MenuBookmarks.h"
#include "art/MenuContents.h"
#include "art/MenuText.h"
#include "art/QsSettings.h"
#include "Bitmap.h"
#include "fonts/NotoSans22Bold.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSans30Bold.h"

namespace tome {

namespace {

constexpr int kWidth = 480;
constexpr int kHeight = 800;
constexpr int kMenuTitleBaseline = 90;    // "<" + title, under the status bar
constexpr int kChapterBaseline = 124;
constexpr int kLabelBaseline = ReadingMenu::kBottomPanelTop + 40;  // "Book progress"
constexpr int kBarBaseline = kLabelBaseline + 38;
constexpr int kButtonTop = kBarBaseline + 16;
constexpr int kButtonHeight = 96;
struct Option {
  const Bitmap* icon;
  const char* label;
};
const Option kOptions[ReadingMenu::kButtonCount] = {
    {&images::MenuContents, "Contents"},
    {&images::MenuText, "Text"},
    {&images::MenuBookmarks, "Bookmarks"},
    {&images::QsSettings, "Settings"},
};

}  // namespace

ReadingMenu::Area ReadingMenu::buttonArea(int i) {
  // Quarters of the full width (like Home's shortcut row): no borders, so
  // the longest label ("Bookmarks") has the whole 120 px.
  const int w = kWidth / kButtonCount;
  return {i * w, kButtonTop, w, kButtonHeight};
}

// The arrow and the title beside it, from the status bar down: bigger than
// the arrow so a finger (~20 px accuracy) can't miss it.
ReadingMenu::Area ReadingMenu::backArea() { return {0, kStatusBarHeight, 200, 64}; }

void ReadingMenu::draw(Canvas& canvas, const SystemStatus& status, const Info& info) const {
  const bool hasChapter = info.chapter != nullptr && info.chapter[0] != '\0';

  // Top panel: white over the page, a 2 px line under it.
  const int topBottom = topPanelBottom(hasChapter);
  canvas.fillRect(0, 0, kWidth, topBottom, false);
  canvas.fillRect(0, topBottom - 2, kWidth, 2);
  drawStatusBar(canvas, status, /*withTime=*/true, /*withLine=*/false);
  drawBackArrow(canvas, kMargin, kMenuTitleBaseline);
  const int textX = kMargin + kBackArrowWidth;
  drawTitleText(canvas, titleGlyphs_, fonts::NotoSans30Bold, textX, kMenuTitleBaseline, kWidth - kMargin - textX,
                info.title);
  if (hasChapter) {
    drawTitleText(canvas, smallGlyphs_, fonts::NotoSans24, kMargin, kChapterBaseline, kWidth - 2 * kMargin,
                  info.chapter);
  }

  // Bottom panel: a 2 px line over it, progress, then the options.
  canvas.fillRect(0, kBottomPanelTop, kWidth, kHeight - kBottomPanelTop, false);
  canvas.fillRect(0, kBottomPanelTop, kWidth, 2);
  canvas.drawText(fonts::NotoSans22Bold, kMargin, kLabelBaseline, "Book progress");
  drawProgressBar(canvas, kMargin, kBarBaseline, kWidth - 2 * kMargin, info.percent);
  for (int i = 0; i < kButtonCount; ++i) {
    const Area a = buttonArea(i);
    const Bitmap& icon = *kOptions[i].icon;
    canvas.drawBitmap(icon, a.x + (a.w - icon.width) / 2, a.y + 14);
    drawTextCentered(canvas, fonts::NotoSans22Bold, a.x + a.w / 2, a.y + 78, kOptions[i].label);
  }
}

ReadingMenu::Action ReadingMenu::tap(int x, int y, bool hasChapter) const {
  if (y < topPanelBottom(hasChapter)) return backArea().contains(x, y) ? Action::Back : Action::None;
  if (y >= kBottomPanelTop) return Action::None;  // options come in later pieces
  return Action::Close;
}

}  // namespace tome
