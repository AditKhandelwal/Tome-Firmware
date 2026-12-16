#include "ReadingMenu.h"

#include <cstdio>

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
constexpr int kLibraryBaseline = 82;    // "< Library", under the status bar
constexpr int kMenuTitleBaseline = 122;  // the book's title
constexpr int kChapterBaseline = 154;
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
    {&images::MenuText, "Layout"},
    {&images::MenuBookmarks, "Bookmarks"},
    {&images::QsSettings, "Settings"},
};

// The Font / Layout panels: tabs + "Done" on top, then one row per setting:
// its name, then [-] value [+] or its choices side by side.
constexpr int kTabTop = ReadingMenu::kTextPanelTop + 12;
constexpr int kTabW = 124;
constexpr int kTabH = 48;
constexpr int kRowTop = ReadingMenu::kTextPanelTop + 72;
constexpr int kSettingsRowTop = ReadingMenu::kSettingsPanelTop + 72;
int rowTopOf(ReadingMenu::Panel panel) { return panel == ReadingMenu::Panel::Settings ? kSettingsRowTop : kRowTop; }
constexpr int kRowHeight = 76;
constexpr int kStepW = 64;  // the - / + buttons
constexpr int kStepH = 56;
constexpr int kControlLeft = 170;  // where a row's buttons start (after its name)

void drawStep(Canvas& canvas, const ReadingMenu::Area& a, bool plus, bool enabled) {
  if (enabled) {
    canvas.drawRect(a.x, a.y, a.w, a.h, 2);
  } else {
    canvas.drawDashedRect(a.x, a.y, a.w, a.h, 2);  // at the end of the list
  }
  const int cx = a.x + a.w / 2, cy = a.y + a.h / 2;
  canvas.fillRect(cx - 12, cy - 2, 24, 4);
  if (plus) canvas.fillRect(cx - 2, cy - 12, 4, 24);
}

// A button with a word in it; the chosen one is white on black. Disabled
// (greyed out): dashed, and the choice not shown.
void drawChoice(Canvas& canvas, const ReadingMenu::Area& a, const char* label, bool chosen, bool enabled = true) {
  if (enabled) {
    canvas.drawRect(a.x, a.y, a.w, a.h, 2);
  } else {
    canvas.drawDashedRect(a.x, a.y, a.w, a.h, 2);
  }
  drawTextCentered(canvas, fonts::NotoSans22Bold, a.x + a.w / 2, a.y + a.h / 2 + 8, label);
  if (chosen && enabled) canvas.invertRect(a.x, a.y, a.w, a.h);
}

}  // namespace

ReadingMenu::Area ReadingMenu::doneArea(Panel panel) { return {kWidth - 130, panelTop(panel) + 2, 130, 66}; }
ReadingMenu::Area ReadingMenu::tabArea(int i) { return {kMargin + i * (kTabW + 8), kTabTop, kTabW, kTabH}; }
ReadingMenu::Area ReadingMenu::minusArea(int row, Panel panel) {
  return {kControlLeft, rowTopOf(panel) + row * kRowHeight + (kRowHeight - kStepH) / 2, kStepW, kStepH};
}
ReadingMenu::Area ReadingMenu::choiceArea(int row, int i, int count, Panel panel) {
  // Rows with a short name and long words start sooner: Margins, Footer.
  const bool wide = panel == Panel::Settings ? row == 0 : row == 2;
  const int left = wide ? 124 : kControlLeft;
  const int gap = 8;
  const int w = (kWidth - kMargin - left - (count - 1) * gap) / count;
  return {left + i * (w + gap), rowTopOf(panel) + row * kRowHeight + (kRowHeight - kStepH) / 2, w, kStepH};
}
ReadingMenu::Area ReadingMenu::plusArea(int row, Panel panel) {
  return {kWidth - kMargin - kStepW, rowTopOf(panel) + row * kRowHeight + (kRowHeight - kStepH) / 2, kStepW, kStepH};
}

ReadingMenu::Area ReadingMenu::buttonArea(int i) {
  // Quarters of the full width (like Home's shortcut row): no borders, so
  // the longest label ("Bookmarks") has the whole 120 px.
  const int w = kWidth / kButtonCount;
  return {i * w, kButtonTop, w, kButtonHeight};
}

// "< Library", from the status bar down to the title: bigger than the
// words so a finger (~20 px accuracy) can't miss it.
ReadingMenu::Area ReadingMenu::backArea() { return {0, kStatusBarHeight, 200, 54}; }

void ReadingMenu::draw(Canvas& canvas, const SystemStatus& status, const Info& info, Panel panel) const {
  const bool hasChapter = info.chapter != nullptr && info.chapter[0] != '\0';

  // Top panel: white over the page, a 2 px line under it.
  const int topBottom = topPanelBottom(hasChapter);
  canvas.fillRect(0, 0, kWidth, topBottom, false);
  canvas.fillRect(0, topBottom - 2, kWidth, 2);
  drawStatusBar(canvas, status, /*withTime=*/true, /*withLine=*/false);
  // "<" always goes to the Library (however the book was opened), so it says so.
  drawBackArrow(canvas, kMargin, kLibraryBaseline);
  canvas.drawText(fonts::NotoSans24, kMargin + kBackArrowWidth, kLibraryBaseline, "Library");
  drawTitleText(canvas, titleGlyphs_, fonts::NotoSans30Bold, kMargin, kMenuTitleBaseline, kWidth - 2 * kMargin,
                info.title);
  if (hasChapter) {
    drawTitleText(canvas, smallGlyphs_, fonts::NotoSans24, kMargin, kChapterBaseline, kWidth - 2 * kMargin,
                  info.chapter);
  }

  if (panel == Panel::Settings) {
    drawSettingsPanel(canvas, info);
    return;
  }
  if (panel != Panel::Main) {
    drawTabsPanel(canvas, info, panel);
    return;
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
    // Greyed out (dashed, Tome's "not here"): Contents for a book without one (.txt).
    if (i == 0 && !info.hasContents) canvas.drawDashedRect(a.x + 1, a.y + 2, a.w - 2, a.h - 6, 2);
  }
}

// Settings: a heading + "Done", then Footer, Refresh, Next page, Corner.
void ReadingMenu::drawSettingsPanel(Canvas& canvas, const Info& info) {
  const ReadingSettings& r = info.reading;
  constexpr Panel kPanel = Panel::Settings;
  canvas.fillRect(0, kSettingsPanelTop, kWidth, kHeight - kSettingsPanelTop, false);
  canvas.fillRect(0, kSettingsPanelTop, kWidth, 2);
  canvas.drawText(fonts::NotoSans22Bold, kMargin, kTabTop - kTextPanelTop + kSettingsPanelTop + 34, "Reading settings");
  drawTextRight(canvas, fonts::NotoSans24, kWidth - kMargin, kTabTop - kTextPanelTop + kSettingsPanelTop + 34, "Done");

  auto name = [&canvas](int row, const char* text) {
    canvas.drawText(fonts::NotoSans24, kMargin, choiceArea(row, 0, 1, kPanel).y + kStepH / 2 + 9, text);
  };
  name(0, "Footer");
  for (int i = 0; i < ReadingSettings::kFooterChoices; ++i) {
    drawChoice(canvas, choiceArea(0, i, ReadingSettings::kFooterChoices, kPanel), ReadingSettings::footerName(i),
               r.footerChoice == i);
  }
  // Full refresh: - every N pages +
  const Area minus = minusArea(1, kPanel), plus = plusArea(1, kPanel);
  const int baseline = minus.y + minus.h / 2 + 9;
  name(1, "Refresh");
  drawStep(canvas, minus, false, r.refreshChoice > 0);
  drawStep(canvas, plus, true, r.refreshChoice + 1 < ReadingSettings::kRefreshChoices);
  drawTextCentered(canvas, fonts::NotoSans24, (minus.x + minus.w + plus.x) / 2, baseline,
                   ReadingSettings::refreshName(r.refreshChoice));
  name(2, "Next page");
  for (int i = 0; i < ReadingSettings::kNextButtonChoices; ++i) {
    drawChoice(canvas, choiceArea(2, i, ReadingSettings::kNextButtonChoices, kPanel),
               ReadingSettings::nextButtonName(i), r.nextButtonChoice == i);
  }
  name(3, "Corner");
  for (int i = 0; i < ReadingSettings::kCornerChoices; ++i) {
    drawChoice(canvas, choiceArea(3, i, ReadingSettings::kCornerChoices, kPanel), ReadingSettings::cornerName(i),
               r.cornerChoice == i);
  }
}

void ReadingMenu::drawTabsPanel(Canvas& canvas, const Info& info, Panel panel) {
  const TextSettings& text = info.text;
  canvas.fillRect(0, kTextPanelTop, kWidth, kHeight - kTextPanelTop, false);
  canvas.fillRect(0, kTextPanelTop, kWidth, 2);
  const char* tabs[2] = {"Font", "Layout"};
  for (int i = 0; i < 2; ++i) drawChoice(canvas, tabArea(i), tabs[i], (i == 0) == (panel == Panel::Font));
  drawTextRight(canvas, fonts::NotoSans24, kWidth - kMargin, kTabTop + 34, "Done");

  // One [-] value [+] row.
  auto stepper = [&canvas](int row, const char* name, const char* value, bool canDown, bool canUp) {
    const Area minus = minusArea(row), plus = plusArea(row);
    const int baseline = minus.y + minus.h / 2 + 9;
    canvas.drawText(fonts::NotoSans24, kMargin, baseline, name);
    drawStep(canvas, minus, false, canDown);
    drawStep(canvas, plus, true, canUp);
    drawTextCentered(canvas, fonts::NotoSans24, (minus.x + minus.w + plus.x) / 2, baseline, value);
  };
  char value[16];
  if (panel == Panel::Font) {
    snprintf(value, sizeof(value), "%d px", text.sizePx());
    stepper(0, "Size", value, text.sizeChoice > 0, text.sizeChoice + 1 < TextSettings::kSizeChoices);
    stepper(1, "Weight", text.weightName(), text.weightChoice > 0,
            text.weightChoice + 1 < TextSettings::kWeightChoices);
    return;
  }
  snprintf(value, sizeof(value), "%d%%", text.spacingPercent());
  stepper(0, "Spacing", value, text.spacingChoice > 0, text.spacingChoice + 1 < TextSettings::kSpacingChoices);
  const int nameBaseline1 = choiceArea(1, 0, 1).y + kStepH / 2 + 9;
  canvas.drawText(fonts::NotoSans24, kMargin, nameBaseline1, "Paragraphs");
  for (int i = 0; i < TextSettings::kParagraphChoices; ++i) {
    drawChoice(canvas, choiceArea(1, i, TextSettings::kParagraphChoices), TextSettings::paragraphName(i),
               text.paragraphChoice == i, info.paragraphsApply);
  }
  const int nameBaseline2 = choiceArea(2, 0, 1).y + kStepH / 2 + 9;
  canvas.drawText(fonts::NotoSans24, kMargin, nameBaseline2, "Margins");
  for (int i = 0; i < TextSettings::kMarginChoices; ++i) {
    drawChoice(canvas, choiceArea(2, i, TextSettings::kMarginChoices), TextSettings::marginName(i),
               text.marginChoice == i);
  }
}

ReadingMenu::Tap ReadingMenu::tap(int x, int y, bool hasChapter, Panel panel, bool paragraphsApply) const {
  if (y < topPanelBottom(hasChapter)) return {backArea().contains(x, y) ? Action::Back : Action::None};
  if (panel == Panel::Main) {
    if (y < kBottomPanelTop) return {Action::Close};
    if (buttonArea(0).contains(x, y)) return {Action::OpenContents};
    if (buttonArea(1).contains(x, y)) return {Action::OpenLayout};
    if (buttonArea(2).contains(x, y)) return {Action::OpenBookmarks};
    if (buttonArea(3).contains(x, y)) return {Action::OpenSettings};
    return {};
  }
  if (panel == Panel::Settings) {
    constexpr Panel kPanel = Panel::Settings;
    if (y < kSettingsPanelTop) return {Action::Close};
    if (doneArea(kPanel).contains(x, y)) return {Action::Done};
    for (int i = 0; i < ReadingSettings::kFooterChoices; ++i) {
      if (choiceArea(0, i, ReadingSettings::kFooterChoices, kPanel).contains(x, y)) return {Action::SetFooter, i};
    }
    if (minusArea(1, kPanel).contains(x, y)) return {Action::RefreshDown};
    if (plusArea(1, kPanel).contains(x, y)) return {Action::RefreshUp};
    for (int i = 0; i < ReadingSettings::kNextButtonChoices; ++i) {
      if (choiceArea(2, i, ReadingSettings::kNextButtonChoices, kPanel).contains(x, y)) {
        return {Action::SetNextButton, i};
      }
    }
    for (int i = 0; i < ReadingSettings::kCornerChoices; ++i) {
      if (choiceArea(3, i, ReadingSettings::kCornerChoices, kPanel).contains(x, y)) return {Action::SetCorner, i};
    }
    return {};
  }
  if (y < kTextPanelTop) return {Action::Close};
  if (doneArea().contains(x, y)) return {Action::Done};
  if (tabArea(0).contains(x, y)) return {Action::ShowFont};
  if (tabArea(1).contains(x, y)) return {Action::ShowLayout};
  if (panel == Panel::Font) {
    if (minusArea(0).contains(x, y)) return {Action::SizeDown};
    if (plusArea(0).contains(x, y)) return {Action::SizeUp};
    if (minusArea(1).contains(x, y)) return {Action::WeightDown};
    if (plusArea(1).contains(x, y)) return {Action::WeightUp};
    return {};
  }
  if (minusArea(0).contains(x, y)) return {Action::SpacingDown};
  if (plusArea(0).contains(x, y)) return {Action::SpacingUp};
  for (int i = 0; paragraphsApply && i < TextSettings::kParagraphChoices; ++i) {
    if (choiceArea(1, i, TextSettings::kParagraphChoices).contains(x, y)) return {Action::SetParagraphs, i};
  }
  for (int i = 0; i < TextSettings::kMarginChoices; ++i) {
    if (choiceArea(2, i, TextSettings::kMarginChoices).contains(x, y)) return {Action::SetMargin, i};
  }
  return {};
}

}  // namespace tome
