// EpubBook: an EPUB on the card, opened for reading (device only).
//
// While a book is open it keeps the ZIP's file list and the book's info
// (title, chapters, contents) in PSRAM, plus ONE chapter: unzipped and turned
// into marked text (HtmlToText). The reading screen asks for chapters through
// ChapterSource as the reader pages on. Never the whole book in memory.

#pragma once

#include <cstddef>
#include <cstdint>

#include "Arena.h"
#include "ChapterSource.h"
#include "EpubInfo.h"
#include "HtmlToText.h"
#include "MemoryByteReader.h"
#include "SdByteReader.h"
#include "ZipArchive.h"

namespace tome {

class EpubBook : public ChapterSource {
 public:
  // Which converter wrote the chapter text (saved with the place: see
  // BookState::textFormat). Bump when HtmlToText changes its output.
  static constexpr uint8_t kTextFormat = 1;

  // Opens the file and reads its info. False if it isn't a readable EPUB
  // (the reason is logged).
  bool open(const char* path);
  void close();
  bool isOpen() const { return open_; }
  const EpubInfo& info() const { return info_; }
  const ZipArchive& zip() const { return zip_; }
  SdByteReader& file() { return file_; }

  int chapterCount() const override { return open_ ? info_.chapterCount() : 0; }
  ByteReader* loadChapter(int i) override;
  uint32_t chapterWeight(int i) const override {
    return open_ && i >= 0 && i < info_.chapterCount() ? zip_.entry(info_.chapter(i).zipIndex).size : 0;
  }
  int loadedChapter() const { return loaded_; }
  int contentsCount() const override { return open_ ? info_.tocCount() : 0; }
  ContentsEntry contentsEntry(int i) const override;
  int32_t anchorOffset(const char* fragment) const override;
  // The contents name for chapter i ("" if the book names none).
  const char* chapterName(int i) const override {
    const int t = open_ ? info_.tocEntryForChapter(i) : -1;
    return t >= 0 && info_.toc(t).label != nullptr ? info_.toc(t).label : "";
  }

  // Only the title of the EPUB at `path` (for the Library), without keeping
  // it open. False if it can't be read. Uses the same memory as open().
  bool readTitle(const char* path, char* out, size_t outSize);
  // The title to show for the open book: the series' volume ("Shadow Slave
  // 3"), else the file name if it starts with the title and adds more
  // ("Shadow Slave Vol3"), else the book's own title. "" if none.
  void shownTitle(const char* path, char* out, size_t outSize) const;
  // The cover picture of the EPUB at `path`, unzipped into PSRAM (the caller
  // frees *data with heap_caps_free). Closes any open book, like readTitle.
  // False if it has no cover picture, or it can't be read (logged).
  bool readCover(const char* path, uint8_t** data, size_t* size);

 private:
  bool allocate();
  bool openInfo(const char* path);

  SdByteReader file_;
  ZipArchive zip_;
  EpubInfo info_;
  bool open_ = false;
  int loaded_ = -1;

  uint8_t* listMemory_ = nullptr;     // ZIP file list
  uint8_t* bookMemory_ = nullptr;     // EpubInfo results
  uint8_t* scratchMemory_ = nullptr;  // XML files while reading info; chapter anchors
  Arena book_;
  Arena scratch_;
  uint8_t* html_ = nullptr;  // the chapter's HTML
  size_t htmlRoom_ = 0;
  uint8_t* text_ = nullptr;  // the chapter's marked text
  size_t textRoom_ = 0;
  MemoryByteReader chapter_;
  const HtmlAnchor* anchors_ = nullptr;  // the loaded chapter's ids (in scratch_)
  int anchorCount_ = 0;
};

}  // namespace tome
