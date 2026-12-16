#include "ZipTest.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include "SdByteReader.h"
#include "Arena.h"
#include "EpubInfo.h"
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

}  // namespace tome
