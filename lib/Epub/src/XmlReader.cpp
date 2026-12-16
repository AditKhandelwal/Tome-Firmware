#include "XmlReader.h"

#include <cstring>

namespace tome {

namespace {

bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
bool isNameStart(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == ':' || static_cast<uint8_t>(c) >= 0x80;
}
bool isNameChar(char c) { return isNameStart(c) || (c >= '0' && c <= '9') || c == '-' || c == '.'; }

// The part after the last ':' ("dc:title" -> "title").
void localPart(const char* name, size_t length, const char** local, size_t* localLength) {
  const char* colon = nullptr;
  for (size_t i = 0; i < length; ++i) {
    if (name[i] == ':') colon = name + i;
  }
  *local = colon ? colon + 1 : name;
  *localLength = length - static_cast<size_t>(*local - name);
}

bool localEquals(const char* name, size_t length, const char* wanted) {
  const char* local;
  size_t localLength;
  localPart(name, length, &local, &localLength);
  return strlen(wanted) == localLength && memcmp(local, wanted, localLength) == 0;
}

// Where `needle` starts in [p, end), or end.
const char* findText(const char* p, const char* end, const char* needle) {
  const size_t n = strlen(needle);
  for (; p + n <= end; ++p) {
    if (memcmp(p, needle, n) == 0) return p;
  }
  return end;
}

size_t putUtf8(uint32_t cp, char* out) {
  if (cp < 0x80) {
    out[0] = static_cast<char>(cp);
    return 1;
  }
  if (cp < 0x800) {
    out[0] = static_cast<char>(0xC0 | (cp >> 6));
    out[1] = static_cast<char>(0x80 | (cp & 0x3F));
    return 2;
  }
  if (cp < 0x10000) {
    out[0] = static_cast<char>(0xE0 | (cp >> 12));
    out[1] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out[2] = static_cast<char>(0x80 | (cp & 0x3F));
    return 3;
  }
  out[0] = static_cast<char>(0xF0 | (cp >> 18));
  out[1] = static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
  out[2] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
  out[3] = static_cast<char>(0x80 | (cp & 0x3F));
  return 4;
}

struct NamedEntity {
  const char* name;
  uint32_t codepoint;
};
// XML's five, plus the HTML ones books use most.
constexpr NamedEntity kEntities[] = {
    {"amp", '&'},      {"lt", '<'},        {"gt", '>'},        {"quot", '"'},      {"apos", '\''},
    {"nbsp", 0xA0},    {"shy", 0xAD},      {"mdash", 0x2014},  {"ndash", 0x2013},  {"hellip", 0x2026},
    {"lsquo", 0x2018}, {"rsquo", 0x2019},  {"ldquo", 0x201C},  {"rdquo", 0x201D},  {"laquo", 0xAB},
    {"raquo", 0xBB},   {"copy", 0xA9},     {"reg", 0xAE},      {"trade", 0x2122},  {"deg", 0xB0},
    {"middot", 0xB7},  {"bull", 0x2022},   {"times", 0xD7},    {"eacute", 0xE9},   {"egrave", 0xE8},
    {"aacute", 0xE1},  {"agrave", 0xE0},   {"ouml", 0xF6},     {"uuml", 0xFC},     {"auml", 0xE4},
    {"szlig", 0xDF},   {"ccedil", 0xE7},   {"iuml", 0xEF},     {"ecirc", 0xEA},    {"thinsp", 0x2009},
    {"ensp", 0x2002},  {"emsp", 0x2003},   {"zwnj", 0x200C},   {"zwj", 0x200D},    {"prime", 0x2032},
};

// Reads an entity at p ('&'); returns its length and the codepoint, or 0.
size_t readEntity(const char* p, const char* end, uint32_t* cp) {
  const char* semi = p + 1;
  while (semi < end && semi - p <= 10 && *semi != ';') ++semi;
  if (semi >= end || *semi != ';') return 0;
  const char* body = p + 1;
  const size_t bodyLength = static_cast<size_t>(semi - body);
  if (bodyLength >= 2 && body[0] == '#') {
    uint32_t value = 0;
    const bool hex = body[1] == 'x' || body[1] == 'X';
    for (size_t i = hex ? 2 : 1; i < bodyLength; ++i) {
      const char c = body[i];
      uint32_t digit;
      if (c >= '0' && c <= '9') digit = static_cast<uint32_t>(c - '0');
      else if (hex && c >= 'a' && c <= 'f') digit = static_cast<uint32_t>(c - 'a' + 10);
      else if (hex && c >= 'A' && c <= 'F') digit = static_cast<uint32_t>(c - 'A' + 10);
      else return 0;
      value = value * (hex ? 16 : 10) + digit;
      if (value > 0x10FFFF) return 0;
    }
    if (value == 0) return 0;
    *cp = value;
    return bodyLength + 2;
  }
  for (const NamedEntity& e : kEntities) {
    if (strlen(e.name) == bodyLength && memcmp(e.name, body, bodyLength) == 0) {
      *cp = e.codepoint;
      return bodyLength + 2;
    }
  }
  return 0;
}

}  // namespace

size_t decodeText(const char* text, size_t length, char* out, size_t outSize) {
  if (outSize == 0) return 0;
  const char* p = text;
  const char* end = text + length;
  size_t n = 0;
  while (p < end) {
    char piece[4];
    size_t pieceLength = 1;
    size_t consumed = 1;
    uint32_t cp = 0;
    size_t entity = *p == '&' ? readEntity(p, end, &cp) : 0;
    if (entity > 0) {
      pieceLength = putUtf8(cp, piece);
      consumed = entity;
    } else {
      // A whole UTF-8 character, so a cut never splits one.
      const uint8_t lead = static_cast<uint8_t>(*p);
      pieceLength = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
      if (p + pieceLength > end) pieceLength = static_cast<size_t>(end - p);
      memcpy(piece, p, pieceLength);
      consumed = pieceLength;
    }
    if (n + pieceLength + 1 > outSize) break;
    memcpy(out + n, piece, pieceLength);
    n += pieceLength;
    p += consumed;
  }
  out[n] = '\0';
  return n;
}

bool hasWord(const char* list, const char* word) {
  const size_t n = strlen(word);
  const char* p = list;
  while (*p) {
    while (isSpace(*p)) ++p;
    const char* start = p;
    while (*p && !isSpace(*p)) ++p;
    if (static_cast<size_t>(p - start) == n && memcmp(start, word, n) == 0) return true;
  }
  return false;
}

bool XmlReader::nameIs(const char* localName) const { return localEquals(name_, nameLength_, localName); }

void XmlReader::localName(char* out, size_t outSize) const {
  if (outSize == 0) return;
  const char* local;
  size_t length;
  localPart(name_, nameLength_, &local, &length);
  if (length >= outSize) length = outSize - 1;
  memcpy(out, local, length);
  out[length] = '\0';
}

XmlReader::Token XmlReader::next() {
  selfClosing_ = false;
  cdata_ = false;
  for (;;) {
    if (p_ >= end_) return token_ = Token::End;

    if (*p_ != '<') {  // text up to the next '<'
      text_ = p_;
      while (p_ < end_ && *p_ != '<') ++p_;
      textLength_ = static_cast<size_t>(p_ - text_);
      return token_ = Token::Text;
    }

    const char* q = p_ + 1;
    if (q + 3 <= end_ && memcmp(q, "!--", 3) == 0) {  // comment
      const char* close = findText(q + 3, end_, "-->");
      p_ = close < end_ ? close + 3 : end_;
      continue;
    }
    if (q + 8 <= end_ && memcmp(q, "![CDATA[", 8) == 0) {
      text_ = q + 8;
      const char* close = findText(text_, end_, "]]>");
      textLength_ = static_cast<size_t>(close - text_);
      p_ = close < end_ ? close + 3 : end_;
      cdata_ = true;
      return token_ = Token::Text;
    }
    if (q < end_ && (*q == '?' || *q == '!')) {  // <?xml ...?>, <!DOCTYPE ... [ ... ]>
      int brackets = 0;
      while (q < end_ && (*q != '>' || brackets > 0)) {
        if (*q == '[') ++brackets;
        if (*q == ']' && brackets > 0) --brackets;
        ++q;
      }
      p_ = q < end_ ? q + 1 : end_;
      continue;
    }

    const bool closing = q < end_ && *q == '/';
    if (closing) ++q;
    if (q >= end_ || !isNameStart(*q)) {  // a stray '<': it's text
      text_ = p_;
      ++p_;
      while (p_ < end_ && *p_ != '<') ++p_;
      textLength_ = static_cast<size_t>(p_ - text_);
      return token_ = Token::Text;
    }
    name_ = q;
    while (q < end_ && isNameChar(*q)) ++q;
    nameLength_ = static_cast<size_t>(q - name_);
    attrs_ = q;
    // To the '>' that ends the tag, skipping '>' inside quoted values.
    char quote = 0;
    while (q < end_ && (quote || *q != '>')) {
      if (quote) {
        if (*q == quote) quote = 0;
      } else if (*q == '"' || *q == '\'') {
        quote = *q;
      }
      ++q;
    }
    attrsEnd_ = q;
    if (!closing && attrsEnd_ > attrs_ && attrsEnd_[-1] == '/') {
      selfClosing_ = true;
      --attrsEnd_;
    }
    p_ = q < end_ ? q + 1 : end_;
    return token_ = closing ? Token::EndTag : Token::StartTag;
  }
}

bool XmlReader::attributeSpan(const char* localName, const char** value, size_t* length) const {
  if (token_ != Token::StartTag) return false;
  const char* q = attrs_;
  while (q < attrsEnd_) {
    while (q < attrsEnd_ && isSpace(*q)) ++q;
    const char* name = q;
    while (q < attrsEnd_ && !isSpace(*q) && *q != '=') ++q;
    const size_t nameLength = static_cast<size_t>(q - name);
    while (q < attrsEnd_ && isSpace(*q)) ++q;
    const char* v = q;
    size_t vLength = 0;
    if (q < attrsEnd_ && *q == '=') {
      ++q;
      while (q < attrsEnd_ && isSpace(*q)) ++q;
      if (q < attrsEnd_ && (*q == '"' || *q == '\'')) {
        const char quote = *q++;
        v = q;
        while (q < attrsEnd_ && *q != quote) ++q;
        vLength = static_cast<size_t>(q - v);
        if (q < attrsEnd_) ++q;
      } else {  // unquoted (HTML)
        v = q;
        while (q < attrsEnd_ && !isSpace(*q)) ++q;
        vLength = static_cast<size_t>(q - v);
      }
    }
    if (nameLength > 0 && localEquals(name, nameLength, localName)) {
      *value = v;
      *length = vLength;
      return true;
    }
    if (nameLength == 0) ++q;  // not a name at all: step over it
  }
  return false;
}

bool XmlReader::attribute(const char* localName, char* out, size_t outSize) const {
  const char* v;
  size_t length;
  if (!attributeSpan(localName, &v, &length)) {
    if (outSize > 0) out[0] = '\0';
    return false;
  }
  decodeText(v, length, out, outSize);
  return true;
}

bool XmlReader::hasAttribute(const char* localName) const {
  const char* v;
  size_t length;
  return attributeSpan(localName, &v, &length);
}

}  // namespace tome
