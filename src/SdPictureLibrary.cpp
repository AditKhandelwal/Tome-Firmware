#include "SdPictureLibrary.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include <cstdio>
#include <cstring>

#include "FileNames.h"

namespace tome {

namespace {

bool isPictureFile(const DirEntry& e) { return !e.isDir && hasExtension(e.name, ".bmp"); }

}  // namespace

void SdPictureLibrary::pathOf(PictureKind kind, const char* name, char* out, size_t size) {
  snprintf(out, size, "%s/%s", pictureFolder(kind), name);
}

FileSource::Status SdPictureLibrary::list(PictureKind kind, DirListing& out) {
  const FileSource::Status status = card_.list(pictureFolder(kind), out);
  out.keepOnly(isPictureFile);  // already A-Z: keepOnly keeps the order
  return status;
}

const char* SdPictureLibrary::problem(PictureKind kind, const char* name) {
  char path[DirEntry::kNameMax + 16];
  pathOf(kind, name, path, sizeof(path));
  return PictureStore::problemOnCard(kind, path);
}

bool SdPictureLibrary::load(PictureKind kind, const char* name, uint8_t* bits, Bitmap& out) {
  char path[DirEntry::kNameMax + 16];
  pathOf(kind, name, path, sizeof(path));
  return PictureStore::loadFromCard(kind, path, bits, out);
}

const char* SdPictureLibrary::use(PictureKind kind, const char* name) {
  char path[DirEntry::kNameMax + 16];
  pathOf(kind, name, path, sizeof(path));
  const char* why = store_.use(kind, path, card_);
  if (why == nullptr && changed_ != nullptr) changed_(kind);
  return why;
}

int SdPictureLibrary::listBooks() {
  if (shelf_ == nullptr || shelf_->refresh() != Bookshelf::Status::Ok) return 0;
  return shelf_->count();
}

const char* SdPictureLibrary::bookTitle(int i) { return shelf_ != nullptr ? shelf_->title(i) : ""; }
const char* SdPictureLibrary::bookName(int i) { return shelf_ != nullptr ? shelf_->fileName(i) : ""; }

// The flash copy if it's this book's, else made from the EPUB (and saved to
// flash, so the sleep screen has it).
bool SdPictureLibrary::loadCover(const char* bookName, uint8_t* bits, Bitmap& out) {
  if (shelf_ == nullptr || maker_ == nullptr || book_ == nullptr || bits == nullptr) return false;
  const char* name = bookName != nullptr ? bookName : shelf_->currentName();
  if (name[0] == '\0' || !hasExtension(name, ".epub")) return false;
  if (coverFile_ == nullptr) {
    coverFile_ = static_cast<uint8_t*>(heap_caps_malloc(kSleepCoverFileMax, MALLOC_CAP_SPIRAM));
    if (coverFile_ == nullptr) return false;
  }
  const size_t bytes = coverBitsBytes(kSleepCoverWidth, kSleepCoverHeight);
  char stored[DirEntry::kNameMax];
  Bitmap flash{};
  const size_t n = store_.loadBookCover(PictureStore::CoverSlot::Sleep, coverFile_, kSleepCoverFileMax);
  if (n > 0 && decodeCoverBits(coverFile_, n, kSleepCoverWidth, kSleepCoverHeight, stored, sizeof(stored), flash) &&
      strcmp(stored, name) == 0) {
    memcpy(bits, flash.bits, bytes);
    out = Bitmap{kSleepCoverWidth, kSleepCoverHeight, bits};
    return true;
  }
  if (card_.mount() != FileSource::Status::Ok) return false;
  char path[DirEntry::kNameMax + 16];
  snprintf(path, sizeof(path), "%s/%s", SdBookshelf::kFolder, name);
  const CoverMaker::Result made = maker_->makeScreenCover(*book_, path, bits);
  if (made != CoverMaker::Result::Made) {
    Serial.printf("PICTURES sleep cover of %s: %s\n", name, CoverMaker::describe(made));
    return false;
  }
  out = Bitmap{kSleepCoverWidth, kSleepCoverHeight, bits};
  const size_t length = encodeCoverBits(name, out, coverFile_);
  if (!store_.saveBookCover(PictureStore::CoverSlot::Sleep, coverFile_, length)) {
    Serial.println("PICTURES sleep cover NOT saved to flash");
  }
  return true;
}

void SdPictureLibrary::useCover(const char* bookName) {
  store_.setSleepCover(bookName != nullptr ? SleepCover::Pinned : SleepCover::Current, bookName != nullptr ? bookName : "");
  if (changed_ != nullptr) changed_(PictureKind::Sleep);
}

bool SdPictureLibrary::sleepScreen(uint8_t* bits, Bitmap& out) {
  char pinned[DirEntry::kNameMax];
  const SleepCover choice = store_.sleepCover(pinned, sizeof(pinned));
  if (choice == SleepCover::None) return false;
  if (choice == SleepCover::Pinned && loadCover(pinned, bits, out)) return true;
  return loadCover(nullptr, bits, out);  // the current book's (also a pinned book that's gone)
}

void SdPictureLibrary::useBuiltIn(PictureKind kind) {
  store_.useBuiltIn(kind);
  if (changed_ != nullptr) changed_(kind);
}

}  // namespace tome
