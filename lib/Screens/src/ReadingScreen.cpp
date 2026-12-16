#include "ReadingScreen.h"

#include "TextMarks.h"

#include <cstdio>

#include "BookState.h"  // copyTitle
#include "CalendarTime.h"
#include "ScreenIds.h"
#include "Widgets.h"
#include "fonts/NotoSans22Bold.h"
#include "fonts/NotoSans24.h"

namespace tome {

namespace {

constexpr int kScreenWidth = 480;
constexpr int kScreenHeight = 800;

}  // namespace

ReadingScreen::ReadingScreen(const SystemStatus& status)
    : status_(status), pager_(kScreenWidth - 2 * kMarginX, kScreenHeight - kTextTop - kBottomMargin) {}

// With the footer off the text runs on into its room.
int ReadingScreen::textHeight() const {
  return kScreenHeight - kTextTop - (reading().footerShown() ? kFooterHeight : kBottomMargin);
}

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
  anchored_ = false;
}

void ReadingScreen::onEnter() {
  if (!laidOut_) openPager();
}

void ReadingScreen::openPager() {
  if (book_ == nullptr || glyphs_ == nullptr) return;
  // The Layout tab: margins, line spacing, and (EPUBs) indent or gap.
  const TextSettings text = text_ != nullptr ? *text_ : TextSettings{};
  const int spacing = text.spacingPercent();
  const bool gap = indentParagraphs_ && text.paragraphGap();
  int indent = 0;
  if (indentParagraphs_ && text.paragraphIndent()) {
    const GlyphCache::Entry* m = glyphs_->find('M');
    indent = m != nullptr ? m->metrics.advance * 6 / 5 : 0;  // ~1 em
  }
  const int lineHeight = glyphs_->lineHeight();
  pager_.setSize(kScreenWidth - 2 * marginX(), textHeight());
  pager_.setSpacing(spacing, gap ? lineHeight * spacing / 200 : 0);  // a gap of half a line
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
  const bool wasAnchored = anchored_;
  anchored_ = false;  // a page turn: the place is the page shown again
  if (!(forward ? pager_.next() : pager_.previous())) {
    if (pager_.failed()) {
      readFailed_ = true;
      return Response::redraw();  // shows "Can't read this book"
    }
    if (chapters_ != nullptr) {
      const Response r = changeChapter(forward);
      if (r.kind == Response::Kind::Nothing) anchored_ = wasAnchored;  // the book's start / end: didn't move
      return r;
    }
    anchored_ = wasAnchored;  // the start or end of the book: didn't move
    return Response::nothing();
  }
  const int every = reading().refreshEvery();  // 0: only at chapters
  if (every > 0 && ++turnsSinceFull_ >= every) {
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

int ReadingScreen::currentContentsEntry() const {
  if (!hasContents()) return -1;
  // An entry counts once its id is on the page shown or before it.
  const uint32_t pageEnd = laidOut_ ? pager_.page().next : position() + 1;
  int best = -1;
  int bestChapter = -1;
  for (int i = 0; i < chapters_->contentsCount(); ++i) {
    const ContentsEntry e = chapters_->contentsEntry(i);
    if (e.chapter < 0 || e.chapter > chapter_) continue;
    if (e.chapter == chapter_) {
      // In this chapter: only if its id is on this page or earlier.
      const int32_t offset = chapters_->anchorOffset(e.fragment);
      if (offset < 0 || static_cast<uint32_t>(offset) >= pageEnd) continue;
    }
    if (e.chapter >= bestChapter) {  // later in the book (entries are in reading order)
      best = i;
      bestChapter = e.chapter;
    }
  }
  return best;
}

bool ReadingScreen::goToContents(int i) {
  if (!hasContents() || i < 0 || i >= chapters_->contentsCount()) return false;
  const ContentsEntry e = chapters_->contentsEntry(i);
  if (e.chapter < 0 || e.chapter >= chapters_->chapterCount()) return false;
  ByteReader* text = chapters_->loadChapter(e.chapter);
  if (text == nullptr) {
    readFailed_ = true;
    return false;
  }
  const int32_t offset = chapters_->anchorOffset(e.fragment);
  return jumpTo(e.chapter, offset > 0 ? static_cast<uint32_t>(offset) : 0);
}

// Shows `position` in `chapter` (a .txt: chapter 0) when the screen shows
// again. A place past the end opens at the start.
bool ReadingScreen::jumpTo(int chapter, uint32_t position) {
  if (book_ == nullptr) return false;
  if (chapters_ != nullptr) {
    if (chapter < 0 || chapter >= chapters_->chapterCount()) return false;
    ByteReader* text = chapters_->loadChapter(chapter);
    if (text == nullptr) {
      readFailed_ = true;
      return false;
    }
    book_ = text;
    chapter_ = chapter;
  } else if (chapter != 0) {
    return false;
  }
  startAt_ = position < book_->size() ? position : 0;
  anchored_ = false;  // a jump is like a page turn: the page shown is the place
  laidOut_ = false;   // laid out when the reading screen shows again
  readFailed_ = false;
  turnsSinceFull_ = 0;
  menuOpen_ = false;
  return true;
}

bool ReadingScreen::pageMarked() const {
  if (marks_ == nullptr || !laidOut_ || readFailed_) return false;
  const Page& p = pager_.page();
  return marks_->anyIn(chapter_, p.start, p.next > p.start ? p.next : p.start + 1);
}

bool ReadingScreen::toggleMark() {
  if (marks_ == nullptr || !laidOut_ || readFailed_ || book_ == nullptr) return false;
  const Page& p = pager_.page();
  if (pageMarked()) {
    marks_->removeIn(chapter_, p.start, p.next > p.start ? p.next : p.start + 1);
  } else {
    Bookmark m;
    m.chapter = static_cast<uint16_t>(chapter_);
    m.position = p.start;
    m.created = status_.timeValid ? static_cast<uint32_t>(toEpochSeconds(status_.now)) : 0;
    m.percent = static_cast<uint8_t>(bookPercent());
    copyTitle(chapters_ != nullptr ? chapters_->chapterName(chapter_) : "", m.chapterName, sizeof(m.chapterName));
    // The page's first words: line breaks and marks become spaces, runs of
    // spaces one; cut on a character (copyTitle).
    const TextSpan& text = pager_.text();
    char words[Bookmark::kTextMax * 2 + 1];
    size_t n = 0;
    for (uint32_t at = p.start; at < p.next && at < text.base + text.length && n + 1 < sizeof(words); ++at) {
      const uint8_t c = text.bytes[at - text.base];
      const bool space = c < 0x20 || c == ' ';
      if (space) {
        if (n > 0 && words[n - 1] != ' ') words[n++] = ' ';
      } else {
        words[n++] = static_cast<char>(c);
      }
    }
    while (n > 0 && words[n - 1] == ' ') --n;
    words[n] = '\0';
    copyTitle(words, m.snippet, sizeof(m.snippet));
    if (!marks_->add(m)) return false;  // full (100)
  }
  if (saver_ != nullptr) saver_->saveBookmarks();
  return true;
}

void ReadingScreen::removeBookmark(int i) {
  if (marks_ == nullptr || i < 0 || i >= marks_->count()) return;
  marks_->removeAt(i);
  if (saver_ != nullptr) saver_->saveBookmarks();
}

bool ReadingScreen::goToBookmark(int i) {
  if (marks_ == nullptr || i < 0 || i >= marks_->count()) return false;
  const Bookmark& m = marks_->at(i);
  return jumpTo(m.chapter, m.position);
}

bool ReadingScreen::handleBack() {
  if (!menuOpen_) return false;
  if (panel_ != ReadingMenu::Panel::Main) {
    panel_ = ReadingMenu::Panel::Main;  // Back from Text: the options again
  } else {
    menuOpen_ = false;  // Back closes the menu, and the page shows again
  }
  return true;
}

// A Text panel - / +: change the setting, reopen the font, and lay out again
// from the first byte of the page shown (so the same words start the page).
Response ReadingScreen::changeText(const ReadingMenu::Tap& tap) {
  if (text_ == nullptr) return Response::nothing();
  TextSettings next = *text_;
  switch (tap.action) {
    case ReadingMenu::Action::SizeDown: if (next.sizeChoice > 0) --next.sizeChoice; break;
    case ReadingMenu::Action::SizeUp:
      if (next.sizeChoice + 1 < TextSettings::kSizeChoices) ++next.sizeChoice;
      break;
    case ReadingMenu::Action::WeightDown: if (next.weightChoice > 0) --next.weightChoice; break;
    case ReadingMenu::Action::WeightUp:
      if (next.weightChoice + 1 < TextSettings::kWeightChoices) ++next.weightChoice;
      break;
    case ReadingMenu::Action::SpacingDown: if (next.spacingChoice > 0) --next.spacingChoice; break;
    case ReadingMenu::Action::SpacingUp:
      if (next.spacingChoice + 1 < TextSettings::kSpacingChoices) ++next.spacingChoice;
      break;
    case ReadingMenu::Action::SetParagraphs: next.paragraphChoice = static_cast<uint8_t>(tap.value); break;
    case ReadingMenu::Action::SetMargin: next.marginChoice = static_cast<uint8_t>(tap.value); break;
    default: break;
  }
  if (next == *text_) return Response::nothing();  // the end of a list, or already chosen
  const bool newFont = next.fontDiffers(*text_);
  *text_ = next;
  GlyphCache* glyphs = glyphs_;
  if (newFont) {  // size / weight: the font must be opened again
    glyphs = loader_ != nullptr ? loader_->loadTextFont(next) : nullptr;
  } else if (loader_ != nullptr) {
    loader_->textChanged(next);  // only the layout: no new font, but save the choice
  }
  if (glyphs != nullptr) relayout(glyphs);
  return Response::redraw();
}

// Lays the page out again (new font, margins, footer...) from the anchor.
void ReadingScreen::relayout(GlyphCache* glyphs) {
  if (!anchored_ && laidOut_) {  // the first change since a page turn: fix the anchor
    anchor_ = pager_.position();
    anchored_ = true;
  }
  setGlyphs(glyphs);  // lays out again from position(): the anchor
  openPager();
}

// A Settings panel choice: change it, save it; the footer changes the text's room.
Response ReadingScreen::changeReading(const ReadingMenu::Tap& tap) {
  if (reading_ == nullptr) return Response::nothing();
  ReadingSettings next = *reading_;
  switch (tap.action) {
    case ReadingMenu::Action::SetFooter: next.footerChoice = static_cast<uint8_t>(tap.value); break;
    case ReadingMenu::Action::RefreshDown: if (next.refreshChoice > 0) --next.refreshChoice; break;
    case ReadingMenu::Action::RefreshUp:
      if (next.refreshChoice + 1 < ReadingSettings::kRefreshChoices) ++next.refreshChoice;
      break;
    case ReadingMenu::Action::SetNextButton: next.nextButtonChoice = static_cast<uint8_t>(tap.value); break;
    case ReadingMenu::Action::SetCorner: next.cornerChoice = static_cast<uint8_t>(tap.value); break;
    default: break;
  }
  if (next == *reading_) return Response::nothing();
  const bool roomChanged = next.footerShown() != reading_->footerShown();
  *reading_ = next;
  if (loader_ != nullptr) loader_->readingChanged();
  if (roomChanged && glyphs_ != nullptr && book_ != nullptr) relayout(glyphs_);
  return Response::redraw();
}

ReadingMenu::Info ReadingScreen::menuInfo() const {
  ReadingMenu::Info info;
  info.title = title_;
  info.chapter = chapters_ != nullptr ? chapters_->chapterName(chapter_) : "";
  info.percent = bookPercent();
  if (text_ != nullptr) info.text = *text_;
  info.paragraphsApply = indentParagraphs_;  // EPUBs; a .txt keeps its own
  info.hasContents = hasContents();
  info.reading = reading();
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
      const ReadingMenu::Tap tap = menu_.tap(event.x, event.y, info.chapter[0] != '\0', panel_, info.paragraphsApply);
      switch (tap.action) {
        case ReadingMenu::Action::Close:
          menuOpen_ = false;
          return Response::redraw();
        case ReadingMenu::Action::Back:
          menuOpen_ = false;  // closed when the book is opened again
          return Response::replace(screens::kLibrary);  // always the Library, however the book was opened
        case ReadingMenu::Action::OpenContents:
          if (!hasContents()) return Response::nothing();  // greyed out
          menuOpen_ = false;  // the page shows again after the list
          return Response::open(contentsId_);
        case ReadingMenu::Action::OpenBookmarks:
          if (marks_ == nullptr) return Response::nothing();
          menuOpen_ = false;
          return Response::open(bookmarksId_);
        case ReadingMenu::Action::OpenSettings:
          panel_ = ReadingMenu::Panel::Settings;
          return Response::redraw();
        case ReadingMenu::Action::SetFooter:
        case ReadingMenu::Action::RefreshDown:
        case ReadingMenu::Action::RefreshUp:
        case ReadingMenu::Action::SetNextButton:
        case ReadingMenu::Action::SetCorner:
          return changeReading(tap);
        case ReadingMenu::Action::OpenLayout:
        case ReadingMenu::Action::ShowFont:
          panel_ = ReadingMenu::Panel::Font;
          return Response::redraw();
        case ReadingMenu::Action::ShowLayout:
          panel_ = ReadingMenu::Panel::Layout;
          return Response::redraw();
        case ReadingMenu::Action::Done:
          panel_ = ReadingMenu::Panel::Main;
          return Response::redraw();
        case ReadingMenu::Action::None:
          return Response::nothing();
        default:  // size, weight, spacing, paragraphs, margins
          return changeText(tap);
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
      if (event.button == Button::Right || event.button == Button::Left) {
        return turn((event.button == Button::Right) != reading().nextIsLeft());  // Settings > Next page
      }
      return Response::nothing();
    case EventType::Tap:
      if (marks_ != nullptr && reading().cornerMarks() && event.x >= kScreenWidth - kMarkCorner && event.y < kMarkCorner) {
        return toggleMark() ? Response::redraw() : Response::nothing();  // the ribbon corner
      }
      switch (zoneAt(event.x, kScreenWidth)) {
        case Zone::Next: return turn(true);
        case Zone::Previous: return turn(false);
        case Zone::Middle:
          if (book_ == nullptr || readFailed_) return Response::back();  // nothing to read: leave
          menuOpen_ = true;
          panel_ = ReadingMenu::Panel::Main;  // always opens on the options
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
  canvas.drawText(*glyphs_, marginX() + line.indent, baseline, buffer);
}

void ReadingScreen::drawFooter(Canvas& canvas) {
  using fonts::NotoSans22Bold;
  const ReadingSettings r = reading();
  if (!r.footerShown()) return;
  const int baseline = canvas.height() - 18;
  char text[24];
  if (status_.timeValid) {
    char time[8];
    formatTime12(status_.now, time, sizeof(time));
    snprintf(text, sizeof(text), "%s %s", time, amPm(status_.now));
  } else {
    snprintf(text, sizeof(text), "--:--");
  }
  if (r.footerTime()) canvas.drawText(NotoSans22Bold, kMarginX, baseline, text);

  snprintf(text, sizeof(text), "%d%%", bookPercent());
  drawTextRight(canvas, NotoSans22Bold, canvas.width() - kMarginX, baseline, text);
}

// A ribbon in the top margin, right: 22 x 24 px with a notch at the bottom.
void ReadingScreen::drawRibbon(Canvas& canvas) {
  constexpr int kW = 22, kH = 24, kNotch = 8;
  const int x = canvas.width() - kMarginX - kW - 8;
  canvas.fillRect(x, 0, kW, kH - kNotch);
  for (int row = 0; row < kNotch; ++row) {  // two tails: a V cut up from the bottom
    const int cut = (row + 1) * (kW / 2) / kNotch;  // half the V's width on this row
    const int y = kH - kNotch + row;
    canvas.fillRect(x, y, kW / 2 - cut, 1);
    canvas.fillRect(x + kW / 2 + cut, y, kW / 2 - cut, 1);
  }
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
  for (int i = 0; i < page.lineCount; ++i) {
    // Each line's top comes from the layout (line spacing, paragraph gaps).
    drawLine(canvas, page.lines[i], kTextTop + page.lines[i].y + glyphs_->ascender());
  }
  drawFooter(canvas);
  if (pageMarked()) drawRibbon(canvas);
  if (menuOpen_) menu_.draw(canvas, status_, menuInfo(), panel_);  // over the page
}

}  // namespace tome
