// FontTest: Phase 3 step 1, a measuring test (throwaway, device only).
//
// Draws a page of sample text from a .ttf/.otf on the SD card with FreeType
// (FreeInk's FtFont, reading the font in pieces through initStream), and logs
// how long it takes and how much memory it uses. Started over serial:
//   FONTTEST /tome/fonts/Literata.ttf 30 mono latin
//   FONTTEST /tome/fonts/NotoSerifJP.ttf 30 aa jp
// (size in px; mono = FreeType's 1-bit drawing, aa = grey edges cut at 50%, both =
// top half mono and bottom half aa, to compare;
// latin / jp = which sample text). The page stays on the screen until the
// next tap or button.
//
// Decides between drawing book text with FreeType on the reader (fonts
// dropped into /tome/fonts) and our own pre-converted format. Remove once the
// real Flyleaf font code exists.

#pragma once

#include "Canvas.h"
#include "SdFileSource.h"

namespace tome {

// Runs the test described by `line` (the whole FONTTEST command), drawing into
// `canvas` (cleared first). Returns false if it couldn't run (the reason is
// logged); then nothing was drawn.
bool runFontTest(const char* line, Canvas& canvas, SdFileSource& card);

}  // namespace tome
