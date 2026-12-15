#include "ReadingScreen.h"

#include <cstdio>

#include "Widgets.h"
#include "fonts/NotoSans22Bold.h"
#include "fonts/NotoSans24.h"

namespace tome {

namespace {

constexpr int kScreenWidth = 480;
constexpr int kScreenHeight = 800;

}  // namespace

ReadingScreen::ReadingScreen(const SystemStatus& status)
    : status_(status), layout_(kScreenWidth - 2 * kMarginX, kScreenHeight - kTextTop - kFooterHeight) {}

void ReadingScreen::setGlyphs(GlyphCache* glyphs) {
  glyphs_ = glyphs;
  laidOut_ = false;  // lay out again (in the new font) from the same position
}

void ReadingScreen::openBook(ByteReader* book, const char* title, uint32_t position) {
  book_ = book;
  title_ = title;
  page_ = Page{};
  page_.start = page_.next = position;
  laidOut_ = false;
  turnsSinceFull_ = 0;
}

void ReadingScreen::onEnter() {
  if (!laidOut_) layoutAt(page_.start);
}

void ReadingScreen::layoutAt(uint32_t position) {
  if (book_ == nullptr || glyphs_ == nullptr) return;
  Page next;
  readFailed_ = !layout_.layout(*glyphs_, *book_, position, book_->size(), next);
  if (!readFailed_) page_ = next;
  laidOut_ = true;
}

ReadingScreen::Zone ReadingScreen::zoneAt(int x, int screenWidth) {
  // Thirds: the side zones are big enough to hit without looking.
  if (x < screenWidth / 3) return Zone::Previous;
  if (x >= screenWidth - screenWidth / 3) return Zone::Next;
  return Zone::Middle;
}

Response ReadingScreen::nextPage() {
  if (book_ == nullptr || glyphs_ == nullptr || page_.next >= book_->size()) return Response::nothing();
  layoutAt(page_.next);
  if (++turnsSinceFull_ >= kFullRefreshEvery) {
    turnsSinceFull_ = 0;
    return Response::clean();
  }
  return Response::redraw();
}

Response ReadingScreen::onEvent(const InputEvent& event) {
  switch (event.type) {
    case EventType::ButtonPress:
      if (event.button == Button::Right) return nextPage();
      return Response::nothing();  // Left = previous page: step 3
    case EventType::Tap:
      switch (zoneAt(event.x, kScreenWidth)) {
        case Zone::Next: return nextPage();
        case Zone::Middle: return Response::back();  // the reader menu will open here
        case Zone::Previous: return Response::nothing();  // step 3
      }
      return Response::nothing();
    case EventType::Swipe:
      if (event.direction == SwipeDirection::Left) return nextPage();
      return Response::nothing();
    default:
      return Response::nothing();
  }
}

void ReadingScreen::drawLine(Canvas& canvas, const LineSpan& line, int baseline) {
  char text[1024];
  size_t length = line.end - line.start;
  if (length >= sizeof(text)) length = sizeof(text) - 1;
  length = book_->read(line.start, reinterpret_cast<uint8_t*>(text), length);
  for (size_t i = 0; i < length; ++i) {
    if (text[i] == '\t' || text[i] == '\0') text[i] = ' ';  // as the layout measured them
  }
  text[length] = '\0';
  canvas.drawText(*glyphs_, kMarginX, baseline, text);
}

void ReadingScreen::drawFooter(Canvas& canvas) {
  using fonts::NotoSans22Bold;
  const int baseline = canvas.height() - 18;
  char text[24];
  if (status_.timeValid) {
    char time[8];
    formatTime12(status_.now, time, sizeof(time));
    snprintf(text, sizeof(text), "%s %s", time, amPm(status_.now));
  } else {
    snprintf(text, sizeof(text), "--:--");
  }
  canvas.drawText(NotoSans22Bold, kMarginX, baseline, text);

  const uint32_t size = book_->size();
  const int percent = (size == 0 || page_.next >= size) ? 100 : static_cast<int>(uint64_t{page_.start} * 100 / size);
  snprintf(text, sizeof(text), "%d%%", percent);
  drawTextRight(canvas, NotoSans22Bold, canvas.width() - kMarginX, baseline, text);
}

void ReadingScreen::draw(Canvas& canvas) {
  canvas.clear();
  if (book_ == nullptr || glyphs_ == nullptr || readFailed_) {
    const char* why = book_ == nullptr    ? "No book open"
                      : glyphs_ == nullptr ? "Put a .ttf font in /tome/fonts"
                                           : "Can't read this book";
    canvas.drawText(fonts::NotoSans24, kMarginX, 120, why);
    return;
  }
  int baseline = kTextTop + glyphs_->ascender();
  for (int i = 0; i < page_.lineCount; ++i) {
    drawLine(canvas, page_.lines[i], baseline);
    baseline += glyphs_->lineHeight();
  }
  drawFooter(canvas);
}

}  // namespace tome
