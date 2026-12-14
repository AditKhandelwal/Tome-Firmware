#include "FileNames.h"

#include <cctype>
#include <cstdio>
#include <cstring>

namespace tome {

bool hasExtension(const char* name, const char* ext) {
  const size_t nameLen = strlen(name);
  const size_t extLen = strlen(ext);
  if (extLen > nameLen) return false;
  const char* tail = name + (nameLen - extLen);
  for (size_t i = 0; i < extLen; ++i) {
    // Cast to unsigned char first: tolower() on a negative char (any byte of a
    // UTF-8 name above 127) is undefined behaviour.
    if (tolower(static_cast<unsigned char>(tail[i])) != tolower(static_cast<unsigned char>(ext[i])))
      return false;
  }
  return true;
}

bool isHiddenName(const char* name) {
  return name[0] == '.' || strcmp(name, "System Volume Information") == 0;
}

void formatSize(uint64_t bytes, char* out, size_t outSize) {
  static const char* const kUnits[] = {"B", "KB", "MB", "GB", "TB"};
  if (bytes < 1024) {
    snprintf(out, outSize, "%u B", static_cast<unsigned>(bytes));
    return;
  }
  // Work in tenths so the result has one decimal place without floating point.
  uint64_t tenths = bytes * 10;
  int unit = 0;
  while (tenths >= 1024 * 10 && unit < 4) {
    tenths /= 1024;
    ++unit;
  }
  snprintf(out, outSize, "%u.%u %s", static_cast<unsigned>(tenths / 10),
           static_cast<unsigned>(tenths % 10), kUnits[unit]);
}

uint32_t nameHash(const char* name) {
  uint32_t h = 2166136261u;  // FNV-1a offset basis
  for (const unsigned char* p = reinterpret_cast<const unsigned char*>(name); *p; ++p) {
    h ^= *p;
    h *= 16777619u;  // FNV prime
  }
  return h;
}

bool appendPath(char* path, size_t cap, size_t& len, const char* name) {
  const bool atRoot = (len == 1 && path[0] == '/');
  const size_t nameLen = strlen(name);
  const size_t needed = len + (atRoot ? 0 : 1) + nameLen + 1;  // + slash + name + '\0'
  if (needed > cap) return false;
  if (!atRoot) path[len++] = '/';
  memcpy(path + len, name, nameLen + 1);
  len += nameLen;
  return true;
}

bool parentPath(char* path, size_t& len) {
  if (len <= 1) return false;  // "/" (or empty): nowhere to go
  size_t cut = len - 1;
  while (cut > 0 && path[cut] != '/') --cut;
  len = cut == 0 ? 1 : cut;  // "/Books" -> "/" keeps the root slash
  path[len] = '\0';
  return true;
}

}  // namespace tome
