#include "SdPictureLibrary.h"

#include <cstdio>

#include "FileNames.h"

namespace tome {

namespace {

bool isPictureFile(const DirEntry& e) { return !e.isDir && hasExtension(e.name, ".bmp"); }

}  // namespace

void SdPictureLibrary::pathOf(PictureKind kind, const char* name, char* out, size_t size) {
  snprintf(out, size, "%s/%s", pictureFolder(kind), name);
}

FileSource::Status SdPictureLibrary::list(PictureKind kind, DirListing& out) {
  const FileSource::Status status = card_.list(pictureFolder(kind), out);
  out.keepOnly(isPictureFile);  // already A-Z: keepOnly keeps the order
  return status;
}

const char* SdPictureLibrary::problem(PictureKind kind, const char* name) {
  char path[DirEntry::kNameMax + 16];
  pathOf(kind, name, path, sizeof(path));
  return PictureStore::problemOnCard(kind, path);
}

bool SdPictureLibrary::load(PictureKind kind, const char* name, uint8_t* bits, Bitmap& out) {
  char path[DirEntry::kNameMax + 16];
  pathOf(kind, name, path, sizeof(path));
  return PictureStore::loadFromCard(kind, path, bits, out);
}

const char* SdPictureLibrary::use(PictureKind kind, const char* name) {
  char path[DirEntry::kNameMax + 16];
  pathOf(kind, name, path, sizeof(path));
  const char* why = store_.use(kind, path, card_);
  if (why == nullptr && changed_ != nullptr) changed_(kind);
  return why;
}

void SdPictureLibrary::useBuiltIn(PictureKind kind) {
  store_.useBuiltIn(kind);
  if (changed_ != nullptr) changed_(kind);
}

}  // namespace tome
