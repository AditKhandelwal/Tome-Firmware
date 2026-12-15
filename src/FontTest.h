// FontTest: Phase 3 step 1, a measuring test (throwaway, device only).
//
// Draws a page of sample text from a .ttf/.otf on the SD card through Tome's
// real text path (FtGlyphSource -> GlyphCache -> Canvas::drawText), and logs
// how long it takes and how much memory it uses. Started over serial:
//   FONTTEST /tome/fonts/Literata.ttf 30 latin
//   FONTTEST /tome/fonts/NotoSerifJP.ttf 30 jp 500 35
// (size in px; latin / jp = which sample text; then optional weight 100-900
// and cut 1-99%). The page is drawn 3 times: once with an empty glyph cache,
// then twice from the cache. It stays on the screen until the next tap or
// button.
//
// Remove once Flyleaf draws real book pages.

#pragma once

#include "Canvas.h"
#include "SdFileSource.h"

namespace tome {

// Runs the test described by `line` (the whole FONTTEST command), drawing into
// `canvas` (cleared first). Returns false if it couldn't run (the reason is
// logged); then nothing was drawn.
bool runFontTest(const char* line, Canvas& canvas, SdFileSource& card);

}  // namespace tome
