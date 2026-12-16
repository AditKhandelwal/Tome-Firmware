#include "SdBookshelf.h"

#include <Arduino.h>
#include <Preferences.h>
#include <SDCardManager.h>
#include <esp_heap_caps.h>

#include <new>  // placement new

#include "SdSafeWrite.h"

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
constexpr char kNvsCurrentChapter[] = "bookChap";
constexpr char kNvsCurrentAuthor[] = "bookAuthor";

bool isBook(const DirEntry& e) { return !e.isDir && (hasExtension(e.name, ".txt") || hasExtension(e.name, ".epub")); }
bool isEpub(const char* name) { return hasExtension(name, ".epub"); }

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
  store.getString(kNvsCurrentChapter, currentChapter_, sizeof(currentChapter_));
  store.getString(kNvsCurrentAuthor, currentAuthor_, sizeof(currentAuthor_));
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
  listing_.keepOnly(isBook);
  recentLoaded_ = false;  // read it again: the card may have been swapped
  loadRecent();
  libraryOrder(listing_, recent_, order_);
  memset(percents_, -2, sizeof(percents_));
  if (titles_ != nullptr) memset(titles_, 0, kTitleCacheRows * kTitleRoom);
  return Status::Ok;
}

void SdBookshelf::rowPath(int i, char* out, size_t size) const {
  snprintf(out, size, "%s/%s", kBooksFolder, listing_.at(order_[i]).name);
}

// The id of Library row i. It needs the file's last-changed time: open it to
// read that. `size` gets the file's size.
bool SdBookshelf::rowId(int i, char* id, uint32_t* size) {
  char path[200];
  rowPath(i, path, sizeof(path));
  FsFile f = SDCardManager::getInstance().open(path);
  if (!f) return false;
  uint16_t date = 0, time = 0;
  f.getModifyDateTime(&date, &time);
  *size = static_cast<uint32_t>(f.fileSize());
  bookId(listing_.at(order_[i]).name, *size, (static_cast<uint32_t>(date) << 16) | time, id);
  f.close();
  return true;
}

// The id and saved state of Library row i.
bool SdBookshelf::rowState(int i, char* id, BookState& state, uint32_t* size) {
  return rowId(i, id, size) && readState(id, state);
}

bool SdBookshelf::cover(int i, GrayImage& out) {
  if (covers_ == nullptr || i < 0 || i >= count() || !isEpub(listing_.at(order_[i]).name)) return false;
  char id[kBookIdChars];
  uint32_t size = 0;
  return rowId(i, id, &size) && covers_->load(id, out);
}

// --- Home's small cover ---

bool SdBookshelf::allocateHomeCover() {
  if (homeFile_ != nullptr) return true;
  const size_t gray = static_cast<size_t>(kHomeCoverWidth) * kHomeCoverHeight;
  auto* room = static_cast<uint8_t*>(
      heap_caps_malloc(kHomeCoverFileMax + gray + kHomeCoverBitsBytes, MALLOC_CAP_SPIRAM));
  if (room == nullptr) return false;
  homeFile_ = room;
  homeGray_ = room + kHomeCoverFileMax;
  homeBits_ = homeGray_ + gray;
  return true;
}

void SdBookshelf::loadHomeCover() {
  if (homeCoverLoaded_) return;
  homeCoverLoaded_ = true;
  homeCoverName_[0] = '\0';
  if (flash_ == nullptr || !allocateHomeCover()) return;
  const size_t n = flash_->loadBookCover(PictureStore::CoverSlot::Home, homeFile_, kHomeCoverFileMax);
  if (n > 0 && !decodeCoverBits(homeFile_, n, kHomeCoverWidth, kHomeCoverHeight, homeCoverName_, sizeof(homeCoverName_), homeCover_)) {
    homeCoverName_[0] = '\0';
  }
}

const Bitmap* SdBookshelf::currentCover() {
  loadHomeCover();
  if (homeCoverName_[0] == '\0' || strcmp(homeCoverName_, currentName_) != 0) return nullptr;
  return &homeCover_;
}

// After opening a book: make Home's copy of its cover, unless it's there
// already. The book's cover is made first if it's missing (the first time a
// book is opened: ~1 s more). No cover: Home's copy goes.
void SdBookshelf::updateHomeCover(const char* path) {
  loadHomeCover();
  if (flash_ == nullptr || homeFile_ == nullptr || strcmp(homeCoverName_, currentName_) == 0) return;
  const uint32_t start = millis();
  GrayImage cover;
  const bool haveCover = covers_ != nullptr && coverBook_ != nullptr && isEpub(currentName_) &&
                         covers_->ensure(*coverBook_, path, currentId_) != CoverMaker::Result::Failed &&
                         covers_->load(currentId_, cover);
  if (!haveCover) {
    flash_->removeBookCover(PictureStore::CoverSlot::Home);
    homeCoverName_[0] = '\0';
    return;
  }
  GrayImage small;
  small.width = kHomeCoverWidth;
  small.height = kHomeCoverHeight;
  small.pixels = homeGray_;
  fillCrop(cover, small);
  ditherToBits(small, homeBits_);
  const size_t n = encodeCoverBits(currentName_, Bitmap{kHomeCoverWidth, kHomeCoverHeight, homeBits_}, homeFile_);
  const bool saved = flash_->saveBookCover(PictureStore::CoverSlot::Home, homeFile_, n);
  // Use it from the file bytes, as a load would.
  if (!decodeCoverBits(homeFile_, n, kHomeCoverWidth, kHomeCoverHeight, homeCoverName_, sizeof(homeCoverName_), homeCover_)) homeCoverName_[0] = '\0';
  Serial.printf("HOMECOVER %s %s in %lu ms\n", currentName_, saved ? "saved" : "NOT SAVED (shown until restart)",
                static_cast<unsigned long>(millis() - start));
}

bool SdBookshelf::makeCover(int i) {
  if (covers_ == nullptr || coverBook_ == nullptr || i < 0 || i >= count() ||
      !isEpub(listing_.at(order_[i]).name)) {
    return false;  // .txt books keep the drawn placeholder
  }
  char id[kBookIdChars];
  uint32_t size = 0;
  if (!rowId(i, id, &size)) return false;
  char path[200];
  rowPath(i, path, sizeof(path));
  const CoverMaker::Result result = covers_->ensure(*coverBook_, path, id);
  return result == CoverMaker::Result::Made;
}

const char* SdBookshelf::title(int i) {
  static char out[BookState::kTitleMax + 1];
  const char* name = listing_.at(order_[i]).name;
  titleFromName(name, out, sizeof(out));
  if (!isEpub(name) || i < 0 || i >= kTitleCacheRows) return out;
  if (titles_ == nullptr) {
    titles_ = static_cast<char*>(heap_caps_calloc(kTitleCacheRows, kTitleRoom, MALLOC_CAP_SPIRAM));
    if (titles_ == nullptr) return out;
  }
  char* cached = titles_ + static_cast<size_t>(i) * kTitleRoom;
  if (cached[0] != '\0') return cached;
  // An EPUB's real title: saved with its state once read (option b: read
  // each new book's title the first time the Library lists it, ~45 ms).
  char id[kBookIdChars];
  BookState s;
  uint32_t size = 0;
  if (!rowState(i, id, s, &size) || s.title[0] == '\0') {
    char path[200];
    snprintf(path, sizeof(path), "%s/%s", kBooksFolder, name);
    char real[BookState::kTitleMax + 1];
    EpubBook& reader = coverBook_ != nullptr ? *coverBook_ : epub_;  // not the open book's
    if (size > 0 && reader.readTitle(path, real, sizeof(real)) && real[0] != '\0') {
      if (s.firstOpened == 0 && s.position == 0) s = BookState{};  // a new book: nothing opened yet
      copyTitle(real, s.title, sizeof(s.title));
      s.bookSize = size;
      writeState(id, s);
    } else {
      copyTitle(out, s.title, sizeof(s.title));  // unreadable: the file name
    }
  }
  copyTitle(s.title, cached, kTitleRoom);
  return cached;
}

int SdBookshelf::percent(int i) {
  if (i < 0 || i >= 1000) return -1;
  if (percents_[i] == -2) {
    char id[kBookIdChars];
    BookState s;
    uint32_t size = 0;
    // Never opened (no saved place yet): "New".
    percents_[i] = static_cast<int8_t>(rowState(i, id, s, &size) && s.lastOpened + s.position + s.chapter > 0
                                           ? s.percent()
                                           : -1);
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
  const bool epub = isEpub(nameCopy);
  if (!readState(currentId_, state_)) {
    state_ = BookState{};
    titleFromName(nameCopy, state_.title, sizeof(state_.title));
  }
  if (state_.firstOpened == 0) state_.firstOpened = now();
  state_.bookSize = book_.size();
  state_.lastOpened = now();
  if (epub) {
    // The EPUB itself: its info and chapters (the .txt reader isn't needed).
    book_.close();
    if (!epub_.open(path)) return false;
    char shown[BookState::kTitleMax + 1];
    epub_.shownTitle(path, shown, sizeof(shown));
    if (shown[0] != '\0') copyTitle(shown, state_.title, sizeof(state_.title));
    copyTitle(epub_.info().author(), currentAuthor_, sizeof(currentAuthor_));
    if (state_.chapter >= epub_.chapterCount()) state_.chapter = 0, state_.position = 0;
    state_.textFormat = EpubBook::kTextFormat;
  } else {
    epub_.close();
    currentAuthor_[0] = '\0';
    state_.chapter = 0;
    state_.textFormat = 0;
    state_.storedPercent = BookState::kPercentUnknown;
    if (state_.position >= state_.bookSize) state_.position = 0;  // a finished or changed book: from the start
  }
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
    store.putString(kNvsCurrentAuthor, currentAuthor_);
    store.end();
  }
  currentPercent_ = -2;  // differs from any real value: rememberPercent() writes it
  rememberPercent();
  rememberChapter();
  updateHomeCover(path);

  reader_.setGlyphs(loadFont_());
  if (epub) {
    reader_.setIndentParagraphs(true);
    if (!reader_.openChapters(&epub_, currentTitle_, state_.chapter, state_.position)) return false;
  } else {
    reader_.setIndentParagraphs(false);  // .txt: as the file has it
    reader_.openBook(&book_, currentTitle_, state_.position);
  }
  bookOpen_ = true;
  loadMarks();
  Serial.printf("BOOK open %s (id %s, %lu bytes) at byte %lu in %lu ms\n", path, currentId_,
                static_cast<unsigned long>(state_.bookSize), static_cast<unsigned long>(state_.position),
                static_cast<unsigned long>(millis() - start));
  return true;
}

void SdBookshelf::savePosition(uint32_t position, int chapter, int bookPercent) {
  if (!bookOpen_ || (position == state_.position && chapter == state_.chapter)) return;
  state_.position = position;
  state_.chapter = static_cast<uint16_t>(chapter);
  // EPUB: keep the reader's whole-book % (position alone can't give it).
  // .txt: position / size works, so leave it unknown.
  state_.storedPercent = epub_.isOpen() ? static_cast<uint8_t>(bookPercent) : BookState::kPercentUnknown;
  state_.lastOpened = now();
  const uint32_t start = millis();
  const bool ok = writeState(currentId_, state_);
  rememberPercent();
  rememberChapter();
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

// The Home card's chapter line. NVS only when the name changes (once a
// chapter), like the percent.
void SdBookshelf::rememberChapter() {
  char name[sizeof(currentChapter_)] = "";
  if (epub_.isOpen()) copyTitle(epub_.chapterName(state_.chapter), name, sizeof(name));
  if (strcmp(name, currentChapter_) == 0) return;
  copyTitle(name, currentChapter_, sizeof(currentChapter_));
  Preferences store;
  if (store.begin(kNvsNamespace, /*readOnly=*/false)) {
    store.putString(kNvsCurrentChapter, currentChapter_);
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

// The open book's bookmarks (/tome/.state/<id>.marks), read when it opens.
// No file or a damaged one: no marks.
Bookmarks* SdBookshelf::marks() {
  if (marks_ == nullptr) {
    void* room = heap_caps_malloc(sizeof(Bookmarks), MALLOC_CAP_SPIRAM);
    marksBytes_ = static_cast<uint8_t*>(heap_caps_malloc(kBookmarksMaxBytes, MALLOC_CAP_SPIRAM));
    if (room == nullptr || marksBytes_ == nullptr) {
      heap_caps_free(room);
      heap_caps_free(marksBytes_);
      marksBytes_ = nullptr;
      return nullptr;
    }
    marks_ = new (room) Bookmarks();  // build it in that memory ("placement new")
  }
  return marks_;
}

void SdBookshelf::loadMarks() {
  if (marks() == nullptr) return;
  marks_->clear();
  char path[64];
  snprintf(path, sizeof(path), "%s/%s.marks", kStateFolder, currentId_);
  SDCardManager& sd = SDCardManager::getInstance();
  sd.recoverWrittenFile(path);
  FsFile f = sd.open(path);
  if (!f) return;
  const int n = f.read(marksBytes_, kBookmarksMaxBytes);
  f.close();
  if (n <= 0 || !decodeBookmarks(marksBytes_, static_cast<size_t>(n), *marks_)) marks_->clear();
}

// After every add / remove: the whole small file, tmp-then-replace.
bool SdBookshelf::saveMarks() {
  if (!bookOpen_ || marks_ == nullptr) return false;
  char path[64];
  snprintf(path, sizeof(path), "%s/%s.marks", kStateFolder, currentId_);
  const uint32_t start = millis();
  const bool ok = writeSafely(path, marksBytes_, encodeBookmarks(*marks_, marksBytes_));
  Serial.printf("MARKS saved %d %s in %lu ms\n", marks_->count(), ok ? "ok" : "FAILED",
                static_cast<unsigned long>(millis() - start));
  return ok;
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
  stateFolderReady_ = sdMakeHiddenFolder(kStateFolder);
  return stateFolderReady_;
}

bool SdBookshelf::writeSafely(const char* path, const uint8_t* data, size_t length) {
  return ensureStateFolder() && sdWriteSafely(path, data, length);
}

}  // namespace tome
