// ReadingMenu: the panels that open over the page on a middle tap (like
// Kobo's reading menu). A panel drops from the top (time, battery, "<" back,
// the book's title and chapter) and one rises from the bottom (book progress,
// then a grid of options). The page text stays visible between them.
//
// It only draws and says what a tap meant; ReadingScreen owns it, opens and
// closes it, and gives it what to show.
//
// Plain C++ only.

#pragma once

#include "Canvas.h"
#include "GlyphCache.h"
#include "ReadingSettings.h"
#include "SystemStatus.h"
#include "TextSettings.h"

namespace tome {

class ReadingMenu {
 public:
  // What the menu shows; the strings must stay valid while it's drawn.
  struct Info {
    const char* title = "";
    const char* chapter = "";  // "" = no chapter line (.txt, or a page no contents entry names)
    int percent = 0;           // whole book, 0-100
    TextSettings text;         // for the Font / Layout panels
    ReadingSettings reading;   // for the Settings panel
    bool paragraphsApply = true;  // false for a .txt: the Paragraphs row is greyed out
    bool hasContents = true;      // false: the Contents option is greyed out
  };

  // Which bottom panel shows: the options, or (after the Layout option) one
  // of its two tabs in their place.
  // Settings (the 4th option) is its own, taller panel.
  enum class Panel { Main, Font, Layout, Settings };

  // What a tap on the open menu means.
  enum class Action {
    None,        // on a panel, but on nothing that does anything (yet)
    Close,       // on the page between the panels
    Back,        // "< Library"
    OpenContents,  // the Contents option
    OpenLayout,    // the Layout option: opens its Font tab
    OpenBookmarks,  // the Bookmarks option
    OpenSettings,   // the Settings option
    Done,        // "Done": back to the options
    ShowFont,    // the tabs
    ShowLayout,
    SizeDown,
    SizeUp,
    WeightDown,
    WeightUp,
    SpacingDown,
    SpacingUp,
    SetParagraphs,  // value: TextSettings::Paragraphs
    SetMargin,      // value: margin choice
    SetFooter,      // value: ReadingSettings::Footer
    RefreshDown,
    RefreshUp,
    SetNextButton,  // value: ReadingSettings::NextButton
    SetCorner,      // value: ReadingSettings::Corner
  };
  struct Tap {
    Action action = Action::None;
    int value = 0;
  };

  // Card fonts for the title (26 px) and chapter (22 px), so any language
  // shows; nullptr = the built-in fonts (English only).
  void setFonts(GlyphCache* title, GlyphCache* small) {
    titleGlyphs_ = title;
    smallGlyphs_ = small;
  }

  // Panel edges. The top panel is shorter without a chapter line.
  static int topPanelBottom(bool hasChapter) { return hasChapter ? 170 : 138; }
  static constexpr int kBottomPanelTop = 800 - 212;
  static constexpr int kTextPanelTop = 800 - 300;  // Font / Layout tabs
  static constexpr int kSettingsPanelTop = 800 - 384;  // 4 rows
  static int panelTop(Panel panel) { return panel == Panel::Settings ? kSettingsPanelTop : kTextPanelTop; }

  // The option buttons in one row under the progress bar, icon over label:
  // Contents, Text, Bookmarks, Settings (not working yet).
  static constexpr int kButtonCount = 4;
  struct Area {
    int x, y, w, h;
    bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  };
  static Area buttonArea(int i);
  static Area backArea();
  // The Font / Layout / Settings panels: "Done", the tabs (0 Font, 1 Layout),
  // the - / + of a row (Font: 0 Size, 1 Weight; Layout: 0 Spacing;
  // Settings: 1 Refresh), and choice i of `count` side by side in a row
  // (Layout: 1 Paragraphs, 2 Margins; Settings: 0 Footer, 2 Next page, 3 Corner).
  static Area doneArea(Panel panel = Panel::Font);
  static Area tabArea(int i);
  static Area minusArea(int row, Panel panel = Panel::Font);
  static Area plusArea(int row, Panel panel = Panel::Font);
  static Area choiceArea(int row, int i, int count, Panel panel = Panel::Font);

  void draw(Canvas& canvas, const SystemStatus& status, const Info& info, Panel panel) const;
  Tap tap(int x, int y, bool hasChapter, Panel panel, bool paragraphsApply = true) const;

 private:
  static void drawTabsPanel(Canvas& canvas, const Info& info, Panel panel);
  static void drawSettingsPanel(Canvas& canvas, const Info& info);

  GlyphCache* titleGlyphs_ = nullptr;
  GlyphCache* smallGlyphs_ = nullptr;
};

}  // namespace tome
