#include "EpubBook.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include <cstring>

#include "HtmlToText.h"
#include "TitleFromName.h"

namespace tome {

namespace {
constexpr size_t kListBytes = 512 * 1024;
constexpr size_t kBookBytes = 256 * 1024;
constexpr size_t kScratchBytes = 256 * 1024;

// PSRAM buffer of at least `need` bytes (grown, never shrunk).
bool ensure(uint8_t*& buffer, size_t& room, size_t need) {
  if (room >= need) return true;
  heap_caps_free(buffer);
  buffer = static_cast<uint8_t*>(heap_caps_malloc(need, MALLOC_CAP_SPIRAM));
  room = buffer != nullptr ? need : 0;
  return buffer != nullptr;
}
}  // namespace

bool EpubBook::allocate() {
  if (listMemory_ == nullptr) listMemory_ = static_cast<uint8_t*>(heap_caps_malloc(kListBytes, MALLOC_CAP_SPIRAM));
  if (bookMemory_ == nullptr) bookMemory_ = static_cast<uint8_t*>(heap_caps_malloc(kBookBytes, MALLOC_CAP_SPIRAM));
  if (scratchMemory_ == nullptr) {
    scratchMemory_ = static_cast<uint8_t*>(heap_caps_malloc(kScratchBytes, MALLOC_CAP_SPIRAM));
  }
  return listMemory_ != nullptr && bookMemory_ != nullptr && scratchMemory_ != nullptr;
}

bool EpubBook::openInfo(const char* path) {
  close();
  if (!allocate()) {
    Serial.println("EPUB: no PSRAM");
    return false;
  }
  if (!file_.open(path)) return false;
  const ZipArchive::Status zs = zip_.open(file_, listMemory_, kListBytes);
  if (zs != ZipArchive::Status::Ok) {
    Serial.printf("EPUB %s: %s\n", path, ZipArchive::describe(zs));
    file_.close();
    return false;
  }
  book_ = Arena(bookMemory_, kBookBytes);
  scratch_ = Arena(scratchMemory_, kScratchBytes);
  const EpubInfo::Status is = info_.read(zip_, book_, scratch_);
  if (is != EpubInfo::Status::Ok) {
    Serial.printf("EPUB %s: %s\n", path, EpubInfo::describe(is));
    file_.close();
    return false;
  }
  return true;
}

bool EpubBook::open(const char* path) {
  if (!openInfo(path)) return false;
  open_ = true;
  loaded_ = -1;
  return true;
}

void EpubBook::close() {
  anchors_ = nullptr;
  anchorCount_ = 0;
  open_ = false;
  loaded_ = -1;
  chapter_.set(nullptr, 0);
  file_.close();
}

void EpubBook::shownTitle(const char* path, char* out, size_t outSize) const {
  info_.displayTitle(out, outSize);
  if (strcmp(out, info_.title()) != 0) return;  // the series gave the volume
  const char* slash = strrchr(path, '/');
  preferFileName(out, outSize, slash != nullptr ? slash + 1 : path, info_.author());
}

bool EpubBook::readCover(const char* path, uint8_t** data, size_t* size) {
  constexpr size_t kMaxCoverBytes = 4 * 1024 * 1024;  // a cover bigger than this isn't worth the PSRAM
  *data = nullptr;
  *size = 0;
  if (!openInfo(path)) return false;
  const int index = info_.coverZipIndex();
  bool ok = false;
  if (index < 0) {
    Serial.printf("COVER %s: the book names no cover picture\n", path);
  } else if (zip_.entry(index).size == 0 || zip_.entry(index).size > kMaxCoverBytes) {
    Serial.printf("COVER %s: cover %s is %lu bytes\n", path, zip_.name(index),
                  static_cast<unsigned long>(zip_.entry(index).size));
  } else {
    const size_t bytes = zip_.entry(index).size;
    auto* out = static_cast<uint8_t*>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM));
    const ZipArchive::Status zs = out != nullptr ? zip_.extract(index, out, bytes) : ZipArchive::Status::NoRoom;
    if (zs == ZipArchive::Status::Ok) {
      *data = out;
      *size = bytes;
      ok = true;
    } else {
      Serial.printf("COVER %s: %s: %s\n", path, zip_.name(index), ZipArchive::describe(zs));
      heap_caps_free(out);
    }
  }
  close();
  return ok;
}

bool EpubBook::readTitle(const char* path, char* out, size_t outSize) {
  const bool ok = openInfo(path);
  if (ok) shownTitle(path, out, outSize);
  close();
  return ok;
}

ByteReader* EpubBook::loadChapter(int i) {
  if (!open_ || i < 0 || i >= info_.chapterCount()) return nullptr;
  if (i == loaded_) return &chapter_;
  const uint32_t start = millis();
  const int zipIndex = info_.chapter(i).zipIndex;
  const uint32_t size = zip_.entry(zipIndex).size;
  if (!ensure(html_, htmlRoom_, size + 1) || !ensure(text_, textRoom_, convertedRoom(size))) {
    Serial.println("EPUB: no PSRAM for the chapter");
    return nullptr;
  }
  const ZipArchive::Status zs = zip_.extract(zipIndex, html_, size);
  if (zs != ZipArchive::Status::Ok) {
    Serial.printf("EPUB chapter %d: %s\n", i, ZipArchive::describe(zs));
    return nullptr;
  }
  scratch_.reset();  // the info's XML scratch is done with: anchors go here now
  anchors_ = nullptr;  // the old chapter's lived there
  anchorCount_ = 0;
  const ConvertedText r =
      htmlToText(reinterpret_cast<const char*>(html_), size, reinterpret_cast<char*>(text_), textRoom_, &scratch_);
  chapter_.set(text_, r.length);
  anchors_ = r.anchors;
  anchorCount_ = r.anchorCount;
  loaded_ = i;
  Serial.printf("EPUB chapter %d (%s): %lu -> %lu bytes in %lu ms%s\n", i, zip_.name(zipIndex),
                static_cast<unsigned long>(size), static_cast<unsigned long>(r.length),
                static_cast<unsigned long>(millis() - start), r.truncated ? " (CUT)" : "");
  return &chapter_;
}

ContentsEntry EpubBook::contentsEntry(int i) const {
  ContentsEntry e;
  if (!open_ || i < 0 || i >= info_.tocCount()) return e;
  const EpubTocEntry& t = info_.toc(i);
  e.label = t.label != nullptr ? t.label : "";
  e.chapter = t.chapter;
  e.fragment = t.fragment != nullptr ? t.fragment : "";
  e.depth = t.depth;
  return e;
}

int32_t EpubBook::anchorOffset(const char* fragment) const {
  if (fragment == nullptr || fragment[0] == '\0') return 0;
  if (fragment[0] == '#') ++fragment;
  for (int i = 0; i < anchorCount_; ++i) {
    if (strcmp(anchors_[i].id, fragment) == 0) return static_cast<int32_t>(anchors_[i].offset);
  }
  return -1;
}

}  // namespace tome
