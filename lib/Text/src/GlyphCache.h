// GlyphCache: keeps characters a GlyphSource has already drawn, so drawing
// the next page mostly copies pictures instead of running FreeType again.
//
// How it works:
//   - The memory it's given (PSRAM on the device) is split into equal slots,
//     each big enough for the source's largest picture. Equal slots waste some
//     room on small letters like '.', but nothing ever needs moving or packing.
//   - A hash table finds the slot holding a code point quickly.
//   - The slots are also kept in a list from most to least recently used.
//     When every slot is full, the least recently used one is drawn over.
//     A book uses a small set of characters again and again, so they stay.
//   - "Missing" answers are kept too, so a character the font lacks isn't
//     looked up in the font file again on every page.
//
// One cache serves one font at one size, weight and cut. Call clear() after
// any of those change: every kept picture is then out of date.
//
// Plain C++ only: no Arduino or FreeInk includes, so this builds and tests on
// the computer too.

#pragma once

#include <cstddef>
#include <cstdint>

#include "GlyphSource.h"

namespace tome {

class GlyphCache {
 public:
  // What find() returns. `bits` is nullptr if the picture was too big to
  // keep (draw nothing, but still move the pen by metrics.advance).
  struct Entry {
    GlyphMetrics metrics;
    const uint8_t* bits;
  };

  struct Stats {
    uint32_t hits = 0;       // found already drawn
    uint32_t misses = 0;     // had to ask the source
    uint32_t evictions = 0;  // an old character drawn over to make room
    uint32_t tooBig = 0;     // pictures bigger than a slot (drawn as nothing)
  };

  // `storage` is `bytes` of memory the cache may use; the caller owns it and
  // must keep it (and the source) alive as long as the cache. It must be
  // aligned like anything malloc returns. If it's too small for even one
  // slot, find() always returns nullptr.
  GlyphCache(GlyphSource& source, uint8_t* storage, size_t bytes);

  // The character's picture, or nullptr if the font doesn't have it.
  // The returned Entry stays valid only until the next find() or clear().
  const Entry* find(uint32_t codepoint);

  // Forget everything (and re-read the source's largest picture size, which
  // changes with the font size).
  void clear();

  int ascender() const { return source_.ascender(); }
  int lineHeight() const { return source_.lineHeight(); }

  // Memory one slot takes for pictures up to w x h (record + bucket + picture).
  static size_t bytesPerSlot(int maxWidth, int maxHeight) {
    return sizeof(Slot) + sizeof(int32_t) + glyphBytes(maxWidth, maxHeight);
  }

  int slots() const { return slotCount_; }
  int slotsUsed() const { return used_; }
  const Stats& stats() const { return stats_; }

 private:
  enum class State : uint8_t { Ok, Missing, TooBig };
  struct Slot {
    uint32_t codepoint;
    int32_t newer;       // LRU list neighbours (-1 = none)
    int32_t older;
    int32_t bucketNext;  // next slot in the same hash bucket (-1 = end)
    GlyphMetrics metrics;
    State state;
  };

  int32_t bucketOf(uint32_t codepoint) const;
  uint8_t* bitsOf(int32_t slot) const { return bits_ + static_cast<size_t>(slot) * slotBytes_; }
  void unlinkFromList(int32_t slot);
  void pushNewest(int32_t slot);
  void unlinkFromBucket(int32_t slot);
  const Entry* entryFor(int32_t slot);

  GlyphSource& source_;
  uint8_t* storage_;
  size_t bytes_;

  // Carved out of storage_ by clear(): slot records, bucket heads, pictures.
  Slot* slotTable_ = nullptr;
  int32_t* buckets_ = nullptr;  // first slot in each bucket (-1 = empty)
  uint8_t* bits_ = nullptr;
  size_t slotBytes_ = 0;
  int32_t slotCount_ = 0;
  int32_t used_ = 0;     // slots handed out so far (fills in order)
  int32_t newest_ = -1;  // head of the LRU list
  int32_t oldest_ = -1;  // tail: the next one drawn over
  Stats stats_;
  Entry entry_{};
};

}  // namespace tome
