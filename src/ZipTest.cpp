#include "ZipTest.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include "SdByteReader.h"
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

}  // namespace tome
