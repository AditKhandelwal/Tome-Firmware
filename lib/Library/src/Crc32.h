// CRC-32: a checksum, so a damaged or half-written file is noticed instead of
// trusted. The same CRC as zip and PNG files use (polynomial 0xEDB88320).
//
// Plain C++ only.

#pragma once

#include <cstddef>
#include <cstdint>

namespace tome {

uint32_t crc32(const uint8_t* data, size_t length);

}  // namespace tome
