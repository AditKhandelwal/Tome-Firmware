// Timeline: records named moments during start-up and reports how long each
// step took. Fixed size, no heap, so it is safe to use from the first line of
// setup(). Times are in microseconds from any clock the caller chooses.
//
// Plain C++: builds and tests on the computer.

#pragma once

#include <cstddef>
#include <cstdint>

namespace tome {

class Timeline {
 public:
  static constexpr int kMaxSteps = 16;

  // Start counting from `nowUs`.
  void start(uint64_t nowUs);

  // The step called `name` ended at `nowUs`. `name` must stay valid (use a
  // string literal). Returns false, and records nothing, once full.
  bool mark(const char* name, uint64_t nowUs);

  int count() const { return count_; }
  const char* name(int i) const { return steps_[i].name; }
  uint64_t stepUs(int i) const;  // how long step i took
  uint64_t endUs(int i) const;   // when step i ended, from start()
  uint64_t totalUs() const;      // from start() to the last mark

  // Step i as one line, e.g. "display.begin    412.3 ms".
  void formatStep(int i, char* out, size_t outSize) const;

 private:
  struct Step {
    const char* name;
    uint64_t atUs;
  };
  uint64_t startUs_ = 0;
  Step steps_[kMaxSteps] = {};
  int count_ = 0;
};

}  // namespace tome
