// Widgets: drawing pieces shared by several screens.
//
// Plain C++ only: draws into a Canvas, so it builds and tests on the computer.

#pragma once

#include "Canvas.h"
#include "Font.h"
#include "GlyphCache.h"
#include "SystemStatus.h"

namespace tome {

// Height of the status bar at the top of every screen, in pixels.
constexpr int kStatusBarHeight = 44;

// Side margin used by every screen (the mockups' 24 px).
constexpr int kMargin = 24;

// The status bar: time on the left ("9:30 PM"; Home leaves it out because
// its big clock already shows it), battery on the right. `withLine` draws
// the 2 px line under it that other screens have and Home doesn't.
void drawStatusBar(Canvas& canvas, const SystemStatus& status, bool withTime, bool withLine);

// A screen's title (NotoSerif32) in the place every screen uses: baseline
// kTitleBaseline, under the status bar. `withBack` draws the "<" back arrow
// in front of it (its tap area is kBackButton* in Screen.h; the Navigator
// handles the tap) and moves the title right to make room.
constexpr int kTitleBaseline = kStatusBarHeight + 56;
void drawTitle(Canvas& canvas, const char* title, bool withBack);

// The "<" back arrow alone, its left at x, as tall as a title's capitals on
// `baselineY`. 34 px wide with its gap (drawTitle uses it).
constexpr int kBackArrowWidth = 34;
void drawBackArrow(Canvas& canvas, int x, int baselineY);

// A progress bar `width` wide with its percent after it ("37%"), the text on
// baselineY. Nothing if percent is -1 (unknown: no bar rather than a wrong one).
void drawProgressBar(Canvas& canvas, int x, int baselineY, int width, int percent);

// Text with its middle at centerX / its right end at rightX. Returns the
// width drawn.
int drawTextCentered(Canvas& canvas, const Font& font, int centerX, int baselineY, const char* text);
int drawTextRight(Canvas& canvas, const Font& font, int rightX, int baselineY, const char* text);

// Copy `text` into `out` so that it fits in maxWidth pixels in `font`:
// each non-ASCII character (a UTF-8 sequence; the fonts are ASCII only for
// now) becomes one '?', and if it's still too wide it is cut and ends in
// "...". `out` always ends in '\0'.
void fitText(const Font& font, const char* text, int maxWidth, char* out, unsigned size);

// Text in any language (UTF-8), e.g. a book title: drawn in `glyphs` (a card
// font) cut to maxWidth with "..." if needed. If `glyphs` is nullptr (no card
// font), falls back to `fallback` and fitText (non-ASCII shows as '?').
// Returns the width drawn.
// Like drawTitleText over up to `maxLines` lines `lineStep` px apart,
// breaking at spaces; the last line is cut with "..." if the text runs on.
// centred: each line centred on x (else starting at x). Returns lines drawn.
int drawWrappedTitle(Canvas& canvas, GlyphCache* glyphs, const Font& fallback, int x, int baselineY, int lineStep,
                     int maxWidth, int maxLines, const char* utf8, bool centred = false);

// Tome's cover for a book without one (.txt, or a picture it can't read): a
// framed title page with the title (serif card font if any), a short rule
// and the author at the bottom (if there's room).
void drawPlaceholderCover(Canvas& canvas, GlyphCache* glyphs, int x, int y, int w, int h, const char* title,
                          const char* author);

int drawTitleText(Canvas& canvas, GlyphCache* glyphs, const Font& fallback, int x, int baselineY, int maxWidth,
                  const char* utf8);

// Battery icon size: a 30 x 18 body plus a 3 px tip on the right.
constexpr int kBatteryIconWidth = 33;
constexpr int kBatteryIconHeight = 18;

// A battery outline with its top-left at (x, y), filled to `percent` (nothing
// filled if percent is -1, i.e. unknown). `charging` adds a lightning bolt in
// the middle, drawn by flipping pixels: black over the empty part, white over
// the filled part, so it shows at any charge level.
void drawBatteryIcon(Canvas& canvas, int x, int y, int percent, bool charging = false);

}  // namespace tome
