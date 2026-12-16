#include "BookmarksScreen.h"

#include <cstdio>

#include "Widgets.h"
#include "fonts/NotoSans22Bold.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSans24Bold.h"

namespace tome {

namespace {

constexpr int kButtonTop = 118;
constexpr int kButtonH = 52;
constexpr int kListTop = 190;
constexpr int kRowH = 88;  // two lines: chapter + %, then the snippet
constexpr int kFooterTop = 736;
constexpr int kFooterBaseline = 776;
constexpr int kRight = 480 - kMargin;

// An "X" (ASCII-only fonts): two 3 px strokes in a size x size square.
void drawCross(Canvas& canvas, int x, int y, int size) {
  for (int i = 0; i < size; ++i) {
    canvas.fillRect(x + i - 1, y + i, 3, 1);
    canvas.fillRect(x + size - 1 - i - 1, y + i, 3, 1);
  }
}

}  // namespace

ListLayout BookmarksScreen::layout(int count) {
  ListLayout l;
  l.x = 0;
  l.y = kListTop;
  l.width = 480;
  l.rowHeight = kRowH;
  l.rowsPerPage = ListLayout::rowsThatFit(kFooterTop - kListTop, kRowH);  // 6
  l.count = count;
  return l;
}

BookmarksScreen::Area BookmarksScreen::buttonArea() { return {kMargin, kButtonTop, 480 - 2 * kMargin, kButtonH}; }

int BookmarksScreen::count() const {
  const Bookmarks* marks = reader_.bookmarks();
  return marks != nullptr ? marks->count() : 0;
}

bool BookmarksScreen::onReadersPage(int i) const {
  const Bookmark& m = reader_.bookmarks()->at(i);
  const Page& p = reader_.page();
  return m.chapter == reader_.chapter() && m.position >= p.start && m.position < (p.next > p.start ? p.next : p.start + 1);
}

void BookmarksScreen::onEnter() {
  // The page with the last mark at or before your place (marks are in book order).
  int last = -1;
  for (int i = 0; i < count(); ++i) {
    const Bookmark& m = reader_.bookmarks()->at(i);
    const bool before = m.chapter < reader_.chapter() ||
                        (m.chapter == reader_.chapter() && m.position < reader_.page().next);
    if (before) last = i;
  }
  page_ = last >= 0 ? layout(count()).pageOf(last) : 0;
}

Response BookmarksScreen::onEvent(const InputEvent& event) {
  const ListLayout l = layout(count());
  if (event.type == EventType::Swipe) {
    int next = page_;
    if (event.direction == SwipeDirection::Up) next = l.clampPage(page_ + 1);
    if (event.direction == SwipeDirection::Down) next = l.clampPage(page_ - 1);
    if (next == page_) return Response::nothing();
    page_ = next;
    return Response::redraw();
  }
  if (event.type != EventType::Tap) return Response::nothing();
  if (buttonArea().contains(event.x, event.y)) {
    if (!reader_.toggleMark()) return Response::nothing();  // no page open, or 100 marks
    page_ = layout(count()).clampPage(page_);
    return Response::redraw();
  }
  const int index = l.itemAt(page_, event.x, event.y);
  if (index < 0) return Response::nothing();
  if (event.x >= 480 - kDeleteW) {
    reader_.removeBookmark(index);
    page_ = layout(count()).clampPage(page_);  // the last one on a page went
    return Response::redraw();
  }
  if (!reader_.goToBookmark(index)) return Response::nothing();
  return Response::back();  // to the page, now at the mark
}

void BookmarksScreen::draw(Canvas& canvas) {
  using namespace fonts;
  canvas.clear();
  drawStatusBar(canvas, status_, /*withTime=*/true, /*withLine=*/true);
  drawTitle(canvas, "Bookmarks", true);

  const Area b = buttonArea();
  canvas.drawRect(b.x, b.y, b.w, b.h, 2);
  drawTextCentered(canvas, NotoSans24Bold, b.x + b.w / 2, b.y + b.h / 2 + 9,
                   reader_.pageMarked() ? "Remove this page" : "Add this page");
  canvas.fillRect(0, kListTop - 4, canvas.width(), 2);

  const int n = count();
  if (n == 0) {
    canvas.drawText(NotoSans24, kMargin, kListTop + 50, "No bookmarks yet.");
    canvas.drawText(NotoSans24, kMargin, kListTop + 90, "Tap a page's top-right corner,");
    canvas.drawText(NotoSans24, kMargin, kListTop + 124, "or Add this page above.");
    return;
  }

  const ListLayout l = layout(n);
  const int first = l.firstOnPage(page_);
  const int textRight = kRight - kDeleteW + kMargin;  // the X sits at the far right
  for (int slot = 0; slot < l.rowsOnPage(page_); ++slot) {
    const int i = first + slot;
    const int top = l.rowTop(slot);
    const Bookmark& m = reader_.bookmarks()->at(i);
    char pct[8];
    snprintf(pct, sizeof(pct), "%d%%", m.percent);
    const int pctW = Canvas::textWidth(NotoSans22Bold, pct);
    drawTextRight(canvas, NotoSans22Bold, textRight, top + 34, pct);
    const char* name = m.chapterName[0] != '\0' ? m.chapterName : "Bookmark";
    drawTitleText(canvas, glyphs_, NotoSans24, kMargin, top + 34, textRight - kMargin - pctW - 12, name);
    drawTitleText(canvas, glyphs_, NotoSans24, kMargin, top + 70, textRight - kMargin, m.snippet);
    drawCross(canvas, 480 - kMargin - 22, top + (kRowH - 22) / 2, 22);
    if (onReadersPage(i)) canvas.fillRect(kMargin - 14, top + 12, 6, kRowH - 24);  // the page you're on
    canvas.fillRect(kMargin, top + kRowH - 1, canvas.width() - 2 * kMargin, 1);
  }

  canvas.fillRect(0, kFooterTop, canvas.width(), 2);
  if (page_ + 1 < l.pageCount()) canvas.drawText(NotoSans24, kMargin, kFooterBaseline, "Swipe up for more");
  char text[32];
  snprintf(text, sizeof(text), "%d / %d", page_ + 1, l.pageCount());
  drawTextRight(canvas, NotoSans24Bold, kRight, kFooterBaseline, text);
}

}  // namespace tome
