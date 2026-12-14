#include "PlaceholderScreen.h"

#include "Widgets.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSerif32.h"

namespace tome {

void PlaceholderScreen::draw(Canvas& canvas) {
  canvas.clear();
  drawStatusBar(canvas, status_, /*withTime=*/true, /*withLine=*/true);
  canvas.drawText(fonts::NotoSerif32, kMargin, kStatusBarHeight + 56, title_);
  canvas.drawText(fonts::NotoSans24, kMargin, kStatusBarHeight + 104, note_);
}

}  // namespace tome
