// SdFileSource: the Files screen's folder listings, read from the microSD card.
//
// The card is mounted the first time a folder is listed (not at boot: mounting
// takes ~390 ms and most wakes never open Files). If that fails (no card, or a
// card that can't be read) the next list() tries again, so putting a card in
// and reopening Files works without a restart.
//
// If a listing fails and even the card's top folder can't be read (the card
// was swapped while Tome was awake), it reconnects once and tries again.
//
// Device only (FreeInk's SDCardManager). Called from loop() only.

#pragma once

#include "FileSource.h"

namespace tome {

class SdFileSource : public FileSource {
 public:
  Status list(const char* path, DirListing& out) override;

  // Mount the card if it isn't yet (Ok if it already is). Also used by the
  // picture store to copy a picture from the card.
  Status mount();

  // Stop the card before deep sleep: otherwise the bus pins keep feeding it
  // power while the reader sleeps. Safe to call when it was never mounted.
  void unmount();

 private:
  bool cardAnswers();
  Status listOnce(const char* path, DirListing& out);
  bool mounted_ = false;
};

}  // namespace tome
