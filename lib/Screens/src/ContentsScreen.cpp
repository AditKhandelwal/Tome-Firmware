#include "ContentsScreen.h"

#include <cstdio>

#include "Widgets.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSans24Bold.h"

namespace tome {

namespace {

// The Library's grid, with shorter rows (an entry is one line).
constexpr int kSubtitleBaseline = 136;
constexpr int kListTop = 152;
constexpr int kRowH = 58;
constexpr int kFooterTop = 736;
constexpr int kFooterBaseline = 776;
constexpr int kRight = 480 - kMargin;
constexpr int kDepthIndent = 28;  // per level of nesting
constexpr int kMaxDepth = 3;      // deeper entries line up with level 3

}  // namespace

ListLayout ContentsScreen::layout(int count) {
  ListLayout l;
  l.x = 0;
  l.y = kListTop;
  l.width = 480;
  l.rowHeight = kRowH;
  l.rowsPerPage = ListLayout::rowsThatFit(kFooterTop - kListTop, kRowH);  // 10
  l.count = count;
  return l;
}

void ContentsScreen::onEnter() {
  const ChapterSource* book = reader_.chapters();
  const int count = book != nullptr ? book->contentsCount() : 0;
  current_ = reader_.currentContentsEntry();
  const ListLayout l = layout(count);
  page_ = current_ >= 0 ? l.pageOf(current_) : 0;  // where you are
}

Response ContentsScreen::onEvent(const InputEvent& event) {
  const ChapterSource* book = reader_.chapters();
  const int count = book != nullptr ? book->contentsCount() : 0;
  const ListLayout l = layout(count);
  if (event.type == EventType::Swipe) {
    int next = page_;
    if (event.direction == SwipeDirection::Up) next = l.clampPage(page_ + 1);
    if (event.direction == SwipeDirection::Down) next = l.clampPage(page_ - 1);
    if (next == page_) return Response::nothing();
    page_ = next;
    return Response::redraw();
  }
  if (event.type != EventType::Tap) return Response::nothing();
  const int index = l.itemAt(page_, event.x, event.y);
  if (index < 0 || !reader_.goToContents(index)) return Response::nothing();
  return Response::back();  // to the page, now at the entry
}

void ContentsScreen::draw(Canvas& canvas) {
  using namespace fonts;
  canvas.clear();
  drawStatusBar(canvas, status_, /*withTime=*/true, /*withLine=*/true);
  drawTitle(canvas, "Contents", true);
  canvas.fillRect(0, kListTop - 4, canvas.width(), 2);

  const ChapterSource* book = reader_.chapters();
  const int count = book != nullptr ? book->contentsCount() : 0;
  if (count == 0) {
    canvas.drawText(NotoSans24, kMargin, kListTop + 60, "This book has no contents.");
    return;
  }
  canvas.drawText(NotoSans24, kMargin, kSubtitleBaseline, "Tap a chapter to go there");

  const ListLayout l = layout(count);
  const int first = l.firstOnPage(page_);
  for (int slot = 0; slot < l.rowsOnPage(page_); ++slot) {
    const int i = first + slot;
    const int top = l.rowTop(slot);
    const ContentsEntry e = book->contentsEntry(i);
    const int depth = e.depth < kMaxDepth ? e.depth : kMaxDepth;
    const int x = kMargin + 12 + depth * kDepthIndent;
    drawTitleText(canvas, glyphs_, NotoSans24, x, top + 40, kRight - x, e.label);
    if (i == current_) canvas.fillRect(kMargin - 10, top + 10, 6, kRowH - 20);  // you are here
    canvas.fillRect(kMargin, top + kRowH - 1, canvas.width() - 2 * kMargin, 1);
  }

  canvas.fillRect(0, kFooterTop, canvas.width(), 2);
  if (page_ + 1 < l.pageCount()) canvas.drawText(NotoSans24, kMargin, kFooterBaseline, "Swipe up for more");
  char text[32];
  snprintf(text, sizeof(text), "%d / %d", page_ + 1, l.pageCount());
  drawTextRight(canvas, NotoSans24Bold, kRight, kFooterBaseline, text);
}

}  // namespace tome
