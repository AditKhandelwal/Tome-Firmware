#include "HtmlToText.h"

#include <cstdio>
#include <cstring>

#include "XmlReader.h"

namespace tome {

namespace {

bool isOneOf(const XmlReader& xml, const char* const* names, size_t count) {
  for (size_t i = 0; i < count; ++i) {
    if (xml.nameIs(names[i])) return true;
  }
  return false;
}

// Elements that are paragraphs (or hold them): a new line before and after.
const char* const kBlocks[] = {"p",     "div",     "li",      "blockquote", "ul",      "ol",     "dl",
                               "dt",    "dd",      "table",   "tr",         "section", "article", "header",
                               "footer", "aside",  "figure",  "figcaption", "center",  "address", "nav",
                               "main",  "body",    "caption", "h1",         "h2",      "h3",     "h4",
                               "h5",    "h6",      "pre"};
const char* const kHeadings[] = {"h1", "h2", "h3", "h4", "h5", "h6"};
const char* const kBold[] = {"b", "strong"};
const char* const kItalic[] = {"i", "em", "cite", "dfn", "var"};
// Dropped with everything inside them.
const char* const kSkipped[] = {"head", "style", "script", "title", "svg", "math", "rt", "rp", "noscript", "template"};

class Converter {
 public:
  Converter(char* out, size_t outSize, Arena* anchors)
      : out_(out), room_(outSize > 0 ? outSize - 1 : 0), hasRoom_(out != nullptr && outSize > 0), anchorArena_(anchors) {}

  ConvertedText run(const char* html, size_t length) {
    // Anchors: count the ids first (the chapter is in memory, so a second
    // pass is cheap) and keep room for exactly that many.
    if (anchorArena_ != nullptr) {
      int ids = 0;
      XmlReader scan(html, length);
      while (scan.next() != XmlReader::Token::End) {
        if (scan.token() == XmlReader::Token::StartTag && scan.hasAttribute("id")) ++ids;
      }
      if (ids > kMaxAnchors) ids = kMaxAnchors;
      anchorRoom_ = ids;
      if (ids > 0) {
        result_.anchors = static_cast<HtmlAnchor*>(anchorArena_->alloc(sizeof(HtmlAnchor) * ids));
        if (result_.anchors == nullptr) result_.anchorsDropped = true;
      }
    }

    XmlReader xml(html, length);
    while (xml.next() != XmlReader::Token::End) {
      switch (xml.token()) {
        case XmlReader::Token::StartTag: start(xml); break;
        case XmlReader::Token::EndTag: end(xml); break;
        case XmlReader::Token::Text:
          if (skipDepth_ == 0) text(xml);
          break;
        case XmlReader::Token::End: break;
      }
    }
    endParagraph(false);
    if (hasRoom_) out_[length_] = '\0';
    result_.length = static_cast<uint32_t>(length_);
    return result_;
  }

 private:
  // --- output ---
  void put(char c) {
    if (hasRoom_ && length_ < room_) {
      out_[length_++] = c;
    } else {
      result_.truncated = true;
    }
  }
  void put(const char* s) {
    while (*s) put(*s++);
  }

  // Before visible text: the paragraph's heading mark, a pending space, and
  // the styles that should be on.
  void beforeVisible() {
    if (!hasContent_) {
      paragraphStart_ = length_;
      if (headingDepth_ > 0) put(mark::kHeading);
      hasContent_ = true;
      pendingSpace_ = false;
      visible_ = false;
    }
    // Styles that end close before the space, styles that start open after
    // it: "a <b>bold</b> word" -> "a [b]bold[/b] word", spaces unstyled.
    const bool bold = boldDepth_ > 0, italic = italicDepth_ > 0;
    if (boldOn_ && !bold) put(mark::kBoldOff), boldOn_ = false;
    if (italicOn_ && !italic) put(mark::kItalicOff), italicOn_ = false;
    if (pendingSpace_) {
      put(' ');
      pendingSpace_ = false;
    }
    if (bold && !boldOn_) put(mark::kBoldOn), boldOn_ = true;
    if (italic && !italicOn_) put(mark::kItalicOn), italicOn_ = true;
  }

  // Ends the current paragraph. `spacer`: an empty <p> asks for an empty line.
  void endParagraph(bool spacer) {
    if (hasContent_) {
      while (length_ > paragraphStart_ && out_[length_ - 1] == mark::kLineBreak) --length_;  // trailing <br>s
      if (!visible_) {
        // Only spaces, &nbsp; or <br>: a spacer, not text.
        length_ = paragraphStart_;
        hasContent_ = false;
        boldOn_ = italicOn_ = false;
        spacer = true;
      }
    }
    if (hasContent_) {
      if (boldOn_) put(mark::kBoldOff);
      if (italicOn_) put(mark::kItalicOff);
      boldOn_ = italicOn_ = false;
      put('\n');
      hasContent_ = false;
      lastWasEmptyLine_ = false;
    } else if (spacer && !lastWasEmptyLine_ && length_ > 0) {
      put('\n');  // one empty line, never two in a row, none at the very start
      lastWasEmptyLine_ = true;
    }
    pendingSpace_ = false;
  }

  void recordAnchor(const XmlReader& xml) {
    if (result_.anchors == nullptr || !xml.hasAttribute("id")) return;
    char id[128];
    xml.attribute("id", id, sizeof(id));
    if (id[0] == '\0' || strncmp(id, "kobo.", 5) == 0) return;  // Kobo adds one per sentence
    if (result_.anchorCount >= anchorRoom_) {
      result_.anchorsDropped = true;
      return;
    }
    char* copy = anchorArena_->copy(id, strlen(id));
    if (copy == nullptr) {
      result_.anchorsDropped = true;
      return;
    }
    // Where the element's text will start: after a pending paragraph end.
    result_.anchors[result_.anchorCount++] = {copy, static_cast<uint32_t>(length_)};
  }

  // --- tags ---
  void start(const XmlReader& xml) {
    if (skipDepth_ > 0) {
      if (!xml.selfClosing() && xml.nameIs(skipName_)) ++skipDepth_;
      return;
    }
    if (xml.selfClosing() && !xml.nameIs("br") && !xml.nameIs("hr") && !xml.nameIs("p")) {
      recordAnchor(xml);  // <a id="x"/>: an anchor and nothing else
      return;
    }
    if (isOneOf(xml, kSkipped, sizeof(kSkipped) / sizeof(*kSkipped)) || xml.hasAttribute("hidden")) {
      if (xml.selfClosing()) return;
      skipDepth_ = 1;
      copyName(xml);
      return;
    }
    if (xml.nameIs("br")) {
      if (hasContent_) {
        put(mark::kLineBreak);
        pendingSpace_ = false;
      }
      return;
    }
    if (xml.nameIs("hr")) {
      endParagraph(false);
      put(mark::kSceneBreak);
      put('\n');
      lastWasEmptyLine_ = false;
      return;
    }
    if (xml.nameIs("p") && xml.selfClosing()) {
      endParagraph(true);
      return;
    }
    if (isOneOf(xml, kBlocks, sizeof(kBlocks) / sizeof(*kBlocks))) {
      endParagraph(false);
      recordAnchor(xml);
      if (isOneOf(xml, kHeadings, 6)) ++headingDepth_;
      if (xml.nameIs("pre")) ++preDepth_;
      if (xml.nameIs("ul") || xml.nameIs("ol")) {
        if (listDepth_ < kMaxLists) lists_[listDepth_] = {xml.nameIs("ol"), 0};
        ++listDepth_;
      }
      if (xml.nameIs("li")) {
        // The marker counts as text: "- " or "3. ".
        char marker[16] = "- ";
        if (listDepth_ > 0 && listDepth_ <= kMaxLists && lists_[listDepth_ - 1].ordered) {
          snprintf(marker, sizeof(marker), "%d. ", ++lists_[listDepth_ - 1].counter);
        }
        beforeVisible();
        visible_ = true;
        put(marker);
      }
      return;
    }
    recordAnchor(xml);
    if (isOneOf(xml, kBold, 2)) ++boldDepth_;
    if (isOneOf(xml, kItalic, sizeof(kItalic) / sizeof(*kItalic))) ++italicDepth_;
    if (xml.nameIs("td") || xml.nameIs("th")) pendingSpace_ = hasContent_;  // cells side by side
  }

  void end(const XmlReader& xml) {
    if (skipDepth_ > 0) {
      if (xml.nameIs(skipName_)) --skipDepth_;
      return;
    }
    if (isOneOf(xml, kBlocks, sizeof(kBlocks) / sizeof(*kBlocks))) {
      // An empty <p></p> is a spacer; an empty <div> is just structure.
      endParagraph(xml.nameIs("p"));
      if (isOneOf(xml, kHeadings, 6) && headingDepth_ > 0) --headingDepth_;
      if (xml.nameIs("pre") && preDepth_ > 0) --preDepth_;
      if ((xml.nameIs("ul") || xml.nameIs("ol")) && listDepth_ > 0) --listDepth_;
      return;
    }
    if (isOneOf(xml, kBold, 2) && boldDepth_ > 0) --boldDepth_;
    if (isOneOf(xml, kItalic, sizeof(kItalic) / sizeof(*kItalic)) && italicDepth_ > 0) --italicDepth_;
  }

  // Remembers which element is being skipped, to find its end tag.
  void copyName(const XmlReader& xml) { xml.localName(skipName_, sizeof(skipName_)); }

  // --- text ---
  void text(const XmlReader& xml) {
    // Decoded in pieces of up to 1 KB (decoding never makes text longer).
    // A piece never ends inside an entity or a UTF-8 character.
    static char buf[1024 + 1];  // static: loop()'s stack on the reader is small
    const char* p = xml.text();
    const char* end = p + xml.textLength();
    while (p < end) {
      const char* stop = end - p > 1024 ? p + 1024 : end;
      if (stop < end) {
        for (const char* q = stop - 1; q > p && stop - q < 12; --q) {
          if (*q == '&') {
            stop = q;
            break;
          }
        }
        while (stop > p + 1 && (static_cast<uint8_t>(*stop) & 0xC0) == 0x80) --stop;
      }
      size_t n;
      if (xml.isCData()) {
        n = static_cast<size_t>(stop - p);
        memcpy(buf, p, n);
        buf[n] = '\0';
      } else {
        n = decodeText(p, static_cast<size_t>(stop - p), buf, sizeof(buf));
      }
      emit(buf, n);
      p = stop;
    }
  }

  void emit(const char* s, size_t n) {
    for (size_t i = 0; i < n; ++i) {
      const char c = s[i];
      const uint8_t u = static_cast<uint8_t>(c);
      if (preDepth_ > 0) {
        if (c == '\r') continue;
        if (c == '\n') {
          if (hasContent_) put(mark::kLineBreak);
          continue;
        }
        if (u < 0x20 && c != '\t') continue;
        beforeVisible();
        if (c != ' ' && c != '\t') visible_ = true;
        put(c == '\t' ? ' ' : c);
        continue;
      }
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f') {
        if (hasContent_) pendingSpace_ = true;
        continue;
      }
      if (u < 0x20) continue;  // stray control characters would read as marks
      beforeVisible();
      // &nbsp; (C2 A0) alone doesn't make a paragraph real text.
      if (!(u == 0xC2 && i + 1 < n && static_cast<uint8_t>(s[i + 1]) == 0xA0) && u != 0xA0) visible_ = true;
      put(c);
    }
  }

  static constexpr int kMaxLists = 8;
  struct List {
    bool ordered;
    int counter;
  };

  char* out_;
  size_t room_;  // bytes for text (one more is kept for the final 0)
  bool hasRoom_;
  size_t length_ = 0;
  ConvertedText result_;
  Arena* anchorArena_ = nullptr;
  int anchorRoom_ = 0;

  bool hasContent_ = false;   // the current paragraph has started
  bool visible_ = false;      // ... and has something besides spaces / &nbsp;
  bool pendingSpace_ = false;
  bool lastWasEmptyLine_ = true;  // so a book never starts with an empty line
  size_t paragraphStart_ = 0;
  bool boldOn_ = false, italicOn_ = false;  // marks written in this paragraph
  int boldDepth_ = 0, italicDepth_ = 0, headingDepth_ = 0, preDepth_ = 0;
  int skipDepth_ = 0;
  char skipName_[16] = "";
  List lists_[kMaxLists] = {};
  int listDepth_ = 0;
};

}  // namespace

ConvertedText htmlToText(const char* html, size_t length, char* out, size_t outSize, Arena* anchorArena) {
  Converter converter(out, outSize, anchorArena);
  return converter.run(html, length);
}

}  // namespace tome
