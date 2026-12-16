#include "SdBookshelf.h"

#include <Arduino.h>
#include <Preferences.h>
#include <SDCardManager.h>

#include <cstdio>
#include <cstring>

#include "CalendarTime.h"
#include "FileNames.h"

namespace tome {

namespace {

constexpr char kBooksFolder[] = "/tome/books";
constexpr char kStateFolder[] = "/tome/.state";
constexpr char kNvsNamespace[] = "tome";
constexpr char kNvsCurrentName[] = "bookName";
constexpr char kNvsCurrentTitle[] = "bookTitle";
constexpr char kNvsCurrentPercent[] = "bookPct";

bool isTextBook(const DirEntry& e) { return !e.isDir && hasExtension(e.name, ".txt"); }

// "Shadow Slave.txt" -> "Shadow Slave".
void titleFromName(const char* name, char* out, size_t size) {
  copyTitle(name, out, size);
  char* dot = strrchr(out, '.');
  if (dot != nullptr && dot != out) *dot = '\0';
}

}  // namespace

uint32_t SdBookshelf::now() const {
  if (!status_.timeValid) return 0;
  const int64_t seconds = toEpochSeconds(status_.now);
  return seconds > 0 ? static_cast<uint32_t>(seconds) : 0;
}

void SdBookshelf::loadCurrent() {
  Preferences store;
  if (!store.begin(kNvsNamespace, /*readOnly=*/true)) return;
  store.getString(kNvsCurrentName, currentName_, sizeof(currentName_));
  store.getString(kNvsCurrentTitle, currentTitle_, sizeof(currentTitle_));
  currentPercent_ = store.getChar(kNvsCurrentPercent, -1);
  store.end();
}

Bookshelf::Status SdBookshelf::refresh() {
  const FileSource::Status listed = card_.list(kBooksFolder, listing_);
  switch (listed) {
    case FileSource::Status::NoCard:
      listing_.clear();
      return Status::NoCard;
    case FileSource::Status::CardError:
      listing_.clear();
      return Status::CardError;
    case FileSource::Status::NotFound:
      listing_.clear();
      return Status::NoFolder;
    case FileSource::Status::Ok:
      break;
  }
  listing_.keepOnly(isTextBook);
  recentLoaded_ = false;  // read it again: the card may have been swapped
  loadRecent();
  libraryOrder(listing_, recent_, order_);
  memset(percents_, -2, sizeof(percents_));
  return Status::Ok;
}

const char* SdBookshelf::title(int i) {
  static char out[BookState::kTitleMax + 1];
  titleFromName(listing_.at(order_[i]).name, out, sizeof(out));
  return out;
}

int SdBookshelf::percent(int i) {
  if (i < 0 || i >= 1000) return -1;
  if (percents_[i] == -2) {
    // The id needs the file's last-changed time: open it to read that.
    const DirEntry& e = listing_.at(order_[i]);
    char path[200];
    snprintf(path, sizeof(path), "%s/%s", kBooksFolder, e.name);
    FsFile f = SDCardManager::getInstance().open(path);
    int result = -1;
    if (f) {
      uint16_t date = 0, time = 0;
      f.getModifyDateTime(&date, &time);
      char id[kBookIdChars];
      bookId(e.name, f.fileSize(), (static_cast<uint32_t>(date) << 16) | time, id);
      f.close();
      BookState s;
      if (readState(id, s)) result = s.percent();
    }
    percents_[i] = static_cast<int8_t>(result);
  }
  return percents_[i];
}

bool SdBookshelf::open(int i) { return openByName(listing_.at(order_[i]).name); }

bool SdBookshelf::openCurrent() {
  if (currentName_[0] == '\0') return false;
  if (card_.mount() != FileSource::Status::Ok) return false;
  return openByName(currentName_);
}

bool SdBookshelf::openByName(const char* name) {
  char nameCopy[DirEntry::kNameMax];
  copyTitle(name, nameCopy, sizeof(nameCopy));  // `name` may point into the listing or currentName_
  char path[200];
  snprintf(path, sizeof(path), "%s/%s", kBooksFolder, nameCopy);
  const uint32_t start = millis();
  bookOpen_ = false;
  if (!book_.open(path)) return false;

  // Which book is it exactly? Name + size + last-changed time.
  uint16_t date = 0, time = 0;
  book_.modifyDateTime(&date, &time);
  bookId(nameCopy, book_.size(), (static_cast<uint32_t>(date) << 16) | time, currentId_);

  // Its saved state, or a fresh one.
  if (!readState(currentId_, state_)) {
    state_ = BookState{};
    state_.firstOpened = now();
    titleFromName(nameCopy, state_.title, sizeof(state_.title));
  }
  state_.bookSize = book_.size();
  state_.lastOpened = now();
  if (state_.position >= state_.bookSize) state_.position = 0;  // a finished or changed book: from the start
  writeState(currentId_, state_);

  // The recent list and the current book.
  loadRecent();
  recent_.touch(nameCopy);
  saveRecent();
  copyTitle(nameCopy, currentName_, sizeof(currentName_));
  copyTitle(state_.title, currentTitle_, sizeof(currentTitle_));
  Preferences store;
  if (store.begin(kNvsNamespace, /*readOnly=*/false)) {
    store.putString(kNvsCurrentName, currentName_);
    store.putString(kNvsCurrentTitle, currentTitle_);
    store.end();
  }
  currentPercent_ = -2;  // differs from any real value: rememberPercent() writes it
  rememberPercent();

  reader_.setGlyphs(loadFont_());
  reader_.setIndentParagraphs(false);  // .txt: as the file has it
  reader_.openBook(&book_, currentTitle_, state_.position);
  bookOpen_ = true;
  Serial.printf("BOOK open %s (id %s, %lu bytes) at byte %lu in %lu ms\n", path, currentId_,
                static_cast<unsigned long>(book_.size()), static_cast<unsigned long>(state_.position),
                static_cast<unsigned long>(millis() - start));
  return true;
}

void SdBookshelf::savePosition(uint32_t position) {
  if (!bookOpen_ || position == state_.position) return;
  state_.position = position;
  state_.lastOpened = now();
  const uint32_t start = millis();
  const bool ok = writeState(currentId_, state_);
  rememberPercent();
  Serial.printf("BOOK saved byte %lu %s in %lu ms\n", static_cast<unsigned long>(position), ok ? "ok" : "FAILED",
                static_cast<unsigned long>(millis() - start));
}

// NVS only when the whole percent changes (~100 writes a book), not every
// turn: NVS lives in flash, which wears with writes.
void SdBookshelf::rememberPercent() {
  const int pct = state_.percent();
  if (pct == currentPercent_) return;
  currentPercent_ = pct;
  Preferences store;
  if (store.begin(kNvsNamespace, /*readOnly=*/false)) {
    store.putChar(kNvsCurrentPercent, static_cast<int8_t>(pct));
    store.end();
  }
}

bool SdBookshelf::readState(const char* id, BookState& out) {
  char path[64];
  snprintf(path, sizeof(path), "%s/%s.book", kStateFolder, id);
  SDCardManager& sd = SDCardManager::getInstance();
  sd.recoverWrittenFile(path);  // a power cut mid-replace left the old one as .bak: put it back
  FsFile f = sd.open(path);
  if (!f) return false;
  uint8_t bytes[kBookStateMaxBytes];
  const int n = f.read(bytes, sizeof(bytes));
  f.close();
  return n > 0 && decodeBookState(bytes, static_cast<size_t>(n), out);
}

bool SdBookshelf::writeState(const char* id, const BookState& state) {
  char path[64];
  snprintf(path, sizeof(path), "%s/%s.book", kStateFolder, id);
  uint8_t bytes[kBookStateMaxBytes];
  return writeSafely(path, bytes, encodeBookState(state, bytes));
}

void SdBookshelf::loadRecent() {
  if (recentLoaded_) return;
  recent_ = RecentBooks{};
  char path[64];
  snprintf(path, sizeof(path), "%s/recent", kStateFolder);
  SDCardManager& sd = SDCardManager::getInstance();
  sd.recoverWrittenFile(path);
  FsFile f = sd.open(path);
  if (f) {
    static uint8_t bytes[RecentBooks::kMaxBytes];  // ~2.6 KB: not on loop()'s small stack
    const int n = f.read(bytes, sizeof(bytes));
    f.close();
    if (n > 0) recent_.decode(bytes, static_cast<size_t>(n));
  }
  recentLoaded_ = true;
}

void SdBookshelf::saveRecent() {
  char path[64];
  snprintf(path, sizeof(path), "%s/recent", kStateFolder);
  static uint8_t bytes[RecentBooks::kMaxBytes];
  writeSafely(path, bytes, recent_.encode(bytes));
}

bool SdBookshelf::ensureStateFolder() {
  if (stateFolderReady_) return true;
  SDCardManager& sd = SDCardManager::getInstance();
  if (!sd.exists(kStateFolder) && !sd.mkdir(kStateFolder)) return false;
  FsFile dir = sd.open(kStateFolder);
  if (dir) {
    dir.attrib(FS_ATTRIB_HIDDEN);  // hidden in Windows' file lists too (dot names already are on Mac/Linux)
    dir.close();
  }
  stateFolderReady_ = true;
  return true;
}

bool SdBookshelf::writeSafely(const char* path, const uint8_t* data, size_t length) {
  if (!ensureStateFolder()) return false;
  SDCardManager& sd = SDCardManager::getInstance();
  char tmp[72];
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  FsFile f = sd.open(tmp, O_WRONLY | O_CREAT | O_TRUNC);
  if (!f) return false;
  const bool written = f.write(data, length) == length && f.sync();
  f.close();
  if (!written) {
    sd.remove(tmp);
    return false;
  }
  // FreeInk: old file -> .bak, tmp -> file, remove .bak. A power cut at any
  // point leaves a complete file (or a .bak that recoverWrittenFile restores).
  if (!sd.replaceFile(tmp, path)) {
    sd.remove(tmp);
    return false;
  }
  return true;
}

}  // namespace tome
