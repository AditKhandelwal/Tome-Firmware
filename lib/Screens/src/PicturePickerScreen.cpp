#include "PicturePickerScreen.h"

#include <cstdio>
#include <cstring>

#include "Widgets.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSans24Bold.h"

namespace tome {

namespace {

constexpr int kSubtitleBaseline = 136;
constexpr int kListTop = 152;  // under a 2 px line at 148, like Files
constexpr int kRowH = 72;
constexpr int kFooterTop = 736;
constexpr int kFooterBaseline = 776;
constexpr int kRight = 480 - kMargin;

// The preview's button bar along the bottom.
constexpr int kBarTop = 712;
constexpr int kButtonTop = 724;
constexpr int kButtonH = 60;
constexpr int kButtonW = (480 - 3 * kMargin) / 2;  // 204

constexpr int kHomePictureTop = 196;  // where Home draws it (HomeScreen.cpp)

const char* titleOf(PictureKind kind) { return kind == PictureKind::Home ? "Home picture" : "Sleep picture"; }

}  // namespace

ListLayout PicturePickerScreen::layout(int count) {
  ListLayout l;
  l.x = 0;
  l.y = kListTop;
  l.width = 480;
  l.rowHeight = kRowH;
  l.rowsPerPage = ListLayout::rowsThatFit(kFooterTop - kListTop, kRowH);  // 8
  l.count = count;
  return l;
}

Rect PicturePickerScreen::cancelArea() { return {kMargin, kButtonTop, kButtonW, kButtonH}; }
Rect PicturePickerScreen::useArea() { return {480 - kMargin - kButtonW, kButtonTop, kButtonW, kButtonH}; }

void PicturePickerScreen::onEnter() {
  previewing_ = false;
  message_ = nullptr;
  page_ = 0;
  load();
}

void PicturePickerScreen::load() {
  listStatus_ = library_.list(kind_, listing_);
  if (listStatus_ != FileSource::Status::Ok) listing_.clear();
  library_.current(kind_, current_, sizeof(current_));
  page_ = layout(listing_.count() + 1).clampPage(page_);
  checkPage();
}

void PicturePickerScreen::checkPage() {
  const ListLayout l = layout(listing_.count() + 1);
  const int first = l.firstOnPage(page_);
  for (int slot = 0; slot < kMaxRows; ++slot) {
    const int entry = entryOfRow(first + slot);
    problems_[slot] = nullptr;
    if (slot < l.rowsOnPage(page_) && entry >= 0) problems_[slot] = library_.problem(kind_, listing_.at(entry).name);
  }
}

Response PicturePickerScreen::onEvent(const InputEvent& event) {
  if (previewing_) {
    if (event.type != EventType::Tap) return Response::nothing();
    if (cancelArea().contains(event.x, event.y)) {
      previewing_ = false;
      return Response::clean();  // full refresh: clears the picture's ghost
    }
    if (!useArea().contains(event.x, event.y)) return Response::nothing();
    const int entry = entryOfRow(previewRow_);
    previewing_ = false;
    if (entry < 0) {
      library_.useBuiltIn(kind_);
    } else if (const char* why = library_.use(kind_, listing_.at(entry).name)) {
      message_ = why;  // stay on the list and say why
      return Response::clean();
    }
    message_ = nullptr;
    return Response::back();  // done: back to Settings
  }

  const ListLayout l = layout(listing_.count() + 1);
  if (event.type == EventType::Swipe) {
    int next = page_;
    if (event.direction == SwipeDirection::Up) next = l.clampPage(page_ + 1);
    if (event.direction == SwipeDirection::Down) next = l.clampPage(page_ - 1);
    if (next == page_) return Response::nothing();
    page_ = next;
    checkPage();
    return Response::redraw();
  }
  if (event.type != EventType::Tap) return Response::nothing();
  const int row = l.itemAt(page_, event.x, event.y);
  if (row < 0) return Response::nothing();
  const int entry = entryOfRow(row);
  if (entry < 0) {
    preview_ = library_.builtIn(kind_);
  } else {
    if (problems_[row - l.firstOnPage(page_)] != nullptr) return Response::nothing();
    if (!library_.load(kind_, listing_.at(entry).name, previewBits_, preview_)) {
      message_ = "Can't be read";
      return Response::redraw();
    }
  }
  previewRow_ = row;
  previewing_ = true;
  message_ = nullptr;
  return Response::clean();
}

bool PicturePickerScreen::handleBack() {
  if (!previewing_) return false;
  previewing_ = false;
  return true;
}

void PicturePickerScreen::draw(Canvas& canvas) {
  using namespace fonts;
  canvas.clear();
  char text[DirEntry::kNameMax + 32];

  if (previewing_) {
    if (kind_ == PictureKind::Sleep) {
      canvas.drawBitmap(preview_, 0, 0);  // the whole screen, as it will look asleep
    } else {
      drawStatusBar(canvas, status_, /*withTime=*/true, /*withLine=*/true);
      drawTitle(canvas, "Preview", false);
      canvas.drawText(NotoSans24, kMargin, kSubtitleBaseline, "Where it goes on Home:");
      canvas.drawBitmap(preview_, kMargin, kHomePictureTop);
      canvas.drawRect(kMargin - 2, kHomePictureTop - 2, preview_.width + 4, preview_.height + 4, 1);
    }
    // Button bar on white, over the bottom of a sleep picture.
    canvas.fillRect(0, kBarTop, canvas.width(), canvas.height() - kBarTop, false);
    canvas.fillRect(0, kBarTop, canvas.width(), 2);
    const Rect cancel = cancelArea(), use = useArea();
    canvas.drawRect(cancel.x, cancel.y, cancel.w, cancel.h, 2);
    drawTextCentered(canvas, NotoSans24Bold, cancel.x + cancel.w / 2, cancel.y + 40, "Cancel");
    drawTextCentered(canvas, NotoSans24Bold, use.x + use.w / 2, use.y + 40, "Use");
    canvas.invertRect(use.x, use.y, use.w, use.h);  // the main action: white on black
    return;
  }

  drawStatusBar(canvas, status_, /*withTime=*/true, /*withLine=*/true);
  drawTitle(canvas, titleOf(kind_), true);
  if (message_ != nullptr) {
    snprintf(text, sizeof(text), "Couldn't use it: %s", message_);
    canvas.drawText(NotoSans24Bold, kMargin, kSubtitleBaseline, text);
  } else {
    snprintf(text, sizeof(text), "From %s", pictureFolder(kind_));
    canvas.drawText(NotoSans24, kMargin, kSubtitleBaseline, text);
  }
  canvas.fillRect(0, kListTop - 4, canvas.width(), 2);

  const ListLayout l = layout(listing_.count() + 1);
  const int first = l.firstOnPage(page_);
  for (int slot = 0; slot < l.rowsOnPage(page_); ++slot) {
    const int entry = entryOfRow(first + slot);
    const int top = l.rowTop(slot);
    const char* name = entry < 0 ? "Tome Default" : listing_.at(entry).name;
    const bool inUse = entry < 0 ? current_[0] == '\0' : strcmp(current_, name) == 0;
    int nameRight = kRight;
    if (inUse) {
      nameRight -= drawTextRight(canvas, NotoSans24Bold, kRight, top + 46, "In use") + 16;
    } else if (problems_[slot] != nullptr) {
      nameRight -= drawTextRight(canvas, NotoSans24, kRight, top + 46, problems_[slot]) + 16;
    }
    const Font& font = entry < 0 ? NotoSans24Bold : NotoSans24;
    fitText(font, name, nameRight - kMargin, text, sizeof(text));
    canvas.drawText(font, kMargin, top + 46, text);
    canvas.fillRect(kMargin, top + kRowH - 1, canvas.width() - 2 * kMargin, 1);
  }

  // Under Built-in: why there's nothing else.
  const char* line1 = nullptr;
  const char* line2 = nullptr;
  switch (listStatus_) {
    case FileSource::Status::NoCard:
      line1 = "No SD card";
      line2 = "Put one in to use your own.";
      break;
    case FileSource::Status::CardError:
      line1 = "This card can't be read";
      break;
    case FileSource::Status::NotFound:
    case FileSource::Status::Ok:
      if (listing_.count() == 0) {
        line1 = "No pictures yet";
        line2 = "Put them in the folder above.";
      }
      break;
  }
  if (line1 != nullptr) {
    canvas.drawText(NotoSans24Bold, kMargin, kListTop + kRowH + 50, line1);
    if (line2 != nullptr) canvas.drawText(NotoSans24, kMargin, kListTop + kRowH + 90, line2);
  }

  canvas.fillRect(0, kFooterTop, canvas.width(), 2);
  if (listing_.skipped() > 0) {
    snprintf(text, sizeof(text), "+%d more not shown", listing_.skipped());
    canvas.drawText(NotoSans24, kMargin, kFooterBaseline, text);
  } else if (page_ + 1 < l.pageCount()) {
    canvas.drawText(NotoSans24, kMargin, kFooterBaseline, "Swipe up for more");
  }
  snprintf(text, sizeof(text), "%d / %d", page_ + 1, l.pageCount());
  drawTextRight(canvas, NotoSans24Bold, kRight, kFooterBaseline, text);
}

}  // namespace tome
