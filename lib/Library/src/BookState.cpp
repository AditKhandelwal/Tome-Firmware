#include "BookState.h"

#include <cstdio>
#include <cstring>

#include "Crc32.h"

namespace tome {

namespace {

constexpr uint8_t kMagic[3] = {'T', 'B', 'K'};  // + '1', '2' or '3' (the version)
constexpr uint8_t kVersion = 3;

void put32(uint8_t*& p, uint32_t v) {
  for (int i = 0; i < 4; ++i) *p++ = static_cast<uint8_t>(v >> (8 * i));
}

uint32_t get32(const uint8_t*& p) {
  uint32_t v = 0;
  for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(*p++) << (8 * i);
  return v;
}

}  // namespace

void bookId(const char* fileName, uint64_t size, uint32_t modified, char out[kBookIdChars]) {
  // FNV-1a: a simple, well-known 32-bit hash. Name, then size, then time.
  uint32_t h = 2166136261u;
  auto mix = [&h](uint8_t byte) {
    h ^= byte;
    h *= 16777619u;
  };
  for (const char* c = fileName; *c; ++c) mix(static_cast<uint8_t>(*c));
  for (int i = 0; i < 8; ++i) mix(static_cast<uint8_t>(size >> (8 * i)));
  for (int i = 0; i < 4; ++i) mix(static_cast<uint8_t>(modified >> (8 * i)));
  snprintf(out, kBookIdChars, "%08lx", static_cast<unsigned long>(h));
}

int BookState::percent() const {
  if (storedPercent <= 100) return storedPercent;
  if (bookSize == 0) return 0;
  if (position >= bookSize) return 100;
  return static_cast<int>(uint64_t{position} * 100 / bookSize);
}

void copyTitle(const char* title, char* out, size_t size) {
  if (size == 0) return;
  size_t n = strlen(title);
  if (n > size - 1) {
    n = size - 1;
    // Don't end in the middle of a character: back up over follow-on bytes
    // (10xxxxxx) and the first byte of the cut character.
    while (n > 0 && (static_cast<uint8_t>(title[n]) & 0xC0) == 0x80) --n;
  }
  memcpy(out, title, n);
  out[n] = '\0';
}

size_t encodeBookState(const BookState& state, uint8_t* out) {
  uint8_t* p = out;
  memcpy(p, kMagic, 3);
  p += 3;
  *p++ = '0' + kVersion;
  put32(p, state.position);
  put32(p, state.bookSize);
  put32(p, state.firstOpened);
  put32(p, state.lastOpened);
  *p++ = static_cast<uint8_t>(state.chapter);
  *p++ = static_cast<uint8_t>(state.chapter >> 8);
  *p++ = state.textFormat;
  *p++ = state.storedPercent;
  char title[BookState::kTitleMax + 1];
  copyTitle(state.title, title, sizeof(title));
  const size_t titleLength = strlen(title);
  *p++ = static_cast<uint8_t>(titleLength);
  memcpy(p, title, titleLength);
  p += titleLength;
  const uint32_t crc = crc32(out, static_cast<size_t>(p - out));
  put32(p, crc);
  return static_cast<size_t>(p - out);
}

bool decodeBookState(const uint8_t* data, size_t length, BookState& out) {
  if (length < 4 || memcmp(data, kMagic, 3) != 0) return false;
  const int version = data[3] - '0';
  if (version < 1 || version > kVersion) return false;
  // Bytes after the 4 numbers: v1 none, v2 chapter + format, v3 + percent.
  const size_t extra = version == 1 ? 0 : version == 2 ? 3 : 4;
  const size_t kFixed = 4 + 4 * 4 + extra + 1;  // through the title length byte
  if (length < kFixed + 4) return false;
  const size_t titleLength = data[kFixed - 1];
  if (titleLength > BookState::kTitleMax || length != kFixed + titleLength + 4) return false;
  const uint8_t* q = data + kFixed + titleLength;
  if (get32(q) != crc32(data, kFixed + titleLength)) return false;

  const uint8_t* p = data + 4;
  BookState s;
  s.position = get32(p);
  s.bookSize = get32(p);
  s.firstOpened = get32(p);
  s.lastOpened = get32(p);
  if (version >= 2) {
    s.chapter = static_cast<uint16_t>(p[0] | (p[1] << 8));
    s.textFormat = p[2];
  }
  if (version >= 3) s.storedPercent = p[3];
  memcpy(s.title, data + kFixed, titleLength);
  s.title[titleLength] = '\0';
  out = s;
  return true;
}

}  // namespace tome
