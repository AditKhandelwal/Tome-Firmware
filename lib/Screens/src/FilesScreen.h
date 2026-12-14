// FilesScreen: browse the SD card (from the mockup's Files artboard).
//
//   Files
//   SD card / Books
//   ---------------------------------
//   [folder] Light novels
//   [book]   Shadow Slave.epub     2.1 MB
//   ...      (8 rows a page)
//   ---------------------------------
//   Swipe up for more            1 / 2
//
// - A folder is read once when you open it (FileSource), sorted folders first
//   then A-Z; paging after that is instant.
// - Tap a folder: open it. Tap a file: nothing yet (books open in Phase 3,
//   decks in Phase 4).
// - Swipe up / down: next / previous page.
// - Back goes up one folder (handleBack), back to the page that holds the
//   folder you came from; at the card's top, Back leaves Files.
// - No card / unreadable card / empty folder: a message instead of the list.
//   Opening Files again retries the card.
//
// Plain C++ only: builds and tests on the computer with a fake FileSource.

#pragma once

#include <cstddef>

#include "DirListing.h"
#include "FileSource.h"
#include "ListLayout.h"
#include "Screen.h"
#include "SystemStatus.h"

namespace tome {

class FilesScreen : public Screen {
 public:
  FilesScreen(const SystemStatus& status, FileSource& source, DirListing& listing)
      : status_(status), source_(source), listing_(listing) {}

  void onEnter() override;  // (re)reads the current folder
  Response onEvent(const InputEvent& event) override;
  bool handleBack() override;
  bool hasBackButton() const override { return true; }
  void draw(Canvas& canvas) override;

  static constexpr size_t kPathMax = 256;
  static ListLayout layout(int count);  // the list area, for tests

  // For tests.
  const char* path() const { return path_; }
  int page() const { return page_; }
  FileSource::Status lastStatus() const { return lastStatus_; }

  // "SD card / Books / Novels" for path "/Books/Novels", shortened from the
  // left ("SD card / ... / Novels") until it fits maxWidth in the path font.
  static void displayPath(const char* path, int maxWidth, char* out, unsigned size);

 private:
  void load();  // read path_ into listing_ (page_ clamped)

  const SystemStatus& status_;
  FileSource& source_;
  DirListing& listing_;
  char path_[kPathMax] = "/";
  size_t pathLen_ = 1;
  int page_ = 0;
  FileSource::Status lastStatus_ = FileSource::Status::Ok;
};

}  // namespace tome
