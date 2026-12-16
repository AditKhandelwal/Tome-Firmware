#include "PicturePickerScreen.h"

#include <cstdio>
#include <cstring>

#include "FileNames.h"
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
  booksMode_ = false;
  message_ = nullptr;
  page_ = 0;
  load();
}

void PicturePickerScreen::load() {
  listStatus_ = library_.list(kind_, listing_);
  if (listStatus_ != FileSource::Status::Ok) listing_.clear();
  library_.current(kind_, current_, sizeof(current_));
  cover_ = kind_ == PictureKind::Sleep ? library_.sleepCover(pinned_, sizeof(pinned_)) : PictureLibrary::SleepCover::None;
  page_ = layout(rowCount()).clampPage(page_);
  checkPage();
}

int PicturePickerScreen::extraRows() const {
  if (kind_ != PictureKind::Sleep) return 1;  // Tome Default
  return cover_ == PictureLibrary::SleepCover::Pinned ? 4 : 3;
}

PicturePickerScreen::RowKind PicturePickerScreen::kindOfRow(int row) const {
  if (row == 0) return RowKind::Default;
  if (kind_ != PictureKind::Sleep) return RowKind::Picture;
  if (row == 1) return RowKind::CurrentCover;
  const bool pinned = cover_ == PictureLibrary::SleepCover::Pinned;
  if (pinned && row == 2) return RowKind::PinnedCover;
  if (row == (pinned ? 3 : 2)) return RowKind::PinBook;
  return RowKind::Picture;
}

void PicturePickerScreen::checkPage() {
  const ListLayout l = layout(rowCount());
  const int first = l.firstOnPage(page_);
  for (int slot = 0; slot < kMaxRows; ++slot) {
    const int row = first + slot;
    problems_[slot] = nullptr;
    if (slot >= l.rowsOnPage(page_)) continue;
    if (booksMode_) {
      if (!hasExtension(library_.bookName(row), ".epub")) problems_[slot] = "No cover";
    } else if (kindOfRow(row) == RowKind::Picture) {
      problems_[slot] = library_.problem(kind_, listing_.at(entryOfRow(row)).name);
    }
  }
}

Response PicturePickerScreen::startPreview(int row) {
  const RowKind kind = booksMode_ ? RowKind::PinnedCover : kindOfRow(row);
  bool ok = true;
  previewBook_[0] = '\0';
  switch (kind) {
    case RowKind::Default:
      preview_ = library_.builtIn(kind_);
      break;
    case RowKind::CurrentCover:
      ok = library_.loadCover(nullptr, previewBits_, preview_);
      break;
    case RowKind::PinnedCover:
      snprintf(previewBook_, sizeof(previewBook_), "%s", booksMode_ ? library_.bookName(row) : pinned_);
      ok = library_.loadCover(previewBook_, previewBits_, preview_);
      break;
    case RowKind::PinBook:
      booksMode_ = true;
      bookCount_ = library_.listBooks();
      page_ = 0;
      message_ = nullptr;
      checkPage();
      return Response::redraw();
    case RowKind::Picture:
      previewEntry_ = entryOfRow(row);
      ok = library_.load(kind_, listing_.at(previewEntry_).name, previewBits_, preview_);
      break;
  }
  if (!ok) {
    message_ = kind == RowKind::Picture ? "Can't be read" : "No cover to use";
    return Response::redraw();
  }
  previewKind_ = kind;
  previewing_ = true;
  message_ = nullptr;
  return Response::clean();
}

Response PicturePickerScreen::onEvent(const InputEvent& event) {
  if (previewing_) {
    if (event.type != EventType::Tap) return Response::nothing();
    if (cancelArea().contains(event.x, event.y)) {
      previewing_ = false;
      return Response::clean();  // full refresh: clears the picture's ghost
    }
    if (!useArea().contains(event.x, event.y)) return Response::nothing();
    previewing_ = false;
    switch (previewKind_) {
      case RowKind::Default:
        library_.useBuiltIn(kind_);
        break;
      case RowKind::CurrentCover:
        library_.useCover(nullptr);
        break;
      case RowKind::PinnedCover:
        library_.useCover(previewBook_);
        break;
      case RowKind::PinBook:
        break;
      case RowKind::Picture:
        if (const char* why = library_.use(kind_, listing_.at(previewEntry_).name)) {
          message_ = why;  // stay on the list and say why
          return Response::clean();
        }
        break;
    }
    message_ = nullptr;
    booksMode_ = false;
    return Response::back();  // done: back to Settings
  }

  const ListLayout l = layout(rowCount());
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
  if (problems_[row - l.firstOnPage(page_)] != nullptr) return Response::nothing();
  return startPreview(row);
}

bool PicturePickerScreen::handleBack() {
  if (previewing_) {
    previewing_ = false;
    return true;
  }
  if (booksMode_) {  // the books: back to the pictures
    booksMode_ = false;
    message_ = nullptr;
    page_ = 0;
    load();  // the books' list used the same listing
    return true;
  }
  return false;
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
  if (booksMode_) {
    drawBooks(canvas);
  } else {
    drawPictures(canvas);
  }
  const ListLayout l = layout(rowCount());
  canvas.fillRect(0, kFooterTop, canvas.width(), 2);
  if (!booksMode_ && listing_.skipped() > 0) {
    snprintf(text, sizeof(text), "+%d more not shown", listing_.skipped());
    canvas.drawText(NotoSans24, kMargin, kFooterBaseline, text);
  } else if (page_ + 1 < l.pageCount()) {
    canvas.drawText(NotoSans24, kMargin, kFooterBaseline, "Swipe up for more");
  }
  snprintf(text, sizeof(text), "%d / %d", page_ + 1, l.pageCount());
  drawTextRight(canvas, NotoSans24Bold, kRight, kFooterBaseline, text);
}

// One row: its name, and "In use" or its problem on the right.
static void drawPickerRow(Canvas& canvas, int top, const char* name, bool bold, bool inUse, const char* problem) {
  using namespace fonts;
  char text[DirEntry::kNameMax + 32];
  int nameRight = kRight;
  if (inUse) {
    nameRight -= drawTextRight(canvas, NotoSans24Bold, kRight, top + 46, "In use") + 16;
  } else if (problem != nullptr) {
    nameRight -= drawTextRight(canvas, NotoSans24, kRight, top + 46, problem) + 16;
  }
  const Font& font = bold ? NotoSans24Bold : NotoSans24;
  fitText(font, name, nameRight - kMargin, text, sizeof(text));
  canvas.drawText(font, kMargin, top + 46, text);
  canvas.fillRect(kMargin, top + kRowH - 1, canvas.width() - 2 * kMargin, 1);
}

void PicturePickerScreen::drawBooks(Canvas& canvas) {
  using namespace fonts;
  canvas.drawText(NotoSans24, kMargin, kSubtitleBaseline,
                  message_ != nullptr ? message_ : "Pin a book's cover");
  canvas.fillRect(0, kListTop - 4, canvas.width(), 2);
  if (bookCount_ == 0) {
    canvas.drawText(NotoSans24Bold, kMargin, kListTop + 50, "No books");
    canvas.drawText(NotoSans24, kMargin, kListTop + 90, "Put EPUBs in /tome/books.");
    return;
  }
  const ListLayout l = layout(bookCount_);
  const int first = l.firstOnPage(page_);
  for (int slot = 0; slot < l.rowsOnPage(page_); ++slot) {
    const int book = first + slot;
    const bool inUse = cover_ == PictureLibrary::SleepCover::Pinned && strcmp(pinned_, library_.bookName(book)) == 0;
    drawPickerRow(canvas, l.rowTop(slot), library_.bookTitle(book), false, inUse, problems_[slot]);
  }
}

void PicturePickerScreen::drawPictures(Canvas& canvas) {
  using namespace fonts;
  char text[DirEntry::kNameMax + 32];
  if (message_ != nullptr) {
    snprintf(text, sizeof(text), "Couldn't use it: %s", message_);
    canvas.drawText(NotoSans24Bold, kMargin, kSubtitleBaseline, text);
  } else {
    snprintf(text, sizeof(text), "From %s", pictureFolder(kind_));
    canvas.drawText(NotoSans24, kMargin, kSubtitleBaseline, text);
  }
  canvas.fillRect(0, kListTop - 4, canvas.width(), 2);

  const bool coverInUse = cover_ != PictureLibrary::SleepCover::None;
  const ListLayout l = layout(rowCount());
  const int first = l.firstOnPage(page_);
  for (int slot = 0; slot < l.rowsOnPage(page_); ++slot) {
    const int row = first + slot;
    const int top = l.rowTop(slot);
    switch (kindOfRow(row)) {
      case RowKind::Default:
        drawPickerRow(canvas, top, "Tome Default", true, current_[0] == '\0' && !coverInUse, nullptr);
        break;
      case RowKind::CurrentCover:
        drawPickerRow(canvas, top, "Current book's cover", true, cover_ == PictureLibrary::SleepCover::Current,
                      nullptr);
        break;
      case RowKind::PinnedCover: {
        char title[DirEntry::kNameMax + 16];
        snprintf(title, sizeof(title), "Pinned: %s", pinned_);
        char* dot = strrchr(title, '.');
        if (dot != nullptr && dot > title + 8) *dot = '\0';  // "Pinned: Shadow Slave Vol3"
        drawPickerRow(canvas, top, title, true, true, nullptr);
        break;
      }
      case RowKind::PinBook:
        drawPickerRow(canvas, top, "Pin a book's cover...", true, false, nullptr);
        break;
      case RowKind::Picture: {
        const char* name = listing_.at(entryOfRow(row)).name;
        drawPickerRow(canvas, top, name, false, !coverInUse && strcmp(current_, name) == 0, problems_[slot]);
        break;
      }
    }
  }

  // Under the fixed rows: why there are no pictures.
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
  if (line1 != nullptr && page_ == 0) {
    const int below = kListTop + extraRows() * kRowH;
    canvas.drawText(NotoSans24Bold, kMargin, below + 50, line1);
    if (line2 != nullptr) canvas.drawText(NotoSans24, kMargin, below + 90, line2);
  }
}

}  // namespace tome
