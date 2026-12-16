#include "ZipTest.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include "SdByteReader.h"
#include "Arena.h"
#include "EpubInfo.h"
#include "HtmlToText.h"
#include "ZipArchive.h"

namespace tome {

namespace {
constexpr size_t kListBytes = 512 * 1024;  // file list: entries + names (PSRAM)
}

void runZipTest(const char* path, SdFileSource& card) {
  if (card.mount() != FileSource::Status::Ok) {
    Serial.println("ERR ZIPTEST: no card");
    return;
  }
  static SdByteReader file;  // static: loop()'s stack is small
  if (!file.open(path)) {
    Serial.printf("ERR ZIPTEST: can't open %s\n", path);
    return;
  }
  auto* list = static_cast<uint8_t*>(heap_caps_malloc(kListBytes, MALLOC_CAP_SPIRAM));
  if (list == nullptr) {
    Serial.println("ERR ZIPTEST: no PSRAM for the list");
    file.close();
    return;
  }

  ZipArchive zip;
  uint32_t start = micros();
  const ZipArchive::Status opened = zip.open(file, list, kListBytes);
  Serial.printf("ZIP open %s (%lu bytes): %s, %d files, %lu card reads, %lu us (%lu us reading)\n", path,
                static_cast<unsigned long>(file.size()), ZipArchive::describe(opened), zip.count(),
                static_cast<unsigned long>(file.reads), static_cast<unsigned long>(micros() - start),
                static_cast<unsigned long>(file.micros));

  if (opened == ZipArchive::Status::Ok) {
    uint32_t largest = 0;
    for (int i = 0; i < zip.count(); ++i) largest = zip.entry(i).size > largest ? zip.entry(i).size : largest;
    auto* out = static_cast<uint8_t*>(heap_caps_malloc(largest > 0 ? largest : 1, MALLOC_CAP_SPIRAM));
    if (out == nullptr) {
      Serial.printf("ERR ZIPTEST: no PSRAM for the largest file (%lu bytes)\n", static_cast<unsigned long>(largest));
    } else {
      int good = 0;
      uint64_t packed = 0, unpacked = 0, totalUs = 0, readUs = 0;
      for (int i = 0; i < zip.count(); ++i) {
        const ZipEntry& e = zip.entry(i);
        file.reads = 0;
        file.micros = 0;
        start = micros();
        const ZipArchive::Status s = zip.extract(i, out, e.size);
        const uint32_t us = micros() - start;
        if (s == ZipArchive::Status::Ok) ++good;
        packed += e.compressedSize;
        unpacked += e.size;
        totalUs += us;
        readUs += file.micros;
        Serial.printf("ZIP %-6s m%u %7lu -> %7lu bytes in %6lu us (%lu reads, %6lu us reading) %s\n",
                      ZipArchive::describe(s), e.method, static_cast<unsigned long>(e.compressedSize),
                      static_cast<unsigned long>(e.size), static_cast<unsigned long>(us),
                      static_cast<unsigned long>(file.reads), static_cast<unsigned long>(file.micros), zip.name(i));
      }
      const uint64_t workUs = totalUs - readUs;
      Serial.printf("ZIP done: %d of %d ok; %llu -> %llu bytes in %llu ms (card %llu ms, decompress + CRC %llu ms, "
                    "%llu KB/s out)\n",
                    good, zip.count(), packed, unpacked, totalUs / 1000, readUs / 1000, workUs / 1000,
                    workUs > 0 ? unpacked * 1000 / workUs : 0);
      heap_caps_free(out);
    }
  }
  heap_caps_free(list);
  file.close();
}

void runEpubInfo(const char* path, SdFileSource& card) {
  if (card.mount() != FileSource::Status::Ok) {
    Serial.println("ERR EPUBINFO: no card");
    return;
  }
  static SdByteReader file;
  if (!file.open(path)) {
    Serial.printf("ERR EPUBINFO: can't open %s\n", path);
    return;
  }
  constexpr size_t kBookBytes = 256 * 1024, kScratchBytes = 1024 * 1024;
  auto* list = static_cast<uint8_t*>(heap_caps_malloc(kListBytes, MALLOC_CAP_SPIRAM));
  auto* bookMem = static_cast<uint8_t*>(heap_caps_malloc(kBookBytes, MALLOC_CAP_SPIRAM));
  auto* scratchMem = static_cast<uint8_t*>(heap_caps_malloc(kScratchBytes, MALLOC_CAP_SPIRAM));
  if (list != nullptr && bookMem != nullptr && scratchMem != nullptr) {
    ZipArchive zip;
    const uint32_t start = micros();
    const ZipArchive::Status zs = zip.open(file, list, kListBytes);
    const uint32_t listed = micros();
    if (zs != ZipArchive::Status::Ok) {
      Serial.printf("ERR EPUBINFO: zip %s\n", ZipArchive::describe(zs));
    } else {
      Arena book(bookMem, kBookBytes), scratch(scratchMem, kScratchBytes);
      static EpubInfo info;
      const EpubInfo::Status s = info.read(zip, book, scratch);
      const uint32_t done = micros();
      Serial.printf("EPUB %s: zip list %lu us, info %lu us (%lu card reads), book memory %u bytes\n",
                    EpubInfo::describe(s), static_cast<unsigned long>(listed - start),
                    static_cast<unsigned long>(done - listed), static_cast<unsigned long>(file.reads),
                    static_cast<unsigned>(book.used()));
      if (s == EpubInfo::Status::Ok) {
        Serial.printf("EPUB title \"%s\" by \"%s\" (%s)\n", info.title(), info.author(), info.language());
        char shown[128];
        info.displayTitle(shown, sizeof(shown));
        Serial.printf("EPUB series \"%s\" #\"%s\" -> shown as \"%s\"\n", info.series(), info.seriesIndex(), shown);
        const int c = info.coverZipIndex();
        Serial.printf("EPUB cover %s (%lu bytes)\n", c >= 0 ? zip.name(c) : "(none)",
                      static_cast<unsigned long>(c >= 0 ? zip.entry(c).size : 0));
        Serial.printf("EPUB %d chapters:\n", info.chapterCount());
        for (int i = 0; i < info.chapterCount(); ++i) {
          const EpubChapter& ch = info.chapter(i);
          Serial.printf("EPUB  ch %3d %s%s (%lu bytes)\n", i, zip.name(ch.zipIndex), ch.linear ? "" : " [not linear]",
                        static_cast<unsigned long>(zip.entry(ch.zipIndex).size));
        }
        const int t = info.tocZipIndex();
        Serial.printf("EPUB contents from %s, %d entries:\n", t >= 0 ? zip.name(t) : "(none)", info.tocCount());
        for (int i = 0; i < info.tocCount(); ++i) {
          const EpubTocEntry& e = info.toc(i);
          Serial.printf("EPUB  %*s%s -> ch %d%s%s\n", e.depth * 2, "", e.label, e.chapter, e.fragment[0] ? " #" : "",
                        e.fragment);
        }
      }
    }
  } else {
    Serial.println("ERR EPUBINFO: no PSRAM");
  }
  heap_caps_free(list);
  heap_caps_free(bookMem);
  heap_caps_free(scratchMem);
  file.close();
}

const uint8_t* loadEpubChapter(const char* line, uint32_t* length, char* title, size_t titleSize) {
  // Kept between calls: the reading screen reads the converted text.
  static uint8_t* text = nullptr;
  if (text != nullptr) {
    heap_caps_free(text);
    text = nullptr;
  }
  int chapterNumber = -1, consumed = 0;
  if (sscanf(line, "EPUBREAD %d %n", &chapterNumber, &consumed) != 1 || consumed == 0 || line[consumed] == '\0') {
    Serial.println("ERR want: EPUBREAD <chapter> <path>");
    return nullptr;
  }
  const char* path = line + consumed;
  static SdByteReader file;
  if (!file.open(path)) {
    Serial.printf("ERR EPUBREAD: can't open %s\n", path);
    return nullptr;
  }
  constexpr size_t kBookBytes = 256 * 1024, kScratchBytes = 256 * 1024;
  auto* list = static_cast<uint8_t*>(heap_caps_malloc(kListBytes, MALLOC_CAP_SPIRAM));
  auto* bookMem = static_cast<uint8_t*>(heap_caps_malloc(kBookBytes, MALLOC_CAP_SPIRAM));
  auto* scratchMem = static_cast<uint8_t*>(heap_caps_malloc(kScratchBytes, MALLOC_CAP_SPIRAM));
  uint8_t* html = nullptr;
  ZipArchive zip;
  static EpubInfo info;
  Arena book(bookMem, kBookBytes), scratch(scratchMem, kScratchBytes);
  if (list == nullptr || bookMem == nullptr || scratchMem == nullptr) {
    Serial.println("ERR EPUBREAD: no PSRAM");
  } else if (zip.open(file, list, kListBytes) != ZipArchive::Status::Ok ||
             info.read(zip, book, scratch) != EpubInfo::Status::Ok) {
    Serial.println("ERR EPUBREAD: can't read the book");
  } else if (chapterNumber < 0 || chapterNumber >= info.chapterCount()) {
    Serial.printf("ERR EPUBREAD: chapter 0-%d\n", info.chapterCount() - 1);
  } else {
    const int zipIndex = info.chapter(chapterNumber).zipIndex;
    const uint32_t htmlSize = zip.entry(zipIndex).size;
    html = static_cast<uint8_t*>(heap_caps_malloc(htmlSize + 1, MALLOC_CAP_SPIRAM));
    const size_t room = convertedRoom(htmlSize);
    text = static_cast<uint8_t*>(heap_caps_malloc(room, MALLOC_CAP_SPIRAM));
    if (html == nullptr || text == nullptr) {
      Serial.println("ERR EPUBREAD: no PSRAM for the chapter");
    } else {
      uint32_t t0 = micros();
      const ZipArchive::Status zs = zip.extract(zipIndex, html, htmlSize);
      const uint32_t unzipped = micros();
      if (zs != ZipArchive::Status::Ok) {
        Serial.printf("ERR EPUBREAD: chapter %s\n", ZipArchive::describe(zs));
      } else {
        scratch.reset();
        const ConvertedText r = htmlToText(reinterpret_cast<const char*>(html), htmlSize,
                                           reinterpret_cast<char*>(text), room, &scratch);
        const uint32_t converted = micros();
        int paragraphs = 0, marks = 0;
        for (uint32_t i = 0; i < r.length; ++i) {
          if (text[i] == '\n') ++paragraphs;
          else if (text[i] < 0x20) ++marks;
        }
        Serial.printf("EPUBREAD ch %d %s: html %lu bytes -> text %lu bytes (%d paragraphs, %d marks, %d anchors%s%s); "
                      "unzip %lu us, convert %lu us\n",
                      chapterNumber, zip.name(zipIndex), static_cast<unsigned long>(htmlSize),
                      static_cast<unsigned long>(r.length), paragraphs, marks, r.anchorCount,
                      r.truncated ? ", CUT" : "", r.anchorsDropped ? ", anchors dropped" : "",
                      static_cast<unsigned long>(unzipped - t0), static_cast<unsigned long>(converted - unzipped));
        // The first 300 bytes, marks shown as <1> <2> ..., to check by eye.
        char preview[400];
        size_t n = 0;
        for (uint32_t i = 0; i < r.length && i < 300 && n + 6 < sizeof(preview); ++i) {
          if (text[i] < 0x20) n += snprintf(preview + n, sizeof(preview) - n, "<%u>", text[i]);
          else preview[n++] = static_cast<char>(text[i]);
        }
        preview[n] = '\0';
        Serial.printf("EPUBREAD text: %s\n", preview);
        snprintf(title, titleSize, "%s", info.title());
        *length = r.length;
      }
    }
  }
  heap_caps_free(html);
  heap_caps_free(list);
  heap_caps_free(bookMem);
  heap_caps_free(scratchMem);
  file.close();
  if (*length == 0 && text != nullptr) {
    heap_caps_free(text);
    text = nullptr;
  }
  return text;
}

}  // namespace tome
