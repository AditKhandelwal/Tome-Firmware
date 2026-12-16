// TitleFromName: a better title from the file name, for books whose own
// title only names the series ("Shadow Slave" in every volume).
//
// The file name wins only when it STARTS with the book's title and adds
// more after a word break; a " - <author>" ending is cut off first:
//   "Shadow Slave Vol3 - Guiltythree.epub" + "Shadow Slave" -> "Shadow Slave Vol3"
//   "Rowling J.K. - 1. Harry Potter....epub" + "Harry Potter..." -> unchanged
// So a messy file name never replaces a good title.
//
// Plain C++ only.

#pragma once

#include <cstddef>

namespace tome {

// `title` is changed in place (size = its buffer). `fileName` without the
// folder; `author` = the book's creators (", "-joined), may be "".
// True if the file name was used.
bool preferFileName(char* title, size_t size, const char* fileName, const char* author);

}  // namespace tome
