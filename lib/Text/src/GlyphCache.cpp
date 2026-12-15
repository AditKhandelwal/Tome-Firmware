#include "GlyphCache.h"

namespace tome {

GlyphCache::GlyphCache(GlyphSource& source, uint8_t* storage, size_t bytes)
    : source_(source), storage_(storage), bytes_(bytes) {
  clear();
}

void GlyphCache::clear() {
  const int w = source_.maxGlyphWidth() > 0 ? source_.maxGlyphWidth() : 1;
  const int h = source_.maxGlyphHeight() > 0 ? source_.maxGlyphHeight() : 1;
  slotBytes_ = glyphBytes(w, h);
  slotCount_ = storage_ == nullptr ? 0 : static_cast<int32_t>(bytes_ / bytesPerSlot(w, h));

  slotTable_ = reinterpret_cast<Slot*>(storage_);
  buckets_ = reinterpret_cast<int32_t*>(storage_ + sizeof(Slot) * slotCount_);
  bits_ = storage_ + (sizeof(Slot) + sizeof(int32_t)) * slotCount_;
  for (int32_t i = 0; i < slotCount_; ++i) buckets_[i] = -1;
  used_ = 0;
  newest_ = oldest_ = -1;
  stats_ = Stats{};
}

int32_t GlyphCache::bucketOf(uint32_t codepoint) const {
  // Multiplying by a large odd number spreads nearby code points (a, b, c...)
  // over different buckets.
  return static_cast<int32_t>((codepoint * 2654435761u) % static_cast<uint32_t>(slotCount_));
}

void GlyphCache::unlinkFromList(int32_t slot) {
  Slot& s = slotTable_[slot];
  if (s.newer >= 0) slotTable_[s.newer].older = s.older; else newest_ = s.older;
  if (s.older >= 0) slotTable_[s.older].newer = s.newer; else oldest_ = s.newer;
  s.newer = s.older = -1;
}

void GlyphCache::pushNewest(int32_t slot) {
  Slot& s = slotTable_[slot];
  s.newer = -1;
  s.older = newest_;
  if (newest_ >= 0) slotTable_[newest_].newer = slot;
  newest_ = slot;
  if (oldest_ < 0) oldest_ = slot;
}

void GlyphCache::unlinkFromBucket(int32_t slot) {
  int32_t* link = &buckets_[bucketOf(slotTable_[slot].codepoint)];
  while (*link != slot) link = &slotTable_[*link].bucketNext;
  *link = slotTable_[slot].bucketNext;
}

const GlyphCache::Entry* GlyphCache::entryFor(int32_t slot) {
  const Slot& s = slotTable_[slot];
  if (s.state == State::Missing) return nullptr;
  entry_.metrics = s.metrics;
  entry_.bits = s.state == State::Ok ? bitsOf(slot) : nullptr;
  return &entry_;
}

const GlyphCache::Entry* GlyphCache::find(uint32_t codepoint) {
  if (slotCount_ == 0) return nullptr;

  // Already drawn? Then it becomes the most recently used.
  const int32_t bucket = bucketOf(codepoint);
  for (int32_t i = buckets_[bucket]; i >= 0; i = slotTable_[i].bucketNext) {
    if (slotTable_[i].codepoint == codepoint) {
      ++stats_.hits;
      unlinkFromList(i);
      pushNewest(i);
      return entryFor(i);
    }
  }

  // Not yet: take a fresh slot, or draw over the least recently used one.
  ++stats_.misses;
  int32_t slot;
  if (used_ < slotCount_) {
    slot = used_++;
  } else {
    slot = oldest_;
    unlinkFromList(slot);
    unlinkFromBucket(slot);
    ++stats_.evictions;
  }

  Slot& s = slotTable_[slot];
  s.codepoint = codepoint;
  s.metrics = GlyphMetrics{};
  switch (source_.render(codepoint, s.metrics, bitsOf(slot), slotBytes_)) {
    case GlyphSource::Result::Ok:
      s.state = State::Ok;
      break;
    case GlyphSource::Result::Missing:
      s.state = State::Missing;
      break;
    case GlyphSource::Result::TooBig:
      s.state = State::TooBig;
      ++stats_.tooBig;
      break;
  }
  s.bucketNext = buckets_[bucket];
  buckets_[bucket] = slot;
  pushNewest(slot);
  return entryFor(slot);
}

}  // namespace tome
