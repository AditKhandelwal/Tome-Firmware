// XmlReader: walks XML (or sloppy XHTML) that is already in memory, one
// piece at a time: a start tag, an end tag, or a run of text.
//
//   XmlReader xml(text, length);
//   while (xml.next() != XmlReader::Token::End) {
//     if (xml.isStart("item")) xml.attribute("href", buf, sizeof(buf));
//   }
//
// A "pull" reader: the caller asks for the next piece, so a parser is a plain
// loop with a few flags, and nothing like a document tree is built.
//
// Forgiving on purpose (books are often sloppy): no validation, unknown
// entities kept as written, unquoted attribute values allowed, a stray '<'
// is text. Comments, <?...?> and <!DOCTYPE ...> are skipped; CDATA becomes
// text. Names are matched on their local part, so "dc:title", "opf:item" and
// "item" all match "title" / "item" (EPUB files use prefixes inconsistently).
//
// Plain C++ only.

#pragma once

#include <cstddef>
#include <cstdint>

namespace tome {

class XmlReader {
 public:
  enum class Token : uint8_t { StartTag, EndTag, Text, End };

  XmlReader(const char* data, size_t length) : p_(data), end_(data + length) {}

  Token next();
  Token token() const { return token_; }

  // Tags. isStart/isEnd compare the local name (after any "prefix:").
  bool isStart(const char* localName) const { return token_ == Token::StartTag && nameIs(localName); }
  bool isEnd(const char* localName) const { return token_ == Token::EndTag && nameIs(localName); }
  bool nameIs(const char* localName) const;
  bool selfClosing() const { return selfClosing_; }  // <item ... />: no EndTag follows
  // The current tag's local name ("dc:title" -> "title"), cut to fit.
  void localName(char* out, size_t outSize) const;

  // An attribute of the current start tag, entities decoded, cut to fit
  // `out` (always '\0'-terminated). False if the tag has no such attribute.
  bool attribute(const char* localName, char* out, size_t outSize) const;
  bool hasAttribute(const char* localName) const;

  // Text: the raw bytes (entities not decoded; use decodeText). CDATA counts
  // as text that must not be decoded (isCData()).
  const char* text() const { return text_; }
  size_t textLength() const { return textLength_; }
  bool isCData() const { return cdata_; }

 private:
  bool attributeSpan(const char* localName, const char** value, size_t* length) const;

  const char* p_;
  const char* end_;
  Token token_ = Token::End;
  const char* name_ = nullptr;
  size_t nameLength_ = 0;
  const char* attrs_ = nullptr;  // between the name and '>' (or "/>")
  const char* attrsEnd_ = nullptr;
  bool selfClosing_ = false;
  const char* text_ = nullptr;
  size_t textLength_ = 0;
  bool cdata_ = false;
};

// Copies `length` bytes of XML text to `out` with entities decoded (&amp;,
// &#233;, &#xE9;, and common HTML ones like &nbsp; and &mdash;, as UTF-8).
// Unknown entities stay as written. Returns the bytes written (out is
// '\0'-terminated, cut on a character boundary if it doesn't fit).
size_t decodeText(const char* text, size_t length, char* out, size_t outSize);

// True if `list` (space-separated words, like properties="nav cover-image")
// has `word`.
bool hasWord(const char* list, const char* word);

}  // namespace tome
