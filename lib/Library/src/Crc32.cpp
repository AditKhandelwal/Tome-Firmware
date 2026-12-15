#include "Crc32.h"

namespace tome {

uint32_t crc32(const uint8_t* data, size_t length) {
  // Bit by bit: slower than a lookup table, but these files are ~150 bytes,
  // and it needs no 1 KB table in memory.
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < length; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

}  // namespace tome
