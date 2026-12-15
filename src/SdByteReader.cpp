#include "SdByteReader.h"

#include <Arduino.h>

namespace tome {

bool SdByteReader::open(const char* path) {
  close();
  file_ = SDCardManager::getInstance().open(path);
  if (!file_) return false;
  size_ = static_cast<uint32_t>(file_.fileSize());
  reads = micros = 0;
  open_ = true;
  return true;
}

void SdByteReader::close() {
  if (!open_) return;
  file_.close();
  open_ = false;
  size_ = 0;
}

size_t SdByteReader::read(uint32_t offset, uint8_t* out, size_t count) {
  if (!open_ || offset >= size_) return 0;
  const uint32_t start = ::micros();
  size_t done = 0;
  if (file_.seekSet(offset)) {
    const int n = file_.read(out, count);
    if (n > 0) done = static_cast<size_t>(n);
  }
  ++reads;
  micros += ::micros() - start;
  return done;
}

}  // namespace tome
