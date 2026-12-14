#include "IdleTimer.h"

#include <cstdio>

namespace tome {

void formatDuration(uint32_t seconds, char* out, unsigned outSize) {
  const unsigned h = seconds / 3600;
  const unsigned m = (seconds / 60) % 60;
  const unsigned s = seconds % 60;
  if (h > 0) {
    snprintf(out, outSize, "%u h %02u min", h, m);
  } else if (m > 0) {
    snprintf(out, outSize, "%u min %02u s", m, s);
  } else {
    snprintf(out, outSize, "%u s", s);
  }
}

}  // namespace tome
