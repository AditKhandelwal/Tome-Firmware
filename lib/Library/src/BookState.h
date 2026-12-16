// What Tome remembers about each book, and how it's stored on the card.
//
// Each book gets an id made from its file name, size and last-changed time
// (like CrossPoint's cache folders), e.g. "3fa2c1d0". A book replaced by a
// different file gets a new id, so an old position can't land in the wrong
// text. Its state lives in /tome/.state/<id>.book.
//
// File format (version 1), little-endian, at most ~150 bytes:
//   "TBK1"  magic (4)
//   position, bookSize, firstOpened, lastOpened   (4 x uint32; times are
//           seconds since 1970 in local time, 0 = unknown)
//   title length (1) + title (UTF-8, up to kTitleMax bytes)
//   CRC-32 of everything before it (4)
// A file that's too short, has the wrong magic or a wrong CRC is ignored:
// the book then opens at the start instead of somewhere random.
//
// Plain C++ only.

#pragma once

#include <cstddef>
#include <cstdint>

namespace tome {

// "3fa2c1d0" + '\0'.
constexpr size_t kBookIdChars = 9;
void bookId(const char* fileName, uint64_t size, uint32_t modified, char out[kBookIdChars]);

struct BookState {
  static constexpr size_t kTitleMax = 120;  // bytes; longer titles are cut on a character boundary

  uint32_t position = 0;     // byte offset of the page shown (in the chapter's text, for EPUBs)
  uint16_t chapter = 0;      // EPUB: which chapter (spine index); .txt: 0
  uint8_t textFormat = 0;    // 0: the file's own bytes (.txt); N: EPUB marked text, converter version N.
                             // If the converter changes how it writes text, positions saved by an
                             // older version are only approximate: the reader can tell from this.
  uint32_t bookSize = 0;     // the file's size when last saved (for the %)
  uint32_t firstOpened = 0;  // seconds since 1970, 0 = unknown (clock not set)
  uint32_t lastOpened = 0;
  uint8_t storedPercent = kPercentUnknown;  // EPUB: the reader's book % when saved (0-100)
  char title[kTitleMax + 1] = "";

  static constexpr uint8_t kPercentUnknown = 255;

  // 0-100, how far through the book: storedPercent if known (EPUBs, where
  // position is only the place in one chapter), else position / bookSize.
  int percent() const;
};

// "TBK3": magic, 4 x u32, chapter u16, textFormat u8, storedPercent u8,
//         title length u8, title, CRC.
// Older files still read: "TBK2" (no storedPercent) and "TBK1" (also no
// chapter / format: chapter 0).
constexpr size_t kBookStateMaxBytes = 4 + 4 * 4 + 2 + 1 + 1 + 1 + BookState::kTitleMax + 4;

// Writes `state` into `out` (at least kBookStateMaxBytes); returns the length.
size_t encodeBookState(const BookState& state, uint8_t* out);

// Reads a stored state; false if the bytes aren't a valid, undamaged one.
bool decodeBookState(const uint8_t* data, size_t length, BookState& out);

// Copies `title` into `out` (out[size]), cut on a UTF-8 character boundary
// if it's too long.
void copyTitle(const char* title, char* out, size_t size);

}  // namespace tome
