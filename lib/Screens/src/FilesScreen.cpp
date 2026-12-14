#include "FilesScreen.h"

#include <cstdio>
#include <cstring>

#include "FileNames.h"
#include "Widgets.h"
#include "art/FileBook.h"
#include "art/FileDeck.h"
#include "art/FileFolder.h"
#include "art/FileOther.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSans24Bold.h"
#include "fonts/NotoSerif32.h"

namespace tome {

namespace {

constexpr int kPathBaseline = 136;
constexpr int kListTop = 152;      // under a 2 px line at 148
constexpr int kRowH = 72;
constexpr int kFooterTop = 736;    // 2 px line, then the footer text
constexpr int kFooterBaseline = 776;
constexpr int kIconX = kMargin;
constexpr int kNameX = kMargin + 32 + 16;
constexpr int kRight = 480 - kMargin;

const Bitmap& iconFor(const DirEntry& e) {
  if (e.isDir) return images::FileFolder;
  if (hasExtension(e.name, ".epub")) return images::FileBook;
  if (hasExtension(e.name, ".deck")) return images::FileDeck;  // Kioku's format: decided in Phase 4
  return images::FileOther;
}

}  // namespace

ListLayout FilesScreen::layout(int count) {
  ListLayout l;
  l.x = 0;
  l.y = kListTop;
  l.width = 480;
  l.rowHeight = kRowH;
  l.rowsPerPage = ListLayout::rowsThatFit(kFooterTop - kListTop, kRowH);  // 8
  l.count = count;
  return l;
}

void FilesScreen::displayPath(const char* path, int maxWidth, char* out, unsigned size) {
  if (size == 0) return;
  // Split the path into its parts ("/Books/Novels" -> "Books", "Novels").
  const char* parts[32];
  int lens[32];
  int n = 0;
  for (const char* p = path; *p && n < 32;) {
    while (*p == '/') ++p;
    if (!*p) break;
    parts[n] = p;
    while (*p && *p != '/') ++p;
    lens[n] = static_cast<int>(p - parts[n]);
    ++n;
  }
  // Try "SD card / A / B / C", then "SD card / ... / B / C", then
  // "SD card / ... / C": the first that fits wins. If even the last part alone
  // is too wide, fitText cuts it with "...".
  char raw[FilesScreen::kPathMax + 32];
  for (int skip = 0;; ++skip) {
    int len = snprintf(raw, sizeof(raw), "SD card%s", skip > 0 ? " / ..." : "");
    for (int i = skip; i < n && len < static_cast<int>(sizeof(raw)); ++i) {
      len += snprintf(raw + len, sizeof(raw) - len, " / %.*s", lens[i], parts[i]);
    }
    const bool lastTry = skip >= n - 1;
    fitText(fonts::NotoSans24, raw, lastTry ? maxWidth : 1 << 20, out, size);  // 1 << 20: just convert
    if (lastTry || Canvas::textWidth(fonts::NotoSans24, out) <= maxWidth) return;
  }
}

void FilesScreen::load() {
  lastStatus_ = source_.list(path_, listing_);
  if (lastStatus_ == FileSource::Status::NotFound && pathLen_ > 1) {
    // The folder is gone (card changed?): start again from the top.
    strcpy(path_, "/");
    pathLen_ = 1;
    lastStatus_ = source_.list(path_, listing_);
  }
  if (lastStatus_ != FileSource::Status::Ok) listing_.clear();
  page_ = layout(listing_.count()).clampPage(page_);
}

void FilesScreen::onEnter() { load(); }

Response FilesScreen::onEvent(const InputEvent& event) {
  const ListLayout l = layout(listing_.count());
  if (event.type == EventType::Swipe) {
    // Up = next page, down = previous (a down swipe from the top edge never
    // gets here: it opens quick settings).
    int next = page_;
    if (event.direction == SwipeDirection::Up) next = l.clampPage(page_ + 1);
    if (event.direction == SwipeDirection::Down) next = l.clampPage(page_ - 1);
    if (next == page_) return Response::nothing();
    page_ = next;
    return Response::redraw();
  }
  if (event.type != EventType::Tap || lastStatus_ != FileSource::Status::Ok) return Response::nothing();
  const int index = l.itemAt(page_, event.x, event.y);
  if (index < 0) return Response::nothing();
  const DirEntry& e = listing_.at(index);
  if (!e.isDir) return Response::nothing();  // books and decks open in later phases
  char name[DirEntry::kNameMax];
  strcpy(name, e.name);  // load() overwrites the listing
  if (!appendPath(path_, kPathMax, pathLen_, name)) return Response::nothing();  // path too long
  page_ = 0;
  load();
  return Response::redraw();
}

bool FilesScreen::handleBack() {
  if (pathLen_ <= 1) return false;  // at the top: leave Files
  // Remember which folder we're leaving, to come back to the page that shows it.
  const char* slash = strrchr(path_, '/');
  char child[DirEntry::kNameMax];
  snprintf(child, sizeof(child), "%s", slash ? slash + 1 : path_);
  parentPath(path_, pathLen_);
  page_ = 0;
  load();
  for (int i = 0; i < listing_.count(); ++i) {
    if (listing_.at(i).isDir && strcmp(listing_.at(i).name, child) == 0) {
      page_ = layout(listing_.count()).pageOf(i);
      break;
    }
  }
  return true;
}

void FilesScreen::draw(Canvas& canvas) {
  using namespace fonts;
  canvas.clear();
  drawStatusBar(canvas, status_, /*withTime=*/true, /*withLine=*/true);
  drawTitle(canvas, "Files", true);
  char text[FilesScreen::kPathMax + 16];
  displayPath(path_, kRight - kMargin, text, sizeof(text));
  canvas.drawText(NotoSans24, kMargin, kPathBaseline, text);
  canvas.fillRect(0, kListTop - 4, canvas.width(), 2);

  // No list: say why.
  const char* line1 = nullptr;
  const char* line2 = nullptr;
  switch (lastStatus_) {
    case FileSource::Status::NoCard:
      line1 = "No SD card";
      line2 = "Put one in, then open Files again.";
      break;
    case FileSource::Status::CardError:
      line1 = "This card can't be read";
      line2 = "Try another card (FAT32 or exFAT).";
      break;
    default:
      if (listing_.count() == 0) line1 = "This folder is empty";
      break;
  }
  if (line1 != nullptr) {
    canvas.drawText(NotoSans24Bold, kMargin, kListTop + 60, line1);
    if (line2 != nullptr) canvas.drawText(NotoSans24, kMargin, kListTop + 100, line2);
    return;
  }

  const ListLayout l = layout(listing_.count());
  const int first = l.firstOnPage(page_);
  for (int slot = 0; slot < l.rowsOnPage(page_); ++slot) {
    const DirEntry& e = listing_.at(first + slot);
    const int top = l.rowTop(slot);
    const Bitmap& icon = iconFor(e);
    canvas.drawBitmap(icon, kIconX, top + (kRowH - icon.height) / 2);
    int nameRight = kRight;
    if (!e.isDir) {
      char size[16];
      formatSize(e.size, size, sizeof(size));
      const int w = drawTextRight(canvas, NotoSans24, kRight, top + 46, size);
      nameRight = kRight - w - 16;
    }
    const Font& font = e.isDir ? NotoSans24Bold : NotoSans24;
    fitText(font, e.name, nameRight - kNameX, text, sizeof(text));
    canvas.drawText(font, kNameX, top + 46, text);
    canvas.fillRect(kMargin, top + kRowH - 1, canvas.width() - 2 * kMargin, 1);
  }

  // Footer: what's beyond this page, and where we are.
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
