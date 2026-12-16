// EpubPath: turning a link inside an EPUB into the name of a file in its ZIP.
//
// Links are relative to the file they're in: in "OEBPS/content.opf",
// href="Text/ch%201.xhtml#start" means the ZIP entry "OEBPS/Text/ch 1.xhtml",
// at the spot named "start".
//
// Plain C++ only.

#pragma once

#include <cstddef>

namespace tome {

// `baseDir` is a folder inside the ZIP ("" for the top, else no trailing
// '/'). Percent-decodes `href`, removes "." and ".." parts, and splits off
// "#fragment" (into `fragment`, may be null). False if it doesn't fit or
// climbs above the top.
bool resolveHref(const char* baseDir, const char* href, char* out, size_t outSize, char* fragment,
                 size_t fragmentSize);

// The folder part of a ZIP path: "OEBPS/content.opf" -> "OEBPS", "a.opf" -> "".
void directoryOf(const char* path, char* out, size_t outSize);

}  // namespace tome
