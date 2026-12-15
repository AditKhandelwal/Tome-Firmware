#include "PictureStore.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <SDCardManager.h>

#include "BmpFormat.h"

namespace tome {

namespace {

// "/home.bmp" or "/sleep.bmp" (and .tmp while copying).
void flashPath(PictureKind kind, const char* ext, char* out, size_t size) {
  snprintf(out, size, "/%s.%s", pictureName(kind), ext);
}

// Is this header a picture of exactly the right size for `kind`?
const char* checkHeader(const uint8_t* header, size_t len, PictureKind kind, BmpInfo& info) {
  const BmpError error = parseBmpHeader(header, len, info);
  if (error != BmpError::Ok) return bmpErrorText(error);
  if (info.width != pictureWidth(kind) || info.height != pictureHeight(kind)) return "Wrong size";
  return nullptr;
}

}  // namespace

bool PictureStore::begin() {
  const uint32_t start = millis();
  mounted_ = LittleFS.begin(/*formatOnFail=*/false);
  if (!mounted_) {
    // Blank (never used) or damaged: format it. Only pictures live here, and
    // they can be chosen again.
    Serial.println("PICTURES flash not formatted: formatting");
    mounted_ = LittleFS.format() && LittleFS.begin(false);
  }
  Serial.printf("PICTURES flash %s in %lu ms (%u KB used of %u KB)\n", mounted_ ? "mounted" : "FAILED",
                static_cast<unsigned long>(millis() - start),
                mounted_ ? static_cast<unsigned>(LittleFS.usedBytes() / 1024) : 0,
                mounted_ ? static_cast<unsigned>(LittleFS.totalBytes() / 1024) : 0);
  return mounted_;
}

const char* PictureStore::use(PictureKind kind, const char* sdPath, SdFileSource& card) {
  if (!mounted_) return "Flash not mounted";
  if (card.mount() != FileSource::Status::Ok) return "No SD card";
  const uint32_t start = millis();

  FsFile in = SDCardManager::getInstance().open(sdPath);
  if (!in || in.isDir()) return "File not found";
  uint8_t header[kBmpHeaderMax];
  const int got = in.read(header, sizeof(header));
  BmpInfo info;
  const char* bad = checkHeader(header, got > 0 ? got : 0, kind, info);
  if (bad != nullptr) return bad;
  const uint32_t needed = info.rowOffset(info.bottomUp ? 0 : info.height - 1) + info.storedRowBytes;
  if (in.fileSize() < needed) return "File cut short";

  char tmp[16], final[16];
  flashPath(kind, "tmp", tmp, sizeof(tmp));
  flashPath(kind, "bmp", final, sizeof(final));
  File out = LittleFS.open(tmp, "w");
  if (!out) return "Can't write flash";
  in.seekSet(0);
  uint8_t chunk[2048];
  bool ok = true;
  int n;
  while ((n = in.read(chunk, sizeof(chunk))) > 0) {
    if (out.write(chunk, n) != static_cast<size_t>(n)) {
      ok = false;
      break;
    }
  }
  out.close();
  in.close();
  if (!ok || n < 0) {
    LittleFS.remove(tmp);
    return "Copy failed";
  }
  // Switch to the new copy in one step. If rename won't replace an existing
  // file, remove the old one first (then a power cut right here = built-in).
  if (!LittleFS.rename(tmp, final)) {
    Serial.println("PICTURES rename over the old file failed: removing it first");
    LittleFS.remove(final);
    if (!LittleFS.rename(tmp, final)) return "Can't write flash";
  }
  Serial.printf("PICTURES %s <- %s in %lu ms\n", pictureName(kind), sdPath,
                static_cast<unsigned long>(millis() - start));
  return nullptr;
}

void PictureStore::useBuiltIn(PictureKind kind) {
  if (!mounted_) return;
  char path[16];
  flashPath(kind, "bmp", path, sizeof(path));
  LittleFS.remove(path);
  Serial.printf("PICTURES %s <- built-in\n", pictureName(kind));
}

bool PictureStore::load(PictureKind kind, uint8_t* bits, Bitmap& out) {
  if (!mounted_ || bits == nullptr) return false;
  char path[16];
  flashPath(kind, "bmp", path, sizeof(path));
  if (!LittleFS.exists(path)) return false;
  const uint32_t start = millis();
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  uint8_t header[kBmpHeaderMax];
  const int got = f.read(header, sizeof(header));
  BmpInfo info;
  const char* bad = checkHeader(header, got > 0 ? got : 0, kind, info);
  if (bad != nullptr) {
    Serial.printf("PICTURES %s in flash is bad (%s): built-in\n", pictureName(kind), bad);
    return false;
  }
  uint8_t row[64];  // a stored row: at most 480 px = 60 bytes
  for (int y = 0; y < info.height; ++y) {
    if (!f.seek(info.rowOffset(y)) || f.read(row, info.storedRowBytes) != static_cast<size_t>(info.storedRowBytes)) {
      Serial.printf("PICTURES %s in flash is cut short: built-in\n", pictureName(kind));
      return false;
    }
    convertBmpRow(info, row, bits + y * info.bitmapRowBytes());
  }
  out = Bitmap{info.width, info.height, bits};
  Serial.printf("PICTURES %s loaded in %lu ms\n", pictureName(kind), static_cast<unsigned long>(millis() - start));
  return true;
}

}  // namespace tome
