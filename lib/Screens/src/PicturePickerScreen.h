// PicturePickerScreen: Settings > Home picture / Sleep picture.
//
// A list: "Tome Default" (the built-in picture) first, then the pictures in this kind's folder on the
// card (/tome/images/home or /sleep), 8 rows a page
// (swipe up/down). The one in use says "In use"; a picture that can't be used
// (wrong size, not black and white) says why and does nothing when tapped.
//
// Tapping a usable row shows a preview: the sleep picture fills the screen,
// the Home picture sits where Home draws it. Cancel (or Back) returns to the
// list; Use makes it the picture and goes back to Settings. The preview is
// drawn with a full refresh so a dense picture leaves no ghosts.
//
// The sleep picker also offers book covers (DESIGN.md "Sleep cover"):
//   Tome Default
//   Current book's cover        follows the book read last
//   Pinned: <book>              only while one is pinned
//   Pin a book's cover...       -> the books (Back: the pictures again)
//   <pictures>
// Covers preview full screen like pictures (made on the spot, ~1-1.5 s).
//
// One class serves both pictures (two screens in the list, one per kind).
// They share the listing and the preview buffer: only one is ever shown.
//
// Plain C++ only: builds and tests on the computer.

#pragma once

#include "Bitmap.h"
#include "DirListing.h"
#include "ListLayout.h"
#include "PictureKind.h"
#include "PictureLibrary.h"
#include "Rect.h"
#include "Screen.h"
#include "SystemStatus.h"

namespace tome {

class PicturePickerScreen : public Screen {
 public:
  PicturePickerScreen(const SystemStatus& status, PictureKind kind, PictureLibrary& library, DirListing& listing)
      : status_(status), kind_(kind), library_(library), listing_(listing) {}

  // Room for the preview: pictureBytes(kind) bytes (main.cpp gives PSRAM,
  // taken in setup()). Without it, previews of card pictures fail.
  void setPreviewBuffer(uint8_t* bits) { previewBits_ = bits; }

  void onEnter() override;  // re-reads the folder, back to the list
  Response onEvent(const InputEvent& event) override;
  bool handleBack() override;  // in the preview: back to the list
  bool hasBackButton() const override { return !previewing_; }
  void draw(Canvas& canvas) override;

  static ListLayout layout(int count);  // rows: Tome Default (+ cover rows) + one per picture
  static Rect cancelArea();
  static Rect useArea();

  // For tests.
  bool previewing() const { return previewing_; }
  bool choosingBook() const { return booksMode_; }
  int page() const { return page_; }
  const char* message() const { return message_; }

 private:
  void load();
  // What a row of the pictures list is.
  enum class RowKind : uint8_t { Default, CurrentCover, PinnedCover, PinBook, Picture };
  int extraRows() const;  // rows before the pictures
  RowKind kindOfRow(int row) const;
  int entryOfRow(int row) const { return row - extraRows(); }  // listing index of a Picture row
  int rowCount() const { return booksMode_ ? bookCount_ : listing_.count() + extraRows(); }
  Response startPreview(int row);
  void drawPictures(Canvas& canvas);
  void drawBooks(Canvas& canvas);

  const SystemStatus& status_;
  PictureKind kind_;
  PictureLibrary& library_;
  DirListing& listing_;
  uint8_t* previewBits_ = nullptr;

  FileSource::Status listStatus_ = FileSource::Status::Ok;
  int page_ = 0;
  char current_[DirEntry::kNameMax] = "";  // in use ("" = built-in)
  // Each visible row's problem (nullptr = usable), read when the page changes.
  static constexpr int kMaxRows = 8;
  const char* problems_[kMaxRows] = {};

  // Sleep covers.
  PictureLibrary::SleepCover cover_ = PictureLibrary::SleepCover::None;
  char pinned_[DirEntry::kNameMax] = "";  // the pinned book's file name
  bool booksMode_ = false;                // choosing a book to pin
  int bookCount_ = 0;

  bool previewing_ = false;
  RowKind previewKind_ = RowKind::Default;  // what is being previewed
  int previewEntry_ = 0;                    // a Picture's listing index
  char previewBook_[DirEntry::kNameMax] = "";  // a book's file name ("" = the current book)
  Bitmap preview_{};
  const char* message_ = nullptr;  // why the last Use failed, shown under the title

  void checkPage();  // fill problems_ for page_
};

}  // namespace tome
