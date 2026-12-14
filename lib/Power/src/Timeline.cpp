#include "Timeline.h"

#include <cstdio>

namespace tome {

void Timeline::start(uint64_t nowUs) {
  startUs_ = nowUs;
  count_ = 0;
}

bool Timeline::mark(const char* name, uint64_t nowUs) {
  if (count_ >= kMaxSteps) return false;
  steps_[count_++] = {name, nowUs};
  return true;
}

uint64_t Timeline::stepUs(int i) const {
  const uint64_t from = (i == 0) ? startUs_ : steps_[i - 1].atUs;
  return steps_[i].atUs - from;
}

uint64_t Timeline::endUs(int i) const { return steps_[i].atUs - startUs_; }

uint64_t Timeline::totalUs() const { return count_ == 0 ? 0 : steps_[count_ - 1].atUs - startUs_; }

void Timeline::formatStep(int i, char* out, size_t outSize) const {
  const uint64_t us = stepUs(i);
  snprintf(out, outSize, "%-16s %5u.%u ms", steps_[i].name, static_cast<unsigned>(us / 1000),
           static_cast<unsigned>(us / 100 % 10));
}

}  // namespace tome
