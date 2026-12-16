// ZipArchive: reads files out of a ZIP (an EPUB is a ZIP of HTML, CSS,
// pictures and a few XML files).
//
// How a ZIP is laid out, and how this reads it:
//   [local header + data] [local header + data] ... [central directory] [end record]
// 1. The end record sits at the very end (after an optional comment of up to
//    64 KB): it says where the central directory is and how many entries.
// 2. The central directory lists every file: name, sizes, CRC, compression
//    method and where its local header is. open() reads it once into the
//    memory it's given (PSRAM on the reader), so finding a file later costs
//    no card reads.
// 3. extract() reads a file's local header (only to skip its name and extra
//    field), then copies (method 0, "stored") or decompresses (method 8,
//    "deflate", with miniz's tinfl) the data straight into the caller's
//    buffer and checks the CRC.
//
// Whole files only: a book's chapter goes into one PSRAM buffer of exactly
// its size. tinfl then needs no 32 KB look-back window of its own, because
// the output buffer already holds everything written so far.
//
// Not supported (status says so): ZIP64 (over 4 GB or 65535 entries; not
// seen in EPUBs), encrypted entries (DRM'd books), methods other than 0 and 8.
//
// Plain C++ only.

#pragma once

#include <cstddef>
#include <cstdint>

#include "ByteReader.h"

namespace tome {

struct ZipEntry {
  uint32_t nameOffset = 0;  // into the names area; names end with '\0'
  uint32_t nameHash = 0;    // FNV-1a, to find names quickly
  uint32_t crc = 0;
  uint32_t compressedSize = 0;
  uint32_t size = 0;          // after decompressing
  uint32_t headerOffset = 0;  // the local header, in the file
  uint16_t method = 0;        // 0 stored, 8 deflate
  uint16_t flags = 0;         // bit 0: encrypted
};

class ZipArchive {
 public:
  enum class Status : uint8_t {
    Ok,
    ReadError,          // the file couldn't be read
    NotZip,             // no end record: not a ZIP (or cut short)
    Zip64,              // too big for plain ZIP
    NoRoom,             // the memory given to open() is too small for the list
    Damaged,            // a header or the compressed data doesn't make sense
    Encrypted,          // locked (DRM)
    UnsupportedMethod,  // compressed some other way than stored / deflate
    CrcMismatch,        // decompressed, but the bytes are wrong
    BufferTooSmall,     // extract() was given less room than the file's size
  };

  // Reads the central directory of `file` into `memory` (kept until the next
  // open). How much is needed: about 30 bytes per entry plus the names.
  Status open(ByteReader& file, uint8_t* memory, size_t memoryBytes);

  int count() const { return count_; }
  const ZipEntry& entry(int i) const { return entries_[i]; }
  const char* name(int i) const { return names_ + entries_[i].nameOffset; }

  // The entry with exactly this path ("OEBPS/ch01.xhtml"), or -1.
  int find(const char* path) const;

  // Decompresses entry i into `out` (at least entry(i).size bytes).
  Status extract(int i, uint8_t* out, size_t outBytes);

  static const char* describe(Status status);

 private:
  Status findEnd(uint32_t* directoryOffset, uint32_t* directorySize, uint16_t* entries);

  ByteReader* file_ = nullptr;
  ZipEntry* entries_ = nullptr;
  char* names_ = nullptr;
  int count_ = 0;
};

uint32_t zipNameHash(const char* name);

}  // namespace tome
