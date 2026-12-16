#include "LibraryScreen.h"

#include <cstdio>
#include <cstring>

#include "Widgets.h"
#include "art/FileBook.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSans22Bold.h"
#include "fonts/NotoSans24Bold.h"

namespace tome {

namespace {

// Same grid as the Files screen.
constexpr int kSubtitleBaseline = 136;
constexpr int kListTop = 152;
constexpr int kRowH = 72;
constexpr int kFooterTop = 736;
constexpr int kFooterBaseline = 776;
constexpr int kIconX = kMargin;
constexpr int kNameX = kMargin + 32 + 16;
constexpr int kRight = 480 - kMargin;

// The Featured page.
constexpr int kFeatureTop = 116;
constexpr int kBigW = kCoverWidth;   // 196 x 294: the cache's own size, drawn without shrinking
constexpr int kBigH = kCoverHeight;
constexpr int kDetailsX = kMargin + kBigW + 20;  // 240
constexpr int kDetailsW = kRight - kDetailsX;    // 216
constexpr int kDividerY = 428;
constexpr int kRecentLabelBaseline = 462;
constexpr int kRecentTop = 478;
constexpr int kSmallW = 132;
constexpr int kSmallH = 198;
constexpr int kSmallGap = 18;
constexpr int kHintBaseline = 776;

// The grid: 3 x 3 covers, 120 x 180, titles under them.
constexpr int kGridTop = 116;
constexpr int kGridW = 120;
constexpr int kGridH = 180;
constexpr int kGridGapX = (480 - 2 * kMargin - 3 * kGridW) / 2;  // 36
constexpr int kGridStepY = 224;                                  // cover, title, space
constexpr int kGridTitleGap = 28;                                // cover bottom -> title baseline
constexpr int kPageNumberRight = 410;                            // "1 / 2", left of the menu button

// The menu button (3 lines), top right. Does nothing yet (step 4).
void drawMenuButton(Canvas& canvas) {
  for (int i = 0; i < 3; ++i) canvas.fillRect(430, 74 + i * 10, 26, 4);
}

// A tight black tag in a cover's top-right corner: "34%", "NEW" or "Done".
void drawPercentTag(Canvas& canvas, int x, int y, int w, int percent) {
  char text[8];
  if (percent < 0) {
    snprintf(text, sizeof(text), "NEW");
  } else if (percent >= 100) {
    snprintf(text, sizeof(text), "Done");
  } else {
    snprintf(text, sizeof(text), "%d%%", percent);
  }
  const int tw = Canvas::textWidth(fonts::NotoSans22Bold, text);
  const int left = x + w - tw - 10;
  canvas.fillRect(left, y, tw + 10, 28, false);
  canvas.drawText(fonts::NotoSans22Bold, left + 5, y + 22, text);
  canvas.invertRect(left, y, tw + 10, 28);  // white text on black
}

}  // namespace

LibraryScreen::Area LibraryScreen::featuredArea() { return {0, kFeatureTop, 480, kDividerY - kFeatureTop}; }

LibraryScreen::Area LibraryScreen::recentArea(int slot) {
  return {kMargin + slot * (kSmallW + kSmallGap), kRecentTop, kSmallW, kSmallH + 36};
}

LibraryScreen::Area LibraryScreen::gridArea(int slot) {
  const int column = slot % kGridColumns;
  const int row = slot / kGridColumns;
  return {kMargin + column * (kGridW + kGridGapX), kGridTop + row * kGridStepY, kGridW, kGridH + 36};
}

bool LibraryScreen::hasFeatured() const {
  return shelfStatus_ == Bookshelf::Status::Ok && shelf_.count() > 0 && shelf_.percent(0) >= 0;
}

int LibraryScreen::recentBook(int slot) const {
  const int book = slot + (hasFeatured() ? 1 : 0);  // the books after the current one
  return shelfStatus_ == Bookshelf::Status::Ok && book < shelf_.count() ? book : -1;
}

Response LibraryScreen::openBook(int book) {
  if (!shelf_.open(book)) {
    openFailed_ = true;  // say so, and re-read the list (the card may have changed)
    shelfStatus_ = shelf_.refresh();
    return Response::redraw();
  }
  openFailed_ = false;
  return Response::open(readerId_);
}

bool LibraryScreen::handleBack() {
  if (view_ == View::Featured) return false;  // Featured: Back leaves the Library
  view_ = View::Featured;
  return true;
}

// One missing cover per call; the page is drawn again after the last one.
Response LibraryScreen::idle() {
  if (pendingCount_ == 0) return Response::nothing();
  const int book = pending_[--pendingCount_];
  markTried(book);
  if (shelf_.makeCover(book)) madeAny_ = true;
  if (pendingCount_ > 0 || !madeAny_) return Response::nothing();
  madeAny_ = false;
  return Response::redraw();
}

// The book's cover from the cache, else the placeholder (and its cover goes
// on the list to make, unless that was tried already).
void LibraryScreen::drawBookCover(Canvas& canvas, int book, int x, int y, int w, int h) {
  GrayImage cover;
  if (coverScratch_ != nullptr && shelf_.cover(book, cover)) {
    drawCover(canvas, cover, x, y, w, h, coverScratch_);
    return;
  }
  drawPlaceholderCover(canvas, w >= kBigW ? titleGlyphs_ : smallGlyphs_, x, y, w, h, shelf_.title(book),
                       book == 0 && hasFeatured() ? shelf_.currentAuthor() : "");
  if (!tried(book) && pendingCount_ < kMaxPending) pending_[pendingCount_++] = book;
}

void LibraryScreen::drawFeatured(Canvas& canvas) {
  using namespace fonts;
  pendingCount_ = 0;
  if (hasFeatured()) {
    drawBookCover(canvas, 0, kMargin, kFeatureTop, kBigW, kBigH);
    int y = kFeatureTop + 24;
    canvas.drawText(NotoSans22Bold, kDetailsX, y, "NOW READING");
    const int titleStep = titleGlyphs_ != nullptr ? titleGlyphs_->lineHeight() : 30;
    y += titleStep + 6;
    const int titleLines = drawWrappedTitle(canvas, titleGlyphs_, NotoSans24Bold, kDetailsX, y, titleStep,
                                            kDetailsW, 3, shelf_.title(0));
    y += (titleLines - 1) * titleStep;
    const int smallStep = smallGlyphs_ != nullptr ? smallGlyphs_->lineHeight() : 28;
    const char* author = shelf_.currentAuthor();
    if (author != nullptr && author[0] != '\0') {
      y += smallStep + 4;
      drawTitleText(canvas, smallGlyphs_, NotoSans24, kDetailsX, y, kDetailsW, author);
    }
    const char* chapter = shelf_.currentChapter();
    if (chapter != nullptr && chapter[0] != '\0' && y + smallStep + 12 < 340) {
      y += smallStep + 12;
      const int room = (340 - y) / smallStep + 1;  // lines that fit above the bar
      drawWrappedTitle(canvas, smallGlyphs_, NotoSans24, kDetailsX, y, smallStep, kDetailsW, room < 2 ? room : 2,
                       chapter);
    }
    drawProgressBar(canvas, kDetailsX, 372, kDetailsW, shelf_.percent(0));
    canvas.drawText(NotoSans22Bold, kDetailsX, 404, "Tap to continue");
  } else {
    canvas.drawText(NotoSans24Bold, kMargin, kFeatureTop + 60, "Nothing open yet");
    canvas.drawText(NotoSans24, kMargin, kFeatureTop + 100, "Tap a book below to start.");
  }
  canvas.fillRect(0, kDividerY, canvas.width(), 2);
  canvas.drawText(NotoSans24Bold, kMargin, kRecentLabelBaseline, hasFeatured() ? "Recent" : "Books");
  for (int slot = 0; slot < 3; ++slot) {
    const int book = recentBook(slot);
    if (book < 0) break;
    const Area a = recentArea(slot);
    drawBookCover(canvas, book, a.x, a.y, kSmallW, kSmallH);
    drawPercentTag(canvas, a.x, a.y, kSmallW, shelf_.percent(book));
    drawTitleText(canvas, smallGlyphs_, NotoSans24, a.x, a.y + kSmallH + 28, kSmallW, shelf_.title(book));
  }
  char hint[40];
  if (openFailed_) {
    snprintf(hint, sizeof(hint), "That book can't be opened");
  } else {
    snprintf(hint, sizeof(hint), "Swipe up: all books (%d)", shelf_.count());
  }
  drawTextCentered(canvas, NotoSans24, canvas.width() / 2, kHintBaseline, hint);
}

void LibraryScreen::drawGrid(Canvas& canvas) {
  using namespace fonts;
  pendingCount_ = 0;
  const int count = shelf_.count();
  char text[24];
  snprintf(text, sizeof(text), "%d / %d", page_ + 1, gridPageCount(count));
  drawTextRight(canvas, NotoSans24, kPageNumberRight, 96, text);
  if (openFailed_) drawTextCentered(canvas, NotoSans24, canvas.width() / 2, 794, "That book can't be opened");
  const int first = page_ * kGridPerPage;
  for (int slot = 0; slot < kGridPerPage && first + slot < count; ++slot) {
    const int book = first + slot;
    const Area a = gridArea(slot);
    drawBookCover(canvas, book, a.x, a.y, kGridW, kGridH);
    drawPercentTag(canvas, a.x, a.y, kGridW, shelf_.percent(book));
    drawTitleText(canvas, smallGlyphs_, NotoSans24, a.x, a.y + kGridH + kGridTitleGap, kGridW, shelf_.title(book));
  }
}

ListLayout LibraryScreen::layout(int count) {
  ListLayout l;
  l.x = 0;
  l.y = kListTop;
  l.width = 480;
  l.rowHeight = kRowH;
  l.rowsPerPage = ListLayout::rowsThatFit(kFooterTop - kListTop, kRowH);  // 8
  l.count = count;
  return l;
}

void LibraryScreen::onEnter() {
  shelfStatus_ = shelf_.refresh();
  openFailed_ = false;
  view_ = View::Featured;  // always opens on the Featured page
  pendingCount_ = 0;
  madeAny_ = false;
  memset(tried_, 0, sizeof(tried_));  // the order may have changed: try covers again
  page_ = layout(shelfStatus_ == Bookshelf::Status::Ok ? shelf_.count() : 0).clampPage(page_);
}

Response LibraryScreen::onEvent(const InputEvent& event) {
  const int count = shelfStatus_ == Bookshelf::Status::Ok ? shelf_.count() : 0;
  const ListLayout l = layout(count);
  if (view_ == View::Featured) {
    if (count == 0) return Response::nothing();
    if (event.type == EventType::Swipe && event.direction == SwipeDirection::Up) {
      view_ = listView_ ? View::List : View::Grid;
      page_ = 0;
      openFailed_ = false;
      return Response::redraw();
    }
    if (event.type != EventType::Tap) return Response::nothing();
    if (hasFeatured() && featuredArea().contains(event.x, event.y)) return openBook(0);
    for (int slot = 0; slot < 3; ++slot) {
      const int book = recentBook(slot);
      if (book >= 0 && recentArea(slot).contains(event.x, event.y)) return openBook(book);
    }
    return Response::nothing();
  }
  const int pages = view_ == View::Grid ? gridPageCount(count) : l.pageCount();
  if (event.type == EventType::Swipe) {
    if (event.direction == SwipeDirection::Down && page_ == 0) {  // above the first page: Featured
      view_ = View::Featured;
      openFailed_ = false;
      return Response::redraw();
    }
    int next = page_;
    if (event.direction == SwipeDirection::Up && page_ + 1 < pages) next = page_ + 1;
    if (event.direction == SwipeDirection::Down && page_ > 0) next = page_ - 1;
    if (next == page_) return Response::nothing();
    page_ = next;
    return Response::redraw();
  }
  if (event.type != EventType::Tap || count == 0) return Response::nothing();
  if (view_ == View::Grid) {
    for (int slot = 0; slot < kGridPerPage; ++slot) {
      const int book = page_ * kGridPerPage + slot;
      if (book < count && gridArea(slot).contains(event.x, event.y)) return openBook(book);
    }
    return Response::nothing();
  }
  const int index = l.itemAt(page_, event.x, event.y);
  if (index < 0) return Response::nothing();
  return openBook(index);
}

void LibraryScreen::draw(Canvas& canvas) {
  using namespace fonts;
  canvas.clear();
  drawStatusBar(canvas, status_, /*withTime=*/true, /*withLine=*/true);
  drawTitle(canvas, "Library", true);
  drawMenuButton(canvas);
  const bool listed = shelfStatus_ == Bookshelf::Status::Ok && shelf_.count() > 0;
  if (view_ == View::Featured && listed) {
    drawFeatured(canvas);
    return;
  }
  if (view_ == View::Grid && listed) {
    drawGrid(canvas);
    return;
  }
  canvas.drawText(NotoSans24, kMargin, kSubtitleBaseline,
                  openFailed_ ? "That book can't be opened" : "Recently opened first");
  canvas.fillRect(0, kListTop - 4, canvas.width(), 2);

  // No list: say why.
  const char* line1 = nullptr;
  const char* line2 = nullptr;
  switch (shelfStatus_) {
    case Bookshelf::Status::NoCard:
      line1 = "No SD card";
      line2 = "Put one in, then open Library again.";
      break;
    case Bookshelf::Status::CardError:
      line1 = "Card error";
      line2 = "Take the card out and put it back.";
      break;
    case Bookshelf::Status::NoFolder:
      line1 = "No books folder";
      line2 = "Make /tome/books on the card.";
      break;
    case Bookshelf::Status::Ok:
      if (shelf_.count() == 0) {
        line1 = "No books yet";
        line2 = "Put .txt books in /tome/books.";
      }
      break;
  }
  if (line1 != nullptr) {
    canvas.drawText(NotoSans24Bold, kMargin, kListTop + 60, line1);
    canvas.drawText(NotoSans24, kMargin, kListTop + 100, line2);
    return;
  }

  const ListLayout l = layout(shelf_.count());
  const int first = l.firstOnPage(page_);
  char text[32];
  for (int slot = 0; slot < l.rowsOnPage(page_); ++slot) {
    const int i = first + slot;
    const int top = l.rowTop(slot);
    canvas.drawBitmap(images::FileBook, kIconX, top + (kRowH - images::FileBook.height) / 2);
    const int percent = shelf_.percent(i);
    if (percent < 0) {
      snprintf(text, sizeof(text), "New");
    } else {
      snprintf(text, sizeof(text), "%d%%", percent);
    }
    const int w = drawTextRight(canvas, NotoSans24, kRight, top + 46, text);
    drawTitleText(canvas, titleGlyphs_, NotoSans24, kNameX, top + 46, kRight - w - 16 - kNameX, shelf_.title(i));
    canvas.fillRect(kMargin, top + kRowH - 1, canvas.width() - 2 * kMargin, 1);
  }

  canvas.fillRect(0, kFooterTop, canvas.width(), 2);
  if (page_ + 1 < l.pageCount()) canvas.drawText(NotoSans24, kMargin, kFooterBaseline, "Swipe up for more");
  snprintf(text, sizeof(text), "%d / %d", page_ + 1, l.pageCount());
  drawTextRight(canvas, NotoSans24Bold, kRight, kFooterBaseline, text);
}

}  // namespace tome
