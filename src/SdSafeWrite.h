// SdSafeWrite: writing a file on the card so a power cut can't leave it
// half-written (device only). Used for book state, bookmarks and covers.

#pragma once

#include <cstddef>
#include <cstdint>

namespace tome {

// Writes `path`.tmp, then swaps it in with FreeInk's replaceFile (old file ->
// .bak, tmp -> file, .bak removed). Read such a file after
// SDCardManager::recoverWrittenFile(path). False if anything failed.
bool sdWriteSafely(const char* path, const uint8_t* data, size_t length);

// Makes `folder` if it's missing, marked hidden (for Windows' file lists).
bool sdMakeHiddenFolder(const char* folder);

}  // namespace tome
