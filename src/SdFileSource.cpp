#include "SdFileSource.h"

#include <Arduino.h>
#include <SDCardManager.h>

#include <cstring>

#include "FileNames.h"

namespace tome {

FileSource::Status SdFileSource::mount() {
  if (mounted_) return Status::Ok;
  SDCardManager& sd = SDCardManager::getInstance();
  const uint32_t start = millis();
  mounted_ = sd.begin();
  Serial.printf("SD mount %s in %lu ms (error %d)\n", mounted_ ? "ok" : "FAILED",
                static_cast<unsigned long>(millis() - start), static_cast<int>(sd.startupError()));
  if (mounted_) return Status::Ok;
  return sd.startupError() == SDCardManager::StartupError::CardNotDetected ? Status::NoCard : Status::CardError;
}

// Reads the card's first block straight from the card. Opening a folder
// isn't a test: SdFat answers the top folder from memory, so it "works" with
// the card out (seen on the device, 2026-12-15).
bool SdFileSource::cardAnswers() {
  static uint8_t block[512];  // not on loop()'s small stack
  FsBlockDeviceInterface* dev = SDCardManager::getInstance().rawBlockDevice();
  return dev != nullptr && dev->readSector(0, block);
}

FileSource::Status SdFileSource::list(const char* path, DirListing& out) {
  const Status first = listOnce(path, out);
  if (first == Status::NoCard) return first;
  // Anything short of a full listing: is the card still there? A card swapped
  // while Tome was awake leaves a stale connection that fails every read
  // (sdmmc 0x107); the folder looks missing or empty. Connect again and retry.
  const bool suspicious = first != Status::Ok || out.count() == 0;
  if (!suspicious || cardAnswers()) return first;
  Serial.printf("SD list %s: the card doesn't answer, reconnecting\n", path);
  unmount();
  return listOnce(path, out);
}

FileSource::Status SdFileSource::listOnce(const char* path, DirListing& out) {
  out.clear();
  SDCardManager& sd = SDCardManager::getInstance();
  const Status mounted = mount();
  if (mounted != Status::Ok) return mounted;

  const uint32_t start = millis();
  FsFile dir = sd.open(path);
  if (!dir || !dir.isDir()) {
    if (strcmp(path, "/") == 0) {
      // Even the top can't be opened: the card was probably taken out. Stop it,
      // so the next try mounts again (a new card may be in by then).
      Serial.println("SD top folder can't be opened: unmounting");
      unmount();
      return Status::CardError;
    }
    return Status::NotFound;
  }

  FsFile entry;
  char name[256];  // FAT long names are up to 255 characters
  while (entry.openNext(&dir, O_RDONLY)) {
    if (entry.getName(name, sizeof(name)) > 0 && !isHiddenName(name) && !entry.isHidden()) {
      out.add(name, entry.isDir(), entry.isDir() ? 0 : entry.fileSize());
    }
    entry.close();
  }
  dir.close();
  out.sort();
  Serial.printf("SD list %s: %d entries (%d not shown) in %lu ms\n", path, out.count(), out.skipped(),
                static_cast<unsigned long>(millis() - start));
  return Status::Ok;
}

void SdFileSource::unmount() {
  SDCardManager::getInstance().shutdown();
  mounted_ = false;
}

}  // namespace tome
