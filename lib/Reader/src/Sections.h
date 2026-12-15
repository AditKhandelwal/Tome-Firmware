// Sections: a long book is read one section (about 32 KB) at a time.
//
// Section k starts just after the first line break at or after byte k * 32 KB
// (or, if there's no line break within 4 KB of that mark, at the first
// character boundary after it). So any section's start can be found by
// reading a few KB near its mark: the whole book never has to be scanned,
// and the sections only depend on the file, not on the font.
//
// A section is at most 32 KB + 4 KB long, small enough to hold in memory
// while it's being read.
//
// Plain C++ only.

#pragma once

#include <cstdint>

#include "ByteReader.h"

namespace tome {

constexpr uint32_t kSectionBytes = 32 * 1024;
constexpr uint32_t kSectionSearchBytes = 4 * 1024;
constexpr uint32_t kMaxSectionBytes = kSectionBytes + kSectionSearchBytes;

// Where section k starts (0 for k = 0). Returns the book's size if section k
// would start past the end. Reads at most kSectionSearchBytes.
uint32_t sectionStart(ByteReader& book, int k);

// How many sections the book has (0 for an empty book).
int sectionCount(ByteReader& book);

// Which section holds byte `position` (positions past the end count as the
// last section).
int sectionOf(ByteReader& book, uint32_t position);

}  // namespace tome
