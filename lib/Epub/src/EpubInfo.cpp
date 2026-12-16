#include "EpubInfo.h"

#include <cctype>
#include <cstdio>
#include <cstring>

#include "EpubPath.h"
#include "XmlReader.h"

namespace tome {

namespace {

constexpr size_t kPathMax = 512;
constexpr size_t kTextMax = 512;  // a title, an author, a chapter name

bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

// Runs of spaces and line breaks -> one space, none at either end (XML text
// is often indented across lines). In place; returns the new length.
size_t collapseSpaces(char* text) {
  size_t w = 0;
  bool space = false;
  for (size_t r = 0; text[r]; ++r) {
    if (isSpace(text[r])) {
      space = w > 0;
    } else {
      if (space) text[w++] = ' ';
      space = false;
      text[w++] = text[r];
    }
  }
  text[w] = '\0';
  return w;
}

// The text up to the end tag `endName` (child tags ignored, their text
// kept), decoded and with spaces collapsed.
size_t collectText(XmlReader& xml, const char* endName, char* out, size_t outSize) {
  size_t n = 0;
  out[0] = '\0';
  while (xml.next() != XmlReader::Token::End) {
    if (xml.isEnd(endName)) break;
    if (xml.token() != XmlReader::Token::Text || n + 1 >= outSize) continue;
    if (xml.isCData()) {
      size_t len = xml.textLength() < outSize - n - 1 ? xml.textLength() : outSize - n - 1;
      memcpy(out + n, xml.text(), len);
      n += len;
      out[n] = '\0';
    } else {
      n += decodeText(xml.text(), xml.textLength(), out + n, outSize - n);
    }
  }
  return collapseSpaces(out);
}

int countStarts(const char* text, size_t length, const char* const* names, int nameCount) {
  XmlReader xml(text, length);
  int count = 0;
  while (xml.next() != XmlReader::Token::End) {
    for (int i = 0; i < nameCount; ++i) {
      if (xml.isStart(names[i])) ++count;
    }
  }
  return count;
}

bool startsWith(const char* text, const char* prefix) { return strncmp(text, prefix, strlen(prefix)) == 0; }

bool containsNoCase(const char* text, const char* word) {
  const size_t n = strlen(word);
  for (const char* p = text; *p; ++p) {
    size_t i = 0;
    while (i < n && p[i] && (p[i] | 0x20) == word[i]) ++i;
    if (i == n) return true;
  }
  return false;
}

}  // namespace

struct EpubInfo::ManifestItem {
  const char* id = "";
  int zipIndex = -1;
  bool image = false;
  bool coverImage = false;  // properties="cover-image" (EPUB 3)
  bool nav = false;         // properties="nav" (EPUB 3 contents)
  bool ncx = false;         // media-type of an EPUB 2 toc.ncx
  bool looksLikeCover = false;  // "cover" in its id or name (last-resort guess)
};

char* EpubInfo::unzipText(ZipArchive& zip, int index, Arena& scratch, size_t* length, Status* status) {
  const uint32_t size = zip.entry(index).size;
  char* text = static_cast<char*>(scratch.alloc(size + 1, 1));
  if (text == nullptr) {
    *status = Status::NoRoom;
    return nullptr;
  }
  if (zip.extract(index, reinterpret_cast<uint8_t*>(text), size) != ZipArchive::Status::Ok) {
    *status = Status::BadFile;
    return nullptr;
  }
  text[size] = '\0';
  *length = size;
  return text;
}

EpubInfo::Status EpubInfo::readContainer(ZipArchive& zip, Arena& scratch, char* opfPath, size_t size) {
  const int index = zip.find("META-INF/container.xml");
  if (index < 0) return Status::NoContainer;
  const size_t mark = scratch.mark();
  size_t length = 0;
  Status status = Status::Ok;
  const char* text = unzipText(zip, index, scratch, &length, &status);
  if (text == nullptr) return status;

  // The first <rootfile> of the OPF type (or any first one, if none says so).
  opfPath[0] = '\0';
  bool typed = false;
  XmlReader xml(text, length);
  char type[64];
  while (!typed && xml.next() != XmlReader::Token::End) {
    if (!xml.isStart("rootfile")) continue;
    xml.attribute("media-type", type, sizeof(type));
    typed = strcmp(type, "application/oebps-package+xml") == 0;
    if (typed || opfPath[0] == '\0') xml.attribute("full-path", opfPath, size);
  }
  scratch.release(mark);
  return opfPath[0] != '\0' ? Status::Ok : Status::NoContainer;
}

EpubInfo::Status EpubInfo::readPackage(ZipArchive& zip, Arena& book, Arena& scratch, const char* opfPath,
                                        int* navFile, int* ncxFile) {
  // The path in container.xml may carry %20 etc. like any link.
  char path[kPathMax];
  if (!resolveHref("", opfPath, path, sizeof(path), nullptr, 0)) return Status::NoPackage;
  const int index = zip.find(path);
  if (index < 0) return Status::NoPackage;
  char opfDir[kPathMax];
  directoryOf(path, opfDir, sizeof(opfDir));

  const size_t mark = scratch.mark();
  size_t length = 0;
  Status status = Status::Ok;
  const char* text = unzipText(zip, index, scratch, &length, &status);
  if (text == nullptr) return status;

  // Pass 1: how many files and spine entries, to size the arrays exactly.
  static const char* const kItem[] = {"item"};
  static const char* const kItemref[] = {"itemref"};
  const int itemCount = countStarts(text, length, kItem, 1);
  const int refCount = countStarts(text, length, kItemref, 1);
  auto* items = static_cast<ManifestItem*>(scratch.alloc(sizeof(ManifestItem) * (itemCount + 1)));
  auto* refs = static_cast<const char**>(scratch.alloc(sizeof(const char*) * (refCount + 1)));
  auto* linear = static_cast<bool*>(scratch.alloc(sizeof(bool) * (refCount + 1), 1));
  if (items == nullptr || refs == nullptr || linear == nullptr) return Status::NoRoom;

  // Pass 2: read it.
  int itemsRead = 0, refsRead = 0;
  char buf[kTextMax];
  char authors[kTextMax] = "";
  char coverId[128] = "";
  char ncxId[128] = "";
  bool haveTitle = false, haveLanguage = false, inMetadata = false;
  XmlReader xml(text, length);
  while (xml.next() != XmlReader::Token::End) {
    if (xml.token() == XmlReader::Token::EndTag && xml.nameIs("metadata")) inMetadata = false;
    if (xml.token() != XmlReader::Token::StartTag) continue;
    if (xml.nameIs("metadata")) {
      inMetadata = !xml.selfClosing();
    } else if (inMetadata && xml.nameIs("title") && !haveTitle && !xml.selfClosing()) {
      const size_t n = collectText(xml, "title", buf, sizeof(buf));
      if (n > 0) {
        title_ = book.copy(buf, n);
        haveTitle = title_ != nullptr;
      }
    } else if (inMetadata && xml.nameIs("creator") && !xml.selfClosing()) {
      const size_t n = collectText(xml, "creator", buf, sizeof(buf));
      const size_t have = strlen(authors);
      if (n > 0 && have + n + 3 < sizeof(authors)) {
        if (have > 0) strcat(authors, ", ");
        strcat(authors, buf);
      }
    } else if (inMetadata && xml.nameIs("language") && !haveLanguage && !xml.selfClosing()) {
      const size_t n = collectText(xml, "language", buf, sizeof(buf));
      if (n > 0) {
        language_ = book.copy(buf, n);
        haveLanguage = language_ != nullptr;
      }
    } else if (xml.nameIs("meta")) {
      char kind[64];
      if (xml.attribute("name", kind, sizeof(kind))) {
        // EPUB 2 cover: <meta name="cover" content="the-item-id"/>
        if (strcmp(kind, "cover") == 0) xml.attribute("content", coverId, sizeof(coverId));
        // Calibre's series: <meta name="calibre:series" content="..."/> (+ _index)
        const bool isSeries = strcmp(kind, "calibre:series") == 0;
        const bool isIndex = strcmp(kind, "calibre:series_index") == 0;
        if ((isSeries && series_[0] == '\0') || (isIndex && seriesIndex_[0] == '\0')) {
          if (xml.attribute("content", buf, sizeof(buf)) && buf[0] != '\0') {
            const char* copy = book.copy(buf, strlen(buf));
            if (copy != nullptr) (isSeries ? series_ : seriesIndex_) = copy;
          }
        }
      } else if (inMetadata && !xml.selfClosing() && xml.attribute("property", kind, sizeof(kind))) {
        // EPUB 3: <meta property="belongs-to-collection">Name</meta>, and its
        // <meta refines="#id" property="group-position">3</meta>.
        const bool isSeries = strcmp(kind, "belongs-to-collection") == 0 && series_[0] == '\0';
        const bool isIndex = strcmp(kind, "group-position") == 0 && seriesIndex_[0] == '\0';
        if (isSeries || isIndex) {
          const size_t n = collectText(xml, "meta", buf, sizeof(buf));
          const char* copy = n > 0 ? book.copy(buf, n) : nullptr;
          if (copy != nullptr) (isSeries ? series_ : seriesIndex_) = copy;
        }
      }
    } else if (xml.nameIs("item") && itemsRead < itemCount) {
      ManifestItem& it = items[itemsRead++];
      it = ManifestItem{};
      xml.attribute("id", buf, sizeof(buf));
      it.id = scratch.copy(buf, strlen(buf));
      if (it.id == nullptr) return Status::NoRoom;
      char href[kPathMax], resolved[kPathMax];
      xml.attribute("href", href, sizeof(href));
      if (href[0] != '\0' && resolveHref(opfDir, href, resolved, sizeof(resolved), nullptr, 0)) {
        it.zipIndex = zip.find(resolved);
        it.looksLikeCover = containsNoCase(it.id, "cover") || containsNoCase(resolved, "cover");
      }
      xml.attribute("media-type", buf, sizeof(buf));
      it.image = startsWith(buf, "image/");
      it.ncx = strcmp(buf, "application/x-dtbncx+xml") == 0;
      xml.attribute("properties", buf, sizeof(buf));
      it.coverImage = hasWord(buf, "cover-image");
      it.nav = hasWord(buf, "nav");
    } else if (xml.nameIs("spine")) {
      xml.attribute("toc", ncxId, sizeof(ncxId));
    } else if (xml.nameIs("itemref") && refsRead < refCount) {
      xml.attribute("idref", buf, sizeof(buf));
      refs[refsRead] = scratch.copy(buf, strlen(buf));
      if (refs[refsRead] == nullptr) return Status::NoRoom;
      linear[refsRead] = !(xml.attribute("linear", buf, sizeof(buf)) && strcmp(buf, "no") == 0);
      ++refsRead;
    }
  }
  if (authors[0] != '\0') {
    author_ = book.copy(authors, strlen(authors));
    if (author_ == nullptr) return Status::NoRoom;
  }

  // The reading order, as ZIP file indexes (the manifest may come after the
  // spine in odd files, so this waits until everything is read).
  chapters_ = static_cast<EpubChapter*>(book.alloc(sizeof(EpubChapter) * (refsRead + 1)));
  if (chapters_ == nullptr) return Status::NoRoom;
  chapterCount_ = 0;
  for (int r = 0; r < refsRead; ++r) {
    for (int i = 0; i < itemsRead; ++i) {
      if (strcmp(items[i].id, refs[r]) != 0) continue;
      if (items[i].zipIndex >= 0) {  // a spine entry whose file is missing: skipped
        chapters_[chapterCount_].zipIndex = items[i].zipIndex;
        chapters_[chapterCount_].linear = linear[r];
        ++chapterCount_;
      }
      break;
    }
  }

  // The cover: EPUB 3's property, else EPUB 2's <meta> (only if it's a
  // picture: some books point it at an HTML page), else a picture named cover.
  cover_ = -1;
  for (int i = 0; i < itemsRead && cover_ < 0; ++i) {
    if (items[i].coverImage && items[i].zipIndex >= 0) cover_ = items[i].zipIndex;
  }
  for (int i = 0; i < itemsRead && cover_ < 0 && coverId[0]; ++i) {
    if (items[i].image && strcmp(items[i].id, coverId) == 0) cover_ = items[i].zipIndex;
  }
  for (int i = 0; i < itemsRead && cover_ < 0; ++i) {
    if (items[i].image && items[i].looksLikeCover) cover_ = items[i].zipIndex;
  }

  // The contents: EPUB 3 nav, and EPUB 2 NCX (named by spine toc=, or by type).
  *navFile = *ncxFile = -1;
  for (int i = 0; i < itemsRead; ++i) {
    if (items[i].nav && *navFile < 0) *navFile = items[i].zipIndex;
    if (ncxId[0] && strcmp(items[i].id, ncxId) == 0) *ncxFile = items[i].zipIndex;
  }
  for (int i = 0; i < itemsRead && *ncxFile < 0; ++i) {
    if (items[i].ncx) *ncxFile = items[i].zipIndex;
  }

  scratch.release(mark);
  return chapterCount_ > 0 ? Status::Ok : Status::NoChapters;
}

// Both kinds of contents file, one loop:
//   nav: <nav epub:type="toc"><ol><li><a href="ch1.xhtml">One</a><ol>...</ol></li></ol></nav>
//   ncx: <navMap><navPoint><navLabel><text>One</text></navLabel><content src="ch1.xhtml"/>
//          <navPoint>...</navPoint></navPoint></navMap>
EpubInfo::Status EpubInfo::readToc(ZipArchive& zip, Arena& book, Arena& scratch, int file, bool nav) {
  const size_t mark = scratch.mark();
  size_t length = 0;
  Status status = Status::Ok;
  const char* text = unzipText(zip, file, scratch, &length, &status);
  if (text == nullptr) return status;
  char dir[kPathMax];
  directoryOf(zip.name(file), dir, sizeof(dir));

  static const char* const kNavTags[] = {"a", "span"};
  static const char* const kNcxTags[] = {"navPoint"};
  const int most = nav ? countStarts(text, length, kNavTags, 2) : countStarts(text, length, kNcxTags, 1);
  toc_ = static_cast<EpubTocEntry*>(book.alloc(sizeof(EpubTocEntry) * (most + 1)));
  if (toc_ == nullptr) return Status::NoRoom;
  tocCount_ = 0;

  char label[kTextMax];
  char href[kPathMax] = "";
  int depth = 0;           // nav: <ol> depth; ncx: <navPoint> depth
  bool inToc = !nav;       // nav files can hold other <nav>s (landmarks, page list)
  bool pending = false;    // ncx: a navPoint read but not yet stored
  label[0] = '\0';

  auto add = [&](int entryDepth) -> bool {
    if (tocCount_ >= most) return true;
    EpubTocEntry& e = toc_[tocCount_];
    e = EpubTocEntry{};
    e.depth = static_cast<uint8_t>(entryDepth < 0 ? 0 : entryDepth > 255 ? 255 : entryDepth);
    e.label = book.copy(label, strlen(label));
    e.fragment = "";
    char resolved[kPathMax], fragment[kPathMax];
    if (href[0] && resolveHref(dir, href, resolved, sizeof(resolved), fragment, sizeof(fragment))) {
      e.chapter = chapterForZipIndex(zip.find(resolved));
      if (fragment[0]) e.fragment = book.copy(fragment, strlen(fragment));
    }
    if (e.label == nullptr || e.fragment == nullptr) return false;
    if (e.label[0] != '\0') ++tocCount_;  // nameless entries are no use in a list
    return true;
  };

  XmlReader xml(text, length);
  while (xml.next() != XmlReader::Token::End) {
    if (nav) {
      if (xml.isStart("nav")) {
        char type[64];
        xml.attribute("type", type, sizeof(type));  // epub:type
        inToc = hasWord(type, "toc");
      } else if (xml.isEnd("nav")) {
        inToc = false;
      } else if (!inToc) {
        continue;
      } else if (xml.isStart("ol") && !xml.selfClosing()) {
        ++depth;
      } else if (xml.isEnd("ol")) {
        --depth;
      } else if ((xml.isStart("a") || xml.isStart("span")) && !xml.selfClosing()) {
        const bool link = xml.nameIs("a");
        if (link) xml.attribute("href", href, sizeof(href));
        else href[0] = '\0';  // a heading without a link ("Part One")
        collectText(xml, link ? "a" : "span", label, sizeof(label));
        if (!add(depth - 1)) return Status::NoRoom;
      }
    } else {
      if (xml.isStart("navPoint") && !xml.selfClosing()) {
        if (pending && !add(depth - 1)) return Status::NoRoom;
        ++depth;
        pending = true;
        label[0] = href[0] = '\0';
      } else if (xml.isEnd("navPoint")) {
        if (pending && !add(depth - 1)) return Status::NoRoom;
        pending = false;
        --depth;
      } else if (pending && xml.isStart("text") && !xml.selfClosing() && label[0] == '\0') {
        collectText(xml, "text", label, sizeof(label));
      } else if (pending && xml.isStart("content")) {
        xml.attribute("src", href, sizeof(href));
      }
    }
  }
  scratch.release(mark);
  tocFile_ = file;
  return Status::Ok;
}

void EpubInfo::displayTitle(char* out, size_t outSize) const {
  if (outSize == 0) return;
  // The title only names the series (or there's no title): add the volume.
  bool same = title_[0] == '\0';
  if (!same && series_[0] != '\0') {
    size_t i = 0;
    while (title_[i] != '\0' && series_[i] != '\0' && tolower(static_cast<unsigned char>(title_[i])) ==
                                                         tolower(static_cast<unsigned char>(series_[i]))) {
      ++i;
    }
    same = title_[i] == '\0' && series_[i] == '\0';
  }
  if (!same || series_[0] == '\0' || seriesIndex_[0] == '\0') {
    snprintf(out, outSize, "%s", title_[0] != '\0' ? title_ : series_);
    return;
  }
  // "3.0" -> "3", "1.50" -> "1.5" (Calibre stores a number).
  char index[16];
  snprintf(index, sizeof(index), "%s", seriesIndex_);
  if (strchr(index, '.') != nullptr) {
    size_t n = strlen(index);
    while (n > 0 && index[n - 1] == '0') index[--n] = '\0';
    if (n > 0 && index[n - 1] == '.') index[--n] = '\0';
  }
  snprintf(out, outSize, "%s %s", series_, index);
}

int EpubInfo::tocEntryForChapter(int chapter) const {
  int best = -1;     // deepest entry pointing into this chapter
  int earlier = -1;  // the latest-placed entry of an earlier chapter
  for (int i = 0; i < tocCount_; ++i) {
    const EpubTocEntry& e = toc_[i];
    if (e.chapter == chapter) {
      if (best < 0 || e.depth > toc_[best].depth) best = i;
    } else if (e.chapter >= 0 && e.chapter < chapter) {
      if (earlier < 0 || e.chapter >= toc_[earlier].chapter) earlier = i;
    }
  }
  return best >= 0 ? best : earlier;
}

int EpubInfo::chapterForZipIndex(int zipIndex) const {
  if (zipIndex < 0) return -1;
  for (int i = 0; i < chapterCount_; ++i) {
    if (chapters_[i].zipIndex == zipIndex) return i;
  }
  return -1;
}

EpubInfo::Status EpubInfo::read(ZipArchive& zip, Arena& book, Arena& scratch) {
  *this = EpubInfo{};
  char opfPath[kPathMax];
  Status s = readContainer(zip, scratch, opfPath, sizeof(opfPath));
  if (s != Status::Ok) return s;
  int navFile = -1, ncxFile = -1;
  s = readPackage(zip, book, scratch, opfPath, &navFile, &ncxFile);
  if (s != Status::Ok) return s;

  // Contents: the nav first (EPUB 3); the NCX if there's no nav or it gave
  // nothing. A book without either still reads, just without a list.
  if (navFile >= 0) {
    const size_t bookMark = book.mark();
    s = readToc(zip, book, scratch, navFile, true);
    if (s == Status::NoRoom) return s;
    if (s != Status::Ok || tocCount_ == 0) {
      book.release(bookMark);
      toc_ = nullptr;
      tocCount_ = 0;
      tocFile_ = -1;
    }
  }
  if (tocCount_ == 0 && ncxFile >= 0) {
    s = readToc(zip, book, scratch, ncxFile, false);
    if (s == Status::NoRoom) return s;
    if (s != Status::Ok) {
      toc_ = nullptr;
      tocCount_ = 0;
      tocFile_ = -1;
    }
  }
  return Status::Ok;
}

const char* EpubInfo::describe(Status status) {
  switch (status) {
    case Status::Ok: return "ok";
    case Status::NoContainer: return "no META-INF/container.xml";
    case Status::NoPackage: return "package file missing";
    case Status::BadFile: return "a book file can't be unzipped";
    case Status::NoRoom: return "not enough memory";
    case Status::NoChapters: return "no chapters";
  }
  return "?";
}

}  // namespace tome
