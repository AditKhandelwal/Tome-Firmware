#include "LibraryStub.h"

#include <Arduino.h>

#include <cstdio>

#include "FileNames.h"
#include "Widgets.h"
#include "fonts/NotoSans24.h"
#include "fonts/NotoSans24Bold.h"

namespace tome {

namespace {

constexpr char kBooksFolder[] = "/tome/books";

bool isTextBook(const DirEntry& e) { return !e.isDir && hasExtension(e.name, ".txt"); }

}  // namespace

LibraryStub::LibraryStub(const SystemStatus& status, SdFileSource& card, DirListing& listing, SdByteReader& book,
                         ReadingScreen& reader, ScreenId readerId, FontLoader loadFont)
    : status_(status),
      card_(card),
      listing_(listing),
      book_(book),
      reader_(reader),
      readerId_(readerId),
      loadFont_(loadFont) {}

void LibraryStub::onEnter() {
  problem_ = nullptr;
  bookName_[0] = '\0';
  if (card_.list(kBooksFolder, listing_) != FileSource::Status::Ok) {
    problem_ = "No /tome/books folder on the card";
    return;
  }
  listing_.keepOnly(isTextBook);
  if (listing_.count() == 0) {
    problem_ = "Put a .txt book in /tome/books";
    return;
  }
  snprintf(bookName_, sizeof(bookName_), "%s", listing_.at(0).name);
  snprintf(path_, sizeof(path_), "%s/%s", kBooksFolder, bookName_);
  GlyphCache* glyphs = loadFont_(fontName_);
  reader_.setGlyphs(glyphs);
}

Response LibraryStub::onEvent(const InputEvent& event) {
  if (event.type != EventType::Tap || problem_ != nullptr) return Response::nothing();
  const uint32_t start = millis();
  if (!book_.open(path_)) {
    problem_ = "Can't open the book";
    return Response::redraw();
  }
  Serial.printf("READER open %s (%lu bytes) in %lu ms\n", path_, static_cast<unsigned long>(book_.size()),
                static_cast<unsigned long>(millis() - start));
  reader_.openBook(&book_, bookName_, 0);  // from the start: saving the place is step 4
  return Response::open(readerId_);
}

void LibraryStub::draw(Canvas& canvas) {
  canvas.clear();
  drawStatusBar(canvas, status_, true, true);
  drawTitle(canvas, "Library", true);
  const int width = canvas.width() - 2 * kMargin;
  char line[DirEntry::kNameMax + 16];
  if (problem_ != nullptr) {
    canvas.drawText(fonts::NotoSans24, kMargin, 180, problem_);
    return;
  }
  canvas.drawText(fonts::NotoSans24, kMargin, 180, "Tap to read (test):");
  fitText(fonts::NotoSans24Bold, bookName_, width, line, sizeof(line));
  canvas.drawText(fonts::NotoSans24Bold, kMargin, 220, line);
  char font[96];
  snprintf(font, sizeof(font), "Font: %s", fontName_);
  fitText(fonts::NotoSans24, font, width, line, sizeof(line));
  canvas.drawText(fonts::NotoSans24, kMargin, 290, line);
}

}  // namespace tome
