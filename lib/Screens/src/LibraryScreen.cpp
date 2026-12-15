#include "LibraryScreen.h"

#include <cstdio>

#include "Widgets.h"
#include "art/FileBook.h"
#include "fonts/NotoSans24.h"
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

}  // namespace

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
  page_ = layout(shelfStatus_ == Bookshelf::Status::Ok ? shelf_.count() : 0).clampPage(page_);
}

Response LibraryScreen::onEvent(const InputEvent& event) {
  const int count = shelfStatus_ == Bookshelf::Status::Ok ? shelf_.count() : 0;
  const ListLayout l = layout(count);
  if (event.type == EventType::Swipe) {
    int next = page_;
    if (event.direction == SwipeDirection::Up) next = l.clampPage(page_ + 1);
    if (event.direction == SwipeDirection::Down) next = l.clampPage(page_ - 1);
    if (next == page_) return Response::nothing();
    page_ = next;
    return Response::redraw();
  }
  if (event.type != EventType::Tap || count == 0) return Response::nothing();
  const int index = l.itemAt(page_, event.x, event.y);
  if (index < 0) return Response::nothing();
  if (!shelf_.open(index)) {
    openFailed_ = true;  // say so, and re-read the list (the card may have changed)
    shelfStatus_ = shelf_.refresh();
    return Response::redraw();
  }
  openFailed_ = false;
  return Response::open(readerId_);
}

void LibraryScreen::draw(Canvas& canvas) {
  using namespace fonts;
  canvas.clear();
  drawStatusBar(canvas, status_, /*withTime=*/true, /*withLine=*/true);
  drawTitle(canvas, "Library", true);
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
