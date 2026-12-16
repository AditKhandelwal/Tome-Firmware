#include "ZipArchive.h"

#include <cstring>

#include "Miniz.h"

namespace tome {

namespace {

// Signatures: "PK" + two bytes, little-endian.
constexpr uint32_t kEndSignature = 0x06054b50;
constexpr uint32_t kCentralSignature = 0x02014b50;
constexpr uint32_t kLocalSignature = 0x04034b50;
constexpr size_t kEndBytes = 22;       // end record without its comment
constexpr size_t kCentralBytes = 46;   // central entry without name/extra/comment
constexpr size_t kLocalBytes = 30;     // local header without name/extra
constexpr size_t kMaxComment = 65535;  // the end record's comment can be this long

uint16_t le16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t le32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

// Big buffers are static: loop() on the reader has a small (8 KB) stack.
// tinfl's state is ~11 KB; the input buffer is one card read.
constexpr size_t kInputBytes = 8 * 1024;
uint8_t inputBuffer[kInputBytes];
tinfl_decompressor decompressor;

}  // namespace

uint32_t zipNameHash(const char* name) {
  uint32_t h = 2166136261u;
  for (const char* c = name; *c; ++c) {
    h ^= static_cast<uint8_t>(*c);
    h *= 16777619u;
  }
  return h;
}

// The end record is the last thing in the file, followed only by its comment.
// Search backwards in 1 KB steps; a match counts only if its comment length
// reaches exactly to the end of the file (a "PK56" inside data can't fool it).
ZipArchive::Status ZipArchive::findEnd(uint32_t* directoryOffset, uint32_t* directorySize, uint16_t* entries) {
  const uint32_t size = file_->size();
  if (size < kEndBytes) return Status::NotZip;
  const uint32_t lowest = size > kEndBytes + kMaxComment ? size - kEndBytes - kMaxComment : 0;
  constexpr size_t kStep = 1024;
  uint8_t* chunk = inputBuffer;  // free while opening
  uint32_t chunkEnd = size;      // the chunk covers [chunkStart, chunkEnd)
  while (chunkEnd > lowest) {
    const uint32_t chunkStart = chunkEnd - lowest > kStep ? chunkEnd - kStep : lowest;
    // Read kEndBytes - 1 more so a record across two chunks is found whole.
    const uint32_t readEnd = chunkEnd + kEndBytes - 1 < size ? chunkEnd + kEndBytes - 1 : size;
    const size_t want = readEnd - chunkStart;
    if (file_->read(chunkStart, chunk, want) != want) return Status::ReadError;
    for (int64_t i = static_cast<int64_t>(want) - static_cast<int64_t>(kEndBytes); i >= 0; --i) {
      const uint8_t* p = chunk + i;
      if (le32(p) != kEndSignature) continue;
      const uint32_t at = chunkStart + static_cast<uint32_t>(i);
      if (at + kEndBytes + le16(p + 20) != size) continue;  // comment must reach the end
      const uint16_t disk = le16(p + 4), dirDisk = le16(p + 6);
      const uint16_t here = le16(p + 8), total = le16(p + 10);
      *directorySize = le32(p + 12);
      *directoryOffset = le32(p + 16);
      if (total == 0xFFFF || *directorySize == 0xFFFFFFFFu || *directoryOffset == 0xFFFFFFFFu) return Status::Zip64;
      if (disk != 0 || dirDisk != 0 || here != total) return Status::Damaged;  // split archives: no
      if (*directoryOffset + *directorySize > at) return Status::Damaged;
      *entries = total;
      return Status::Ok;
    }
    chunkEnd = chunkStart;
  }
  return Status::NotZip;
}

ZipArchive::Status ZipArchive::open(ByteReader& file, uint8_t* memory, size_t memoryBytes) {
  file_ = &file;
  count_ = 0;
  uint32_t dirOffset = 0, dirSize = 0;
  uint16_t total = 0;
  const Status end = findEnd(&dirOffset, &dirSize, &total);
  if (end != Status::Ok) return end;

  // Entries at the front of the memory, names packed after them.
  const size_t entryBytes = static_cast<size_t>(total) * sizeof(ZipEntry);
  if (memory == nullptr || entryBytes > memoryBytes) return Status::NoRoom;
  entries_ = reinterpret_cast<ZipEntry*>(memory);
  names_ = reinterpret_cast<char*>(memory + entryBytes);
  const size_t namesRoom = memoryBytes - entryBytes;
  size_t namesUsed = 0;

  uint32_t at = dirOffset;
  const uint32_t dirEnd = dirOffset + dirSize;
  uint8_t header[kCentralBytes];
  for (uint16_t n = 0; n < total; ++n) {
    if (at + kCentralBytes > dirEnd) return Status::Damaged;
    if (file.read(at, header, kCentralBytes) != kCentralBytes) return Status::ReadError;
    if (le32(header) != kCentralSignature) return Status::Damaged;
    const uint16_t nameLength = le16(header + 28);
    const uint16_t extraLength = le16(header + 30);
    const uint16_t commentLength = le16(header + 32);
    ZipEntry& e = entries_[n];
    e.flags = le16(header + 8);
    e.method = le16(header + 10);
    e.crc = le32(header + 16);
    e.compressedSize = le32(header + 20);
    e.size = le32(header + 24);
    e.headerOffset = le32(header + 42);
    if (e.compressedSize == 0xFFFFFFFFu || e.size == 0xFFFFFFFFu || e.headerOffset == 0xFFFFFFFFu) return Status::Zip64;
    if (namesUsed + nameLength + 1 > namesRoom) return Status::NoRoom;
    char* name = names_ + namesUsed;
    if (at + kCentralBytes + nameLength > dirEnd) return Status::Damaged;
    if (file.read(at + kCentralBytes, reinterpret_cast<uint8_t*>(name), nameLength) != nameLength) {
      return Status::ReadError;
    }
    name[nameLength] = '\0';
    e.nameOffset = static_cast<uint32_t>(namesUsed);
    e.nameHash = zipNameHash(name);
    namesUsed += nameLength + 1;
    at += kCentralBytes + nameLength + extraLength + commentLength;
    count_ = n + 1;
  }
  return Status::Ok;
}

int ZipArchive::find(const char* path) const {
  const uint32_t h = zipNameHash(path);
  for (int i = 0; i < count_; ++i) {
    if (entries_[i].nameHash == h && strcmp(name(i), path) == 0) return i;
  }
  return -1;
}

ZipArchive::Status ZipArchive::extract(int i, uint8_t* out, size_t outBytes) {
  const ZipEntry& e = entries_[i];
  if (e.flags & 1) return Status::Encrypted;
  if (e.method != 0 && e.method != 8) return Status::UnsupportedMethod;
  if (outBytes < e.size) return Status::BufferTooSmall;

  // The local header repeats the name and has its own extra field (often a
  // different length than the central one): its lengths say where data starts.
  uint8_t local[kLocalBytes];
  if (file_->read(e.headerOffset, local, kLocalBytes) != kLocalBytes) return Status::ReadError;
  if (le32(local) != kLocalSignature) return Status::Damaged;
  const uint32_t dataStart = e.headerOffset + kLocalBytes + le16(local + 26) + le16(local + 28);
  if (dataStart + e.compressedSize > file_->size()) return Status::Damaged;

  if (e.method == 0) {  // stored: a plain copy
    if (e.compressedSize != e.size) return Status::Damaged;
    if (file_->read(dataStart, out, e.size) != e.size) return Status::ReadError;
  } else {
    // Deflate, fed in card-sized pieces, written into `out` without wrapping
    // (the whole file fits, so `out` is also tinfl's look-back history).
    tinfl_init(&decompressor);
    uint32_t inLeft = e.compressedSize;  // still on the card
    uint32_t readAt = dataStart;
    size_t have = 0, used = 0;  // bytes in inputBuffer, and how many tinfl took
    size_t written = 0;
    for (;;) {
      if (used == have && inLeft > 0) {
        const size_t want = inLeft < kInputBytes ? inLeft : kInputBytes;
        if (file_->read(readAt, inputBuffer, want) != want) return Status::ReadError;
        readAt += want;
        inLeft -= want;
        have = want;
        used = 0;
      }
      size_t inBytes = have - used;
      size_t outRoom = e.size - written;
      const mz_uint32 flags = TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF | (inLeft > 0 ? TINFL_FLAG_HAS_MORE_INPUT : 0);
      const tinfl_status status =
          tinfl_decompress(&decompressor, inputBuffer + used, &inBytes, out, out + written, &outRoom, flags);
      used += inBytes;
      written += outRoom;
      if (status == TINFL_STATUS_DONE) break;
      // Anything else than "give me more input, and there is more" is damage:
      // a bad stream, more output than the size said, or input run out.
      if (status != TINFL_STATUS_NEEDS_MORE_INPUT || (used == have && inLeft == 0)) return Status::Damaged;
    }
    if (written != e.size) return Status::Damaged;
  }
  const uint32_t crc = static_cast<uint32_t>(mz_crc32(MZ_CRC32_INIT, out, e.size));
  return crc == e.crc ? Status::Ok : Status::CrcMismatch;
}

const char* ZipArchive::describe(Status status) {
  switch (status) {
    case Status::Ok: return "ok";
    case Status::ReadError: return "read error";
    case Status::NotZip: return "not a zip";
    case Status::Zip64: return "zip64 (not supported)";
    case Status::NoRoom: return "no room for the file list";
    case Status::Damaged: return "damaged";
    case Status::Encrypted: return "encrypted";
    case Status::UnsupportedMethod: return "unsupported compression";
    case Status::CrcMismatch: return "CRC mismatch";
    case Status::BufferTooSmall: return "buffer too small";
  }
  return "?";
}

}  // namespace tome
