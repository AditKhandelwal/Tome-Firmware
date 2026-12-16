// EpubInfo: what a book says about itself. Read once when an EPUB opens:
//
//   META-INF/container.xml  -> where the package file (.opf) is
//   the .opf                -> title, author, language, cover, the list of
//                              files (manifest) and the reading order (spine)
//   nav document (EPUB 3)   -> the table of contents, chapter names
//   or toc.ncx (EPUB 2)
//
// Chapters are kept as indexes into the ZipArchive's file list (the ZIP
// already holds every name), so no path is stored twice.
//
// Memory: the results go into `book` (an Arena that lives while the book is
// open); each XML file is unzipped into `scratch` and dropped after reading.
//
// Plain C++ only.

#pragma once

#include <cstddef>
#include <cstdint>

#include "Arena.h"
#include "ZipArchive.h"

namespace tome {

struct EpubChapter {
  int32_t zipIndex = -1;  // the file in the ZIP
  bool linear = true;     // false: linear="no" (notes, extras). Still read in order
};

struct EpubTocEntry {
  const char* label = nullptr;     // the chapter name, as the book shows it
  const char* fragment = nullptr;  // "#id" target inside the chapter ("" = top)
  int32_t chapter = -1;            // index into chapters(), or -1 if not found
  uint8_t depth = 0;               // 0 = top level, 1 = inside a part, ...
};

class EpubInfo {
 public:
  enum class Status : uint8_t {
    Ok,
    NoContainer,  // no META-INF/container.xml or it names no package
    NoPackage,    // the .opf it names isn't in the ZIP
    BadFile,      // an XML file couldn't be unzipped (damaged, locked)
    NoRoom,       // `book` or `scratch` too small
    NoChapters,   // the spine lists nothing readable
  };

  // Reads everything. The ZipArchive must stay open while this is used.
  Status read(ZipArchive& zip, Arena& book, Arena& scratch);

  const char* title() const { return title_; }  // "" if the book has none
  const char* author() const { return author_; }  // all creators, ", "-joined
  const char* language() const { return language_; }
  // The series, if the book names one (Calibre's calibre:series +
  // series_index, or EPUB 3's belongs-to-collection + group-position):
  // "Shadow Slave", "3" ("3.0" is shortened). "" if none.
  const char* series() const { return series_; }
  const char* seriesIndex() const { return seriesIndex_; }
  // The title to show: "Shadow Slave 3" when the title is only the series'
  // name (so every volume would look the same), else the title itself.
  void displayTitle(char* out, size_t outSize) const;
  int coverZipIndex() const { return cover_; }  // -1: no cover picture
  int tocZipIndex() const { return tocFile_; }  // which file the contents came from, -1 if none

  int chapterCount() const { return chapterCount_; }
  const EpubChapter& chapter(int i) const { return chapters_[i]; }
  int chapterForZipIndex(int zipIndex) const;  // -1 if not in the spine

  int tocCount() const { return tocCount_; }
  const EpubTocEntry& toc(int i) const { return toc_[i]; }
  // The contents entry that names chapter `chapter` (for "you're in ..."):
  // of the entries pointing into it, the first one nested deepest ("Chapter 1"
  // over its "Volume I"); if none, the last entry of an earlier chapter (a
  // chapter split over files). -1 if there's nothing before it either.
  int tocEntryForChapter(int chapter) const;

  static const char* describe(Status status);

 private:
  struct ManifestItem;
  Status readContainer(ZipArchive& zip, Arena& scratch, char* opfPath, size_t size);
  Status readPackage(ZipArchive& zip, Arena& book, Arena& scratch, const char* opfPath, int* navFile, int* ncxFile);
  Status readToc(ZipArchive& zip, Arena& book, Arena& scratch, int file, bool nav);
  char* unzipText(ZipArchive& zip, int index, Arena& scratch, size_t* length, Status* status);

  const char* title_ = "";
  const char* author_ = "";
  const char* language_ = "";
  const char* series_ = "";
  const char* seriesIndex_ = "";
  int cover_ = -1;
  int tocFile_ = -1;
  EpubChapter* chapters_ = nullptr;
  int chapterCount_ = 0;
  EpubTocEntry* toc_ = nullptr;
  int tocCount_ = 0;
};

}  // namespace tome
