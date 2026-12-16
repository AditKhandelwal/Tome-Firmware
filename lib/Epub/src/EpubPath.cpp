#include "EpubPath.h"

#include <cstring>

namespace tome {

namespace {

int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

}  // namespace

void directoryOf(const char* path, char* out, size_t outSize) {
  if (outSize == 0) return;
  const char* slash = strrchr(path, '/');
  size_t n = slash ? static_cast<size_t>(slash - path) : 0;
  if (n >= outSize) n = outSize - 1;
  memcpy(out, path, n);
  out[n] = '\0';
}

bool resolveHref(const char* baseDir, const char* href, char* out, size_t outSize, char* fragment,
                 size_t fragmentSize) {
  if (fragment != nullptr && fragmentSize > 0) fragment[0] = '\0';
  if (outSize == 0) return false;

  // 1. "base/href", percent-decoded, fragment split off. A link starting
  //    with '/' is from the top (not allowed by EPUB 3, but seen).
  size_t n = 0;
  const char* h = href;
  if (*h == '/') {
    while (*h == '/') ++h;
  } else if (baseDir[0] != '\0') {
    const size_t b = strlen(baseDir);
    if (b + 1 >= outSize) return false;
    memcpy(out, baseDir, b);
    out[b] = '/';
    n = b + 1;
  }
  for (; *h && *h != '#'; ++h) {
    char c = *h;
    if (c == '%' && hexValue(h[1]) >= 0 && hexValue(h[2]) >= 0) {
      c = static_cast<char>(hexValue(h[1]) * 16 + hexValue(h[2]));
      h += 2;
    }
    if (n + 1 >= outSize) return false;
    out[n++] = c;
  }
  out[n] = '\0';
  if (*h == '#' && fragment != nullptr && fragmentSize > 0) {
    const size_t f = strlen(h + 1);
    if (f >= fragmentSize) return false;
    memcpy(fragment, h + 1, f + 1);
  }

  // 2. Remove "." and "x/.." parts, in place, one segment at a time.
  size_t w = 0;  // write position
  size_t r = 0;  // read position
  while (r < n) {
    size_t segEnd = r;
    while (segEnd < n && out[segEnd] != '/') ++segEnd;
    const size_t segLength = segEnd - r;
    if (segLength == 0 || (segLength == 1 && out[r] == '.')) {
      // "" (a doubled '/') or ".": drop
    } else if (segLength == 2 && out[r] == '.' && out[r + 1] == '.') {
      if (w == 0) return false;  // above the top
      // Back to just after the previous '/' in what's written.
      --w;  // the '/' after the last kept segment
      while (w > 0 && out[w - 1] != '/') --w;
    } else {
      memmove(out + w, out + r, segLength);
      w += segLength;
      if (segEnd < n) out[w++] = '/';
    }
    r = segEnd + 1;
  }
  if (w > 0 && out[w - 1] == '/') --w;
  out[w] = '\0';
  return w > 0;
}

}  // namespace tome
