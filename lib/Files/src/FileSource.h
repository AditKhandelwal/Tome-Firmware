// FileSource: where the Files screen gets folder listings from.
//
// On the reader it's the SD card (src/SdFileSource, which mounts the card the
// first time it's asked). In tests it's a fake with made-up folders, so the
// Files screen's paging, sorting and Back behaviour test on the computer.
//
// Plain C++ only.

#pragma once

#include "DirListing.h"

namespace tome {

class FileSource {
 public:
  enum class Status : uint8_t {
    Ok,
    NoCard,     // nothing answered in the slot
    CardError,  // a card is there but can't be read (e.g. the card Xteink shipped)
    NotFound,   // the folder doesn't exist (any more)
  };

  virtual ~FileSource() = default;

  // Fill `out` with the visible entries of folder `path` ("/" = the card's
  // top), hidden ones left out, then sorted. Clears `out` first.
  virtual Status list(const char* path, DirListing& out) = 0;
};

}  // namespace tome
