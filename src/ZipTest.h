// ZipTest: EPUB step 6a, a measuring test (device only).
//
// Opens a ZIP (an EPUB) on the card, reads its file list, then decompresses
// every file inside into PSRAM and checks its CRC, logging how long the card
// reads and the decompressing take. Started over serial:
//   ZIPTEST /tome/books/Some Book.epub
//
// Remove (or fold into a self-test) once EPUBs open in the reader.

#pragma once

#include "SdFileSource.h"

namespace tome {

void runZipTest(const char* path, SdFileSource& card);

// EPUB step 6b: EPUBINFO <path> reads the book's container, package and
// contents and prints title, author, cover, chapters and contents, timed.
void runEpubInfo(const char* path, SdFileSource& card);

// EPUB step 6c: EPUBREAD <chapter> <path> unzips one chapter, converts its
// HTML to marked text (logging the time and what came out) and returns it in
// PSRAM for the reading screen. nullptr (reason logged) if it couldn't.
// The text stays valid until the next call.
const uint8_t* loadEpubChapter(const char* line, uint32_t* length, char* title, size_t titleSize);

}  // namespace tome
