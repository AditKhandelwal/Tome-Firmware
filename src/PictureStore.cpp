#include "PictureStore.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <SDCardManager.h>

#include <cstring>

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

// Read a whole picture of this kind from an open file into `bits`. Works for
// both file types (LittleFS File, SdFat FsFile): `seek` hides the one
// difference. nullptr if it worked, else what's wrong.
template <class F, class Seek>
const char* readPicture(F& f, Seek seek, PictureKind kind, uint8_t* bits, Bitmap& out) {
  uint8_t header[kBmpHeaderMax];
  const int got = static_cast<int>(f.read(header, sizeof(header)));
  BmpInfo info;
  const char* bad = checkHeader(header, got > 0 ? got : 0, kind, info);
  if (bad != nullptr) return bad;
  uint8_t row[64];  // a stored row: at most 480 px = 60 bytes
  for (int y = 0; y < info.height; ++y) {
    if (!seek(f, info.rowOffset(y)) ||
        static_cast<int>(f.read(row, info.storedRowBytes)) != info.storedRowBytes) {
      return "File cut short";
    }
    convertBmpRow(info, row, bits + y * info.bitmapRowBytes());
  }
  out = Bitmap{info.width, info.height, bits};
  return nullptr;
}

bool seekFlash(File& f, uint32_t pos) { return f.seek(pos); }
bool seekCard(FsFile& f, uint32_t pos) { return f.seekSet(pos); }

// "cover.bmp" from "/tome/images/cover.bmp".
const char* baseName(const char* path) {
  const char* slash = strrchr(path, '/');
  return slash ? slash + 1 : path;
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
  // Remember which file it was, for the picker's "In use". Not critical: if
  // this write is lost, the picture still works, the picker just can't say.
  char namePath[16];
  flashPath(kind, "name", namePath, sizeof(namePath));
  File name = LittleFS.open(namePath, "w");
  if (name) {
    name.print(baseName(sdPath));
    name.close();
  }
  if (kind == PictureKind::Sleep) setSleepCover(PictureLibrary::SleepCover::None, "");  // a picture, not a cover
  Serial.printf("PICTURES %s <- %s in %lu ms\n", pictureName(kind), sdPath,
                static_cast<unsigned long>(millis() - start));
  return nullptr;
}

void PictureStore::useBuiltIn(PictureKind kind) {
  if (!mounted_) return;
  char path[16];
  flashPath(kind, "bmp", path, sizeof(path));
  LittleFS.remove(path);
  flashPath(kind, "name", path, sizeof(path));
  LittleFS.remove(path);
  if (kind == PictureKind::Sleep) setSleepCover(PictureLibrary::SleepCover::None, "");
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
  if (const char* bad = readPicture(f, seekFlash, kind, bits, out)) {
    Serial.printf("PICTURES %s in flash is bad (%s): built-in\n", pictureName(kind), bad);
    return false;
  }
  Serial.printf("PICTURES %s loaded in %lu ms\n", pictureName(kind), static_cast<unsigned long>(millis() - start));
  return true;
}

void PictureStore::current(PictureKind kind, char* out, size_t size) {
  if (size == 0) return;
  out[0] = '\0';
  char path[16];
  flashPath(kind, "bmp", path, sizeof(path));
  if (!mounted_ || !LittleFS.exists(path)) return;  // built-in
  flashPath(kind, "name", path, sizeof(path));
  File f = LittleFS.open(path, "r");
  if (!f) return;
  const size_t n = f.read(reinterpret_cast<uint8_t*>(out), size - 1);
  out[n] = '\0';
}

const char* PictureStore::problemOnCard(PictureKind kind, const char* sdPath) {
  FsFile f = SDCardManager::getInstance().open(sdPath);
  if (!f || f.isDir()) return "Can't be opened";
  uint8_t header[kBmpHeaderMax];
  const int got = f.read(header, sizeof(header));
  BmpInfo info;
  return checkHeader(header, got > 0 ? got : 0, kind, info);
}

namespace {
constexpr char kSleepChoicePath[] = "/sleep.cover";
constexpr char kSleepChoiceTmp[] = "/sleep.cotmp";

const char* coverPath(PictureStore::CoverSlot slot) {
  return slot == PictureStore::CoverSlot::Home ? "/bookcover.bin" : "/sleepcover.bin";
}
const char* coverTmp(PictureStore::CoverSlot slot) {
  return slot == PictureStore::CoverSlot::Home ? "/bookcover.tmp" : "/sleepcover.tmp";
}

// Writes `path` through `tmp`, then renames it over the old one.
bool writeFlashSafely(const char* path, const char* tmp, const uint8_t* data, size_t length) {
  File out = LittleFS.open(tmp, "w");
  if (!out) return false;
  const bool written = out.write(data, length) == length;
  out.close();
  if (!written) {
    LittleFS.remove(tmp);
    return false;
  }
  if (!LittleFS.rename(tmp, path)) {  // see use(): rename may not replace
    LittleFS.remove(path);
    if (!LittleFS.rename(tmp, path)) return false;
  }
  return true;
}
}  // namespace

bool PictureStore::saveBookCover(CoverSlot slot, const uint8_t* data, size_t length) {
  return mounted_ && writeFlashSafely(coverPath(slot), coverTmp(slot), data, length);
}

size_t PictureStore::loadBookCover(CoverSlot slot, uint8_t* out, size_t room) {
  if (!mounted_ || !LittleFS.exists(coverPath(slot))) return 0;
  File f = LittleFS.open(coverPath(slot), "r");
  if (!f) return 0;
  const size_t n = f.read(out, room);
  f.close();
  return n;
}

void PictureStore::removeBookCover(CoverSlot slot) {
  if (mounted_ && LittleFS.exists(coverPath(slot))) LittleFS.remove(coverPath(slot));
}

PictureLibrary::SleepCover PictureStore::sleepCover(char* pinnedName, size_t size) {
  if (size > 0) pinnedName[0] = '\0';
  if (!mounted_ || !LittleFS.exists(kSleepChoicePath)) return PictureLibrary::SleepCover::None;
  File f = LittleFS.open(kSleepChoicePath, "r");
  if (!f) return PictureLibrary::SleepCover::None;
  char text[8 + DirEntry::kNameMax] = "";
  const size_t n = f.read(reinterpret_cast<uint8_t*>(text), sizeof(text) - 1);
  f.close();
  text[n] = '\0';
  if (strcmp(text, "current") == 0) return PictureLibrary::SleepCover::Current;
  if (strncmp(text, "pin\n", 4) == 0 && text[4] != '\0') {
    snprintf(pinnedName, size, "%s", text + 4);
    return PictureLibrary::SleepCover::Pinned;
  }
  return PictureLibrary::SleepCover::None;
}

void PictureStore::setSleepCover(PictureLibrary::SleepCover choice, const char* pinnedName) {
  if (!mounted_) return;
  if (choice == PictureLibrary::SleepCover::None) {
    if (LittleFS.exists(kSleepChoicePath)) LittleFS.remove(kSleepChoicePath);
    return;
  }
  char text[8 + DirEntry::kNameMax];
  const int n = choice == PictureLibrary::SleepCover::Current ? snprintf(text, sizeof(text), "current")
                                                              : snprintf(text, sizeof(text), "pin\n%s", pinnedName);
  writeFlashSafely(kSleepChoicePath, kSleepChoiceTmp, reinterpret_cast<const uint8_t*>(text),
                   static_cast<size_t>(n < static_cast<int>(sizeof(text)) ? n : sizeof(text) - 1));
  Serial.printf("PICTURES sleep <- %s cover%s%s\n", choice == PictureLibrary::SleepCover::Current ? "current" : "pinned",
                choice == PictureLibrary::SleepCover::Pinned ? " " : "", choice == PictureLibrary::SleepCover::Pinned ? pinnedName : "");
}

bool PictureStore::loadFromCard(PictureKind kind, const char* sdPath, uint8_t* bits, Bitmap& out) {
  if (bits == nullptr) return false;
  const uint32_t start = millis();
  FsFile f = SDCardManager::getInstance().open(sdPath);
  if (!f) return false;
  const char* bad = readPicture(f, seekCard, kind, bits, out);
  Serial.printf("PICTURES preview %s: %s in %lu ms\n", sdPath, bad ? bad : "ok",
                static_cast<unsigned long>(millis() - start));
  return bad == nullptr;
}

}  // namespace tome
