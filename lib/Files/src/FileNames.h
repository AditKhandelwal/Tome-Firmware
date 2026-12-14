// FileNames: small helpers for file and folder names on the SD card.
//
// Plain C++ with fixed-size buffers (no heap), so it builds and tests on the
// computer and is safe to call while walking a large card.

#pragma once

#include <cstddef>
#include <cstdint>

namespace tome {

// True if `name` ends with `ext` (e.g. ".epub"), ignoring upper/lower case.
bool hasExtension(const char* name, const char* ext);

// True for entries a reader should not show: names starting with '.' (macOS
// and Linux hidden files) and Windows' "System Volume Information" folder.
// Entries with FAT's hidden attribute (like Xteink's XTData) are checked
// separately, from the file itself.
bool isHiddenName(const char* name);

// Write a size like "512 B", "1.5 KB", "3.4 MB" or "7.4 GB" into `out`.
void formatSize(uint64_t bytes, char* out, size_t outSize);

// A 32-bit fingerprint of a name (FNV-1a). Used to spot the same name listed
// twice in one folder, which happens on damaged cards, without storing names.
uint32_t nameHash(const char* name);

// Append "/name" to the path in `path` (current length `len`, buffer size
// `cap`), updating `len`. The root "/" gets no extra slash. Returns false and
// leaves the path unchanged if the result would not fit.
bool appendPath(char* path, size_t cap, size_t& len, const char* name);

// Remove the last part of the path in place ("/Books/Novels" -> "/Books",
// "/Books" -> "/"), updating `len`. Returns false if it is already the root.
bool parentPath(char* path, size_t& len);

}  // namespace tome
