// SdByteReader: a book file on the SD card, read in pieces (ByteReader).
//
// The card must be mounted (SdFileSource::mount) before open(). Counts its
// reads, so the serial log can show what a page turn costs.
//
// Device only.

#pragma once

#include <SDCardManager.h>

#include "ByteReader.h"

namespace tome {

class SdByteReader : public ByteReader {
 public:
  ~SdByteReader() override { close(); }

  bool open(const char* path);
  void close();
  bool isOpen() const { return open_; }

  uint32_t size() const override { return size_; }
  size_t read(uint32_t offset, uint8_t* out, size_t count) override;

  uint32_t reads = 0;   // read() calls since open
  uint32_t micros = 0;  // time spent in them

 private:
  FsFile file_;
  uint32_t size_ = 0;
  bool open_ = false;
};

}  // namespace tome
