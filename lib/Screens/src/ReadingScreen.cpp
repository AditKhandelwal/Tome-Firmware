#include "ReadingScreen.h"

#include "TextMarks.h"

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
    : status_(status), pager_(kScreenWidth - 2 * kMarginX, kScreenHeight - kTextTop - kFooterHeight) {}

void ReadingScreen::setGlyphs(GlyphCache* glyphs) {
  startAt_ = position();  // lay out again (in the new font) from the same place
  glyphs_ = glyphs;
  laidOut_ = false;
}

bool ReadingScreen::openChapters(ChapterSource* chapters, const char* title, int chapter, uint32_t position) {
  ByteReader* text = chapters != nullptr ? chapters->loadChapter(chapter) : nullptr;
  openBook(text, title, position);
  chapters_ = chapters;
  chapter_ = chapter;
  return text != nullptr;
}

void ReadingScreen::openBook(ByteReader* book, const char* title, uint32_t position) {
  chapters_ = nullptr;
  chapter_ = 0;
  book_ = book;
  title_ = title;
  startAt_ = position;
  laidOut_ = false;
  turnsSinceFull_ = 0;
  menuOpen_ = false;
}

void ReadingScreen::onEnter() {
  if (!laidOut_) openPager();
}

void ReadingScreen::openPager() {
  if (book_ == nullptr || glyphs_ == nullptr) return;
  int indent = 0;
  if (indentParagraphs_) {
    const GlyphCache::Entry* m = glyphs_->find('M');
    indent = m != nullptr ? m->metrics.advance * 6 / 5 : 0;  // ~1 em
  }
  pager_.setParagraphIndent(indent);
  readFailed_ = !pager_.open(*glyphs_, *book_, startAt_);
  laidOut_ = true;
}

ReadingScreen::Zone ReadingScreen::zoneAt(int x, int screenWidth) {
  // Thirds: the side zones are big enough to hit without looking.
  if (x < screenWidth / 3) return Zone::Previous;
  if (x >= screenWidth - screenWidth / 3) return Zone::Next;
  return Zone::Middle;
}

Response ReadingScreen::turn(bool forward) {
  if (!laidOut_ || readFailed_) return Response::nothing();
  if (!(forward ? pager_.next() : pager_.previous())) {
    if (pager_.failed()) {
      readFailed_ = true;
      return Response::redraw();  // shows "Can't read this book"
    }
    if (chapters_ != nullptr) return changeChapter(forward);
    return Response::nothing();  // the start or end of the book
  }
  if (++turnsSinceFull_ >= kFullRefreshEvery) {
    turnsSinceFull_ = 0;
    return Response::clean();
  }
  return Response::redraw();
}

// Off the end (or start) of a chapter: on to the next one's first page (or
// the previous one's last page). A new chapter gets a clean full refresh.
Response ReadingScreen::changeChapter(bool forward) {
  bool loadedOther = false;
  for (int c = chapter_ + (forward ? 1 : -1); c >= 0 && c < chapters_->chapterCount(); c += forward ? 1 : -1) {
    ByteReader* text = chapters_->loadChapter(c);
    loadedOther = true;
    if (text == nullptr) {
      readFailed_ = true;
      return Response::redraw();
    }
    if (text->size() == 0) continue;  // nothing to read here
    book_ = text;
    chapter_ = c;
    readFailed_ = !pager_.open(*glyphs_, *text, forward ? 0 : text->size() - 1);
    turnsSinceFull_ = 0;
    return Response::clean();
  }
  // Ran out: stay where we are (the chapter in memory must be ours again).
  if (!loadedOther) return Response::nothing();
  ByteReader* back = chapters_->loadChapter(chapter_);
  if (back == nullptr) {
    readFailed_ = true;
    return Response::redraw();
  }
  book_ = back;
  return Response::nothing();
}

bool ReadingScreen::handleBack() {
  if (!menuOpen_) return false;
  menuOpen_ = false;  // Back closes the menu, and the page shows again
  return true;
}

ReadingMenu::Info ReadingScreen::menuInfo() const {
  ReadingMenu::Info info;
  info.title = title_;
  info.chapter = chapters_ != nullptr ? chapters_->chapterName(chapter_) : "";
  info.percent = bookPercent();
  return info;
}

// The menu is open: taps go to it; the side buttons only close it (never a
// surprise page turn). Left never gets here: it's a Back gesture on menus.
Response ReadingScreen::menuEvent(const InputEvent& event) {
  switch (event.type) {
    case EventType::ButtonPress:
      if (event.button == Button::Right) {
        menuOpen_ = false;
        return Response::redraw();
      }
      return Response::nothing();
    case EventType::Tap: {
      const ReadingMenu::Info info = menuInfo();
      switch (menu_.tap(event.x, event.y, info.chapter[0] != '\0')) {
        case ReadingMenu::Action::Close:
          menuOpen_ = false;
          return Response::redraw();
        case ReadingMenu::Action::Back:
          menuOpen_ = false;  // closed when the book is opened again
          return Response::back();
        case ReadingMenu::Action::None:
          return Response::nothing();
      }
      return Response::nothing();
    }
    default:
      return Response::nothing();
  }
}

Response ReadingScreen::onEvent(const InputEvent& event) {
  if (menuOpen_) return menuEvent(event);
  switch (event.type) {
    case EventType::ButtonPress:
      if (event.button == Button::Right) return turn(true);
      if (event.button == Button::Left) return turn(false);
      return Response::nothing();
    case EventType::Tap:
      switch (zoneAt(event.x, kScreenWidth)) {
        case Zone::Next: return turn(true);
        case Zone::Previous: return turn(false);
        case Zone::Middle:
          if (book_ == nullptr || readFailed_) return Response::back();  // nothing to read: leave
          menuOpen_ = true;
          return Response::redraw();
      }
      return Response::nothing();
    case EventType::Swipe:
      if (event.direction == SwipeDirection::Left) return turn(true);
      if (event.direction == SwipeDirection::Right) return turn(false);
      return Response::nothing();
    default:
      return Response::nothing();
  }
}

void ReadingScreen::drawLine(Canvas& canvas, const LineSpan& line, int baseline) {
  // The line's bytes are in the section in memory: copy them out so they
  // end in a 0, as drawText needs.
  const TextSpan& text = pager_.text();
  char buffer[1024];
  size_t length = line.end - line.start;
  if (length >= sizeof(buffer)) length = sizeof(buffer) - 1;
  const uint8_t* from = text.bytes + (line.start - text.base);
  if (length == 1 && from[0] == static_cast<uint8_t>(mark::kSceneBreak)) {  // <hr> in an EPUB
    const char* stars = "*   *   *";
    canvas.drawText(*glyphs_, (canvas.width() - Canvas::textWidth(*glyphs_, stars)) / 2, baseline, stars);
    return;
  }
  for (size_t i = 0; i < length; ++i) {
    const char c = static_cast<char>(from[i]);
    buffer[i] = c == '\t' ? ' ' : c;  // as the layout measured it
  }
  buffer[length] = '\0';
  canvas.drawText(*glyphs_, kMarginX + line.indent, baseline, buffer);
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

  snprintf(text, sizeof(text), "%d%%", bookPercent());
  drawTextRight(canvas, NotoSans22Bold, canvas.width() - kMarginX, baseline, text);
}

int ReadingScreen::bookPercent() const {
  if (book_ == nullptr) return 0;
  const uint32_t size = book_->size();
  const Page& page = pager_.page();
  const bool lastPage = page.next >= size;
  if (chapters_ != nullptr) return tome::bookPercent(*chapters_, chapter_, page.start, size, lastPage);
  return (size == 0 || lastPage) ? 100 : static_cast<int>(uint64_t{page.start} * 100 / size);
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
  const Page& page = pager_.page();
  int baseline = kTextTop + glyphs_->ascender();
  for (int i = 0; i < page.lineCount; ++i) {
    drawLine(canvas, page.lines[i], baseline);
    baseline += glyphs_->lineHeight();
  }
  drawFooter(canvas);
  if (menuOpen_) menu_.draw(canvas, status_, menuInfo());  // over the page
}

}  // namespace tome
