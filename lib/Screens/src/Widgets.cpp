#include "Widgets.h"

#include <cstdio>
#include <cstring>

#include "Utf8.h"

#include "fonts/NotoSans22Bold.h"
#include "fonts/NotoSerif32.h"

namespace tome {

int drawTextCentered(Canvas& canvas, const Font& font, int centerX, int baselineY, const char* text) {
  const int width = Canvas::textWidth(font, text);
  canvas.drawText(font, centerX - width / 2, baselineY, text);
  return width;
}

void drawBackArrow(Canvas& canvas, int x, int baselineY) {
  // A "<" of two 4 px thick strokes, 26 px tall, as high as the title's
  // capitals; drawn in code because the fonts have no arrow.
  constexpr int kHalf = 13;
  const int tipY = baselineY - kHalf;
  for (int i = 0; i <= kHalf; ++i) {
    const int sx = x + 2 + i * 12 / kHalf;  // 12 px from the tip to the open end
    canvas.fillRect(sx, tipY - i - 1, 4, 3);  // upper stroke
    canvas.fillRect(sx, tipY + i - 1, 4, 3);  // lower stroke
  }
}

void drawTitle(Canvas& canvas, const char* title, bool withBack) {
  int x = kMargin;
  if (withBack) {
    drawBackArrow(canvas, x, kTitleBaseline);
    x += kBackArrowWidth;
  }
  canvas.drawText(fonts::NotoSerif32, x, kTitleBaseline, title);
}

void drawProgressBar(Canvas& canvas, int x, int baselineY, int width, int percent) {
  constexpr int kHeight = 14;
  constexpr int kGap = 10;  // between the bar and its percent
  if (percent < 0) return;
  if (percent > 100) percent = 100;
  char text[8];
  snprintf(text, sizeof(text), "%d%%", percent);
  const int barW = width - Canvas::textWidth(fonts::NotoSans22Bold, "100%") - kGap;
  const int barY = baselineY - kHeight;
  canvas.drawRect(x, barY, barW, kHeight, 2);
  canvas.fillRect(x + 2, barY + 2, (barW - 4) * percent / 100, kHeight - 4);
  canvas.drawText(fonts::NotoSans22Bold, x + barW + kGap, baselineY, text);
}

int drawTextRight(Canvas& canvas, const Font& font, int rightX, int baselineY, const char* text) {
  const int width = Canvas::textWidth(font, text);
  canvas.drawText(font, rightX - width, baselineY, text);
  return width;
}

namespace {

// Lightning bolt, 7 x 10 pixels: '#' = flip this pixel.
constexpr int kBoltW = 7, kBoltH = 10;
const char* const kBolt[kBoltH] = {
    "....###",
    "...###.",
    "..###..",
    ".###...",
    "#######",
    "...###.",
    "..###..",
    ".###...",
    ".##....",
    "#......",
};

}  // namespace

void drawBatteryIcon(Canvas& canvas, int x, int y, int percent, bool charging) {
  constexpr int kBodyW = 30, kBodyH = kBatteryIconHeight, kBorder = 2;
  canvas.drawRect(x, y, kBodyW, kBodyH, kBorder);
  canvas.fillRect(x + kBodyW, y + 5, kBatteryIconWidth - kBodyW, kBodyH - 10);  // the tip
  if (percent > 100) percent = 100;
  // Inside the border with a 1 px white gap: 24 px of fill for 100%.
  constexpr int kInset = kBorder + 1;
  constexpr int kInnerW = kBodyW - 2 * kInset;
  if (percent > 0) {
    const int fill = (kInnerW * percent + 50) / 100;  // + 50: round to nearest, no floats
    canvas.fillRect(x + kInset, y + kInset, fill, kBodyH - 2 * kInset);
  }
  if (!charging) return;
  const int boltX = x + (kBodyW - kBoltW) / 2;
  const int boltY = y + (kBodyH - kBoltH) / 2;
  for (int row = 0; row < kBoltH; ++row) {
    for (int col = 0; col < kBoltW; ++col) {
      if (kBolt[row][col] != '#') continue;
      const int px = boltX + col, py = boltY + row;
      canvas.setPixel(px, py, !canvas.isBlack(px, py));  // flip
    }
  }
}

void drawStatusBar(Canvas& canvas, const SystemStatus& status, bool withTime, bool withLine) {
  using fonts::NotoSans22Bold;
  constexpr int kBaseline = 31;  // puts 22 px text in the middle of the 44 px bar
  const int right = canvas.width() - kMargin;

  char text[24];
  if (status.batteryPercent >= 0) {
    snprintf(text, sizeof(text), "%d%%", status.batteryPercent);
  } else {
    snprintf(text, sizeof(text), "--%%");
  }
  const int textW = drawTextRight(canvas, NotoSans22Bold, right, kBaseline, text);
  const int iconX = right - textW - 8 - kBatteryIconWidth;
  drawBatteryIcon(canvas, iconX, (kStatusBarHeight - kBatteryIconHeight) / 2, status.batteryPercent,
                  status.charging);

  if (withTime) {
    if (status.timeValid) {
      char time[8];
      formatTime12(status.now, time, sizeof(time));
      snprintf(text, sizeof(text), "%s %s", time, amPm(status.now));
    } else {
      snprintf(text, sizeof(text), "--:--");  // clock not set / lost power
    }
    canvas.drawText(NotoSans22Bold, kMargin, kBaseline, text);
  }

  if (withLine) canvas.fillRect(0, kStatusBarHeight - 2, canvas.width(), 2);
}

void fitText(const Font& font, const char* text, int maxWidth, char* out, unsigned size) {
  if (size == 0) return;
  // 1. ASCII only: one '?' per UTF-8 character. A lead byte (11xxxxxx) starts
  //    a character; continuation bytes (10xxxxxx) are dropped.
  unsigned n = 0;
  for (const unsigned char* p = reinterpret_cast<const unsigned char*>(text); *p && n + 1 < size; ++p) {
    if (*p < 0x80) {
      out[n++] = static_cast<char>(*p);
    } else if ((*p & 0xC0) != 0x80) {
      out[n++] = '?';
    }
  }
  out[n] = '\0';
  if (Canvas::textWidth(font, out) <= maxWidth) return;
  // 2. Too wide: drop characters from the end until it fits with "...".
  const int dotsW = Canvas::textWidth(font, "...");
  while (n > 0) {
    out[--n] = '\0';
    if (Canvas::textWidth(font, out) + dotsW <= maxWidth) break;
  }
  while (n > 0 && out[n - 1] == ' ') out[--n] = '\0';  // no "name ..." with a gap
  if (n + 3 < size) {
    out[n++] = '.';
    out[n++] = '.';
    out[n++] = '.';
    out[n] = '\0';
  }
}

int drawTitleText(Canvas& canvas, GlyphCache* glyphs, const Font& fallback, int x, int baselineY, int maxWidth,
                  const char* utf8) {
  char out[256];
  if (glyphs == nullptr) {
    fitText(fallback, utf8, maxWidth, out, sizeof(out));
    return canvas.drawText(fallback, x, baselineY, out) - x;
  }
  if (Canvas::textWidth(*glyphs, utf8) <= maxWidth) return canvas.drawText(*glyphs, x, baselineY, utf8) - x;
  // Too wide: keep whole characters while they and the "..." fit.
  const int dots = Canvas::textWidth(*glyphs, "...");
  int width = 0;
  size_t keep = 0;
  const char* p = utf8;
  while (true) {
    const char* before = p;
    const uint32_t cp = nextCodepoint(p);
    if (cp == 0) break;
    char one[5] = {};
    memcpy(one, before, static_cast<size_t>(p - before));
    const int w = Canvas::textWidth(*glyphs, one);
    if (width + w + dots > maxWidth) break;
    width += w;
    keep = static_cast<size_t>(p - utf8);
  }
  if (keep > sizeof(out) - 4) keep = sizeof(out) - 4;
  memcpy(out, utf8, keep);
  strcpy(out + keep, "...");
  return canvas.drawText(*glyphs, x, baselineY, out) - x;
}

}  // namespace tome
