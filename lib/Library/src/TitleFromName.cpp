#include "TitleFromName.h"

#include <cctype>
#include <cstring>

#include "BookState.h"  // copyTitle

namespace tome {

namespace {
bool sameNoCase(const char* a, const char* b, size_t n) {
  for (size_t i = 0; i < n; ++i) {
    if (tolower(static_cast<unsigned char>(a[i])) != tolower(static_cast<unsigned char>(b[i]))) return false;
  }
  return true;
}
}  // namespace

bool preferFileName(char* title, size_t size, const char* fileName, const char* author) {
  const size_t titleLen = strlen(title);
  if (titleLen == 0 || size == 0) return false;
  char base[256];
  size_t n = strlen(fileName);
  if (n >= sizeof(base)) return false;
  memcpy(base, fileName, n + 1);
  // The extension.
  if (const char* dot = strrchr(base, '.')) n = static_cast<size_t>(dot - base);
  base[n] = '\0';
  // " - <author>" at the end (the first creator, or all of them).
  if (author != nullptr && author[0] != '\0') {
    const char* dash = nullptr;
    for (const char* p = strstr(base, " - "); p != nullptr; p = strstr(p + 1, " - ")) dash = p;
    if (dash != nullptr) {
      const char* who = dash + 3;
      const size_t whoLen = strlen(who);
      const bool isAuthor = whoLen > 0 && strlen(author) >= whoLen && sameNoCase(who, author, whoLen) &&
                            (author[whoLen] == '\0' || author[whoLen] == ',');
      if (isAuthor) n = static_cast<size_t>(dash - base);
    }
  }
  while (n > 0 && base[n - 1] == ' ') --n;
  base[n] = '\0';
  // Starts with the title, then more after a word break.
  if (n <= titleLen || !sameNoCase(base, title, titleLen)) return false;
  const unsigned char next = static_cast<unsigned char>(base[titleLen]);
  if (isalnum(next)) return false;  // "Shadows..." doesn't start with "Shadow"
  copyTitle(base, title, size);
  return true;
}

}  // namespace tome
