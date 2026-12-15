#include "Utf8.h"

namespace tome {

uint32_t nextCodepoint(const char*& p) {
  const auto* s = reinterpret_cast<const uint8_t*>(p);
  const uint8_t first = s[0];
  if (first == 0) return 0;

  int extra;         // follow-on bytes expected
  uint32_t cp;       // bits from the first byte
  uint32_t minimum;  // smallest value allowed for this length (else "overlong")
  if (first < 0x80) {
    p += 1;
    return first;
  } else if ((first & 0xE0) == 0xC0) {
    extra = 1, cp = first & 0x1F, minimum = 0x80;
  } else if ((first & 0xF0) == 0xE0) {
    extra = 2, cp = first & 0x0F, minimum = 0x800;
  } else if ((first & 0xF8) == 0xF0) {
    extra = 3, cp = first & 0x07, minimum = 0x10000;
  } else {
    p += 1;  // a stray follow-on byte or an invalid first byte
    return kReplacementChar;
  }

  for (int i = 1; i <= extra; ++i) {
    if ((s[i] & 0xC0) != 0x80) {  // cut off (this also stops at the string's end)
      p += 1;
      return kReplacementChar;
    }
    cp = (cp << 6) | (s[i] & 0x3F);
  }
  // Overlong forms, UTF-16 surrogate halves and values past U+10FFFF are not
  // real characters.
  if (cp < minimum || (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) {
    p += 1;
    return kReplacementChar;
  }
  p += 1 + extra;
  return cp;
}

}  // namespace tome
