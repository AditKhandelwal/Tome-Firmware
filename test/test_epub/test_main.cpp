// EPUB step 6b: the XML reader, link resolving, and reading a book's info
// (container, package, contents) from test EPUBs (tools/epubfixtures.py).

#include <unity.h>

#include <cstring>
#include <string>
#include <vector>

#include "Arena.h"
#include "EpubInfo.h"
#include "EpubPath.h"
#include "HtmlToText.h"
#include "XmlReader.h"
#include "ZipArchive.h"
#include "fixtures.h"

using tome::Arena;
using tome::EpubInfo;
using tome::XmlReader;
using tome::ZipArchive;
using Token = tome::XmlReader::Token;

namespace {

class MemoryFile : public tome::ByteReader {
 public:
  MemoryFile(const unsigned char* data, unsigned int size) : bytes_(data, data + size) {}
  uint32_t size() const override { return static_cast<uint32_t>(bytes_.size()); }
  size_t read(uint32_t offset, uint8_t* out, size_t count) override {
    if (offset >= bytes_.size()) return 0;
    const size_t n = count < bytes_.size() - offset ? count : bytes_.size() - offset;
    memcpy(out, bytes_.data() + offset, n);
    return n;
  }

 private:
  std::vector<uint8_t> bytes_;
};

uint8_t listMemory[16 * 1024];
uint8_t bookMemory[16 * 1024];
uint8_t scratchMemory[64 * 1024];

// Opens one of the fixtures and reads its info.
struct Book {
  MemoryFile file;
  ZipArchive zip;
  Arena book{bookMemory, sizeof(bookMemory)};
  Arena scratch{scratchMemory, sizeof(scratchMemory)};
  EpubInfo info;
  EpubInfo::Status status;

  Book(const unsigned char* data, unsigned int size) : file(data, size) {
    TEST_ASSERT_EQUAL(ZipArchive::Status::Ok, zip.open(file, listMemory, sizeof(listMemory)));
    status = info.read(zip, book, scratch);
  }
  const char* chapterName(int i) { return zip.name(info.chapter(i).zipIndex); }
};

std::string xmlText(XmlReader& xml) {
  char buf[256];
  tome::decodeText(xml.text(), xml.textLength(), buf, sizeof(buf));
  return buf;
}

}  // namespace

// --- XmlReader ---

void test_xml_tags_text_and_attributes() {
  const char* doc =
      "<?xml version='1.0'?><!DOCTYPE x [ <!ENTITY e 'v'> ]><!-- note <b> -->"
      "<opf:item id=\"a\" href='p q.html' data-x=\"1>2\" flag/>x &amp; y<dc:title>T</dc:title>";
  XmlReader xml(doc, strlen(doc));
  TEST_ASSERT_EQUAL(Token::StartTag, xml.next());
  TEST_ASSERT_TRUE(xml.isStart("item"));  // the prefix doesn't matter
  TEST_ASSERT_TRUE(xml.selfClosing());
  char v[32];
  TEST_ASSERT_TRUE(xml.attribute("href", v, sizeof(v)));
  TEST_ASSERT_EQUAL_STRING("p q.html", v);
  TEST_ASSERT_TRUE(xml.attribute("data-x", v, sizeof(v)));
  TEST_ASSERT_EQUAL_STRING("1>2", v);  // '>' inside quotes doesn't end the tag
  TEST_ASSERT_TRUE(xml.hasAttribute("flag"));
  TEST_ASSERT_FALSE(xml.attribute("missing", v, sizeof(v)));
  TEST_ASSERT_EQUAL_STRING("", v);
  TEST_ASSERT_EQUAL(Token::Text, xml.next());
  TEST_ASSERT_EQUAL_STRING("x & y", xmlText(xml).c_str());
  TEST_ASSERT_TRUE(xml.next() == Token::StartTag && xml.isStart("title"));
  TEST_ASSERT_EQUAL(Token::Text, xml.next());
  TEST_ASSERT_TRUE(xml.next() == Token::EndTag && xml.isEnd("title"));
  TEST_ASSERT_EQUAL(Token::End, xml.next());
}

void test_xml_is_forgiving() {
  // Unquoted HTML attribute, a stray '<', CDATA, a cut-off document.
  const char* doc = "<p class=big>1 < 2<![CDATA[a &amp; b]]></p><a href=\"x";
  XmlReader xml(doc, strlen(doc));
  TEST_ASSERT_TRUE(xml.next() == Token::StartTag && xml.isStart("p"));
  char v[16];
  TEST_ASSERT_TRUE(xml.attribute("class", v, sizeof(v)));
  TEST_ASSERT_EQUAL_STRING("big", v);
  TEST_ASSERT_EQUAL(Token::Text, xml.next());  // "1 "
  TEST_ASSERT_EQUAL(Token::Text, xml.next());  // "< 2": a stray '<' is text
  TEST_ASSERT_EQUAL('<', xml.text()[0]);
  TEST_ASSERT_EQUAL(Token::Text, xml.next());
  TEST_ASSERT_TRUE(xml.isCData());
  TEST_ASSERT_EQUAL(0, strncmp(xml.text(), "a &amp; b", xml.textLength()));  // not decoded
  TEST_ASSERT_TRUE(xml.next() == Token::EndTag && xml.isEnd("p"));
  TEST_ASSERT_EQUAL(Token::StartTag, xml.next());  // the cut-off tag still comes back
  TEST_ASSERT_EQUAL(Token::End, xml.next());
}

void test_entities() {
  char out[64];
  const char* in = "&lt;&#233;&#xE9;&nbsp;&mdash;&unknown;&amp";
  tome::decodeText(in, strlen(in), out, sizeof(out));
  TEST_ASSERT_EQUAL_STRING("<\xC3\xA9\xC3\xA9\xC2\xA0\xE2\x80\x94&unknown;&amp", out);
  // Cut on a whole character: "é" (2 bytes) doesn't fit in the last byte.
  tome::decodeText("ab&#233;", 8, out, 4);
  TEST_ASSERT_EQUAL_STRING("ab", out);
  TEST_ASSERT_TRUE(tome::hasWord("nav cover-image", "cover-image"));
  TEST_ASSERT_FALSE(tome::hasWord("cover-images", "cover-image"));
}

// --- links ---

void test_links_resolve() {
  char out[128], frag[32];
  TEST_ASSERT_TRUE(tome::resolveHref("OEBPS", "Text/ch%201.xhtml#start", out, sizeof(out), frag, sizeof(frag)));
  TEST_ASSERT_EQUAL_STRING("OEBPS/Text/ch 1.xhtml", out);
  TEST_ASSERT_EQUAL_STRING("start", frag);
  TEST_ASSERT_TRUE(tome::resolveHref("EPUB/nav", "../text/one.xhtml", out, sizeof(out), frag, sizeof(frag)));
  TEST_ASSERT_EQUAL_STRING("EPUB/text/one.xhtml", out);
  TEST_ASSERT_EQUAL_STRING("", frag);
  TEST_ASSERT_TRUE(tome::resolveHref("a/b", "./c//d.html", out, sizeof(out), nullptr, 0));
  TEST_ASSERT_EQUAL_STRING("a/b/c/d.html", out);
  TEST_ASSERT_TRUE(tome::resolveHref("a/b", "../../x.html", out, sizeof(out), nullptr, 0));
  TEST_ASSERT_EQUAL_STRING("x.html", out);
  TEST_ASSERT_TRUE(tome::resolveHref("a", "/top.html", out, sizeof(out), nullptr, 0));
  TEST_ASSERT_EQUAL_STRING("top.html", out);
  TEST_ASSERT_FALSE(tome::resolveHref("", "../x.html", out, sizeof(out), nullptr, 0));  // above the top
  TEST_ASSERT_FALSE(tome::resolveHref("folder", "long-name.xhtml", out, 8, nullptr, 0));  // doesn't fit
  tome::directoryOf("OEBPS/content.opf", out, sizeof(out));
  TEST_ASSERT_EQUAL_STRING("OEBPS", out);
  tome::directoryOf("content.opf", out, sizeof(out));
  TEST_ASSERT_EQUAL_STRING("", out);
}

// --- books ---

void test_epub2_book() {
  Book b(kEpub2, kEpub2Size);
  TEST_ASSERT_EQUAL(EpubInfo::Status::Ok, b.status);
  TEST_ASSERT_EQUAL_STRING("Pride & Prejudice", b.info.title());
  // Calibre series: a real title of its own stays as it is.
  TEST_ASSERT_EQUAL_STRING("Austen Novels", b.info.series());
  TEST_ASSERT_EQUAL_STRING("2.0", b.info.seriesIndex());
  char shown[64];
  b.info.displayTitle(shown, sizeof(shown));
  TEST_ASSERT_EQUAL_STRING("Pride & Prejudice", shown);
  TEST_ASSERT_EQUAL_STRING("Jane Austen, A. N. Editor", b.info.author());
  TEST_ASSERT_EQUAL_STRING("en", b.info.language());
  TEST_ASSERT_EQUAL_STRING("OEBPS/Images/front.jpg", b.zip.name(b.info.coverZipIndex()));

  // The missing file is skipped; notes stay in order, marked.
  TEST_ASSERT_EQUAL(3, b.info.chapterCount());
  TEST_ASSERT_EQUAL_STRING("OEBPS/Text/ch 1.xhtml", b.chapterName(0));
  TEST_ASSERT_EQUAL_STRING("OEBPS/Text/ch2.xhtml", b.chapterName(1));
  TEST_ASSERT_EQUAL_STRING("OEBPS/Text/notes.xhtml", b.chapterName(2));
  TEST_ASSERT_TRUE(b.info.chapter(1).linear);
  TEST_ASSERT_FALSE(b.info.chapter(2).linear);

  // Contents from the NCX, nested.
  TEST_ASSERT_EQUAL_STRING("OEBPS/toc.ncx", b.zip.name(b.info.tocZipIndex()));
  TEST_ASSERT_EQUAL(4, b.info.tocCount());
  TEST_ASSERT_EQUAL_STRING("Volume I", b.info.toc(0).label);
  TEST_ASSERT_EQUAL(0, b.info.toc(0).depth);
  TEST_ASSERT_EQUAL(0, b.info.toc(0).chapter);
  TEST_ASSERT_EQUAL_STRING("Chapter 1 \xE2\x80\x94 It is a truth", b.info.toc(1).label);
  TEST_ASSERT_EQUAL(1, b.info.toc(1).depth);
  TEST_ASSERT_EQUAL(0, b.info.toc(1).chapter);
  TEST_ASSERT_EQUAL_STRING("start", b.info.toc(1).fragment);
  TEST_ASSERT_EQUAL(1, b.info.toc(2).chapter);
  TEST_ASSERT_EQUAL(1, b.info.toc(2).depth);
  TEST_ASSERT_EQUAL_STRING("Notes", b.info.toc(3).label);
  TEST_ASSERT_EQUAL(0, b.info.toc(3).depth);
  TEST_ASSERT_EQUAL(2, b.info.toc(3).chapter);

  // The name to show for each chapter.
  TEST_ASSERT_EQUAL(1, b.info.tocEntryForChapter(0));  // "Chapter 1", not "Volume I"
  TEST_ASSERT_EQUAL(2, b.info.tocEntryForChapter(1));
  TEST_ASSERT_EQUAL(3, b.info.tocEntryForChapter(2));
  TEST_ASSERT_EQUAL(3, b.info.tocEntryForChapter(7));  // no entry of its own: the last one before
}

void test_epub3_book() {
  Book b(kEpub3, kEpub3Size);
  TEST_ASSERT_EQUAL(EpubInfo::Status::Ok, b.status);
  TEST_ASSERT_EQUAL_STRING("Shadow Slave", b.info.title());
  TEST_ASSERT_EQUAL_STRING("Guiltythree", b.info.author());
  // EPUB 3 series: the title is only the series' name, so the volume is added.
  TEST_ASSERT_EQUAL_STRING("Shadow Slave", b.info.series());
  TEST_ASSERT_EQUAL_STRING("3", b.info.seriesIndex());
  char shown[64];
  b.info.displayTitle(shown, sizeof(shown));
  TEST_ASSERT_EQUAL_STRING("Shadow Slave 3", shown);
  // properties="cover-image" wins over a <meta> that names an HTML page.
  TEST_ASSERT_EQUAL_STRING("EPUB/images/c.png", b.zip.name(b.info.coverZipIndex()));
  TEST_ASSERT_EQUAL(3, b.info.chapterCount());
  TEST_ASSERT_EQUAL_STRING("EPUB/text/one.xhtml", b.chapterName(1));

  // Contents from the nav (not the NCX, not the landmarks list).
  TEST_ASSERT_EQUAL_STRING("EPUB/nav/nav.xhtml", b.zip.name(b.info.tocZipIndex()));
  TEST_ASSERT_EQUAL(3, b.info.tocCount());
  TEST_ASSERT_EQUAL_STRING("Part One", b.info.toc(0).label);  // a heading without a link
  TEST_ASSERT_EQUAL(-1, b.info.toc(0).chapter);
  TEST_ASSERT_EQUAL(0, b.info.toc(0).depth);
  TEST_ASSERT_EQUAL_STRING("Chapter 1: Nightmare Begins", b.info.toc(1).label);  // <i> text kept
  TEST_ASSERT_EQUAL(1, b.info.toc(1).depth);
  TEST_ASSERT_EQUAL(1, b.info.toc(1).chapter);
  TEST_ASSERT_EQUAL(2, b.info.toc(2).chapter);
  TEST_ASSERT_EQUAL_STRING("s2", b.info.toc(2).fragment);
  TEST_ASSERT_EQUAL(-1, b.info.tocEntryForChapter(0));  // the title page: nothing names it
  TEST_ASSERT_EQUAL(1, b.info.tocEntryForChapter(1));
  TEST_ASSERT_EQUAL(2, b.info.tocEntryForChapter(2));
}

void test_bare_book_still_reads() {
  Book b(kBareEpub, kBareEpubSize);
  TEST_ASSERT_EQUAL(EpubInfo::Status::Ok, b.status);
  TEST_ASSERT_EQUAL_STRING("Bare", b.info.title());
  TEST_ASSERT_EQUAL_STRING("", b.info.series());
  char shown[64];
  b.info.displayTitle(shown, sizeof(shown));
  TEST_ASSERT_EQUAL_STRING("Bare", shown);
  TEST_ASSERT_EQUAL_STRING("", b.info.author());
  TEST_ASSERT_EQUAL_STRING("img/Cover.JPG", b.zip.name(b.info.coverZipIndex()));  // the guess
  TEST_ASSERT_EQUAL(1, b.info.chapterCount());
  TEST_ASSERT_EQUAL(0, b.info.tocCount());
  TEST_ASSERT_EQUAL(-1, b.info.tocZipIndex());
}

void test_broken_books() {
  Book none(kNoContainerEpub, kNoContainerEpubSize);
  TEST_ASSERT_EQUAL(EpubInfo::Status::NoContainer, none.status);

  // Too little memory is reported, not overrun.
  MemoryFile file(kEpub2, kEpub2Size);
  ZipArchive zip;
  TEST_ASSERT_EQUAL(ZipArchive::Status::Ok, zip.open(file, listMemory, sizeof(listMemory)));
  Arena tinyBook(bookMemory, 64);
  Arena scratch(scratchMemory, sizeof(scratchMemory));
  EpubInfo info;
  TEST_ASSERT_EQUAL(EpubInfo::Status::NoRoom, info.read(zip, tinyBook, scratch));
  Arena book(bookMemory, sizeof(bookMemory));
  Arena tinyScratch(scratchMemory, 200);
  TEST_ASSERT_EQUAL(EpubInfo::Status::NoRoom, info.read(zip, book, tinyScratch));
}


// --- chapter HTML -> marked text ---

namespace {

// The converted text with its marks spelled out, to compare readably.
std::string marked(const char* html, int* anchorCount = nullptr, std::vector<std::string>* anchors = nullptr,
                   std::vector<uint32_t>* offsets = nullptr) {
  static char out[8192];
  Arena arena(bookMemory, sizeof(bookMemory));
  const tome::ConvertedText r = tome::htmlToText(html, strlen(html), out, sizeof(out), &arena);
  TEST_ASSERT_FALSE(r.truncated);
  TEST_ASSERT_EQUAL(0, out[r.length]);
  if (anchorCount) *anchorCount = r.anchorCount;
  for (int i = 0; anchors && i < r.anchorCount; ++i) {
    anchors->push_back(r.anchors[i].id);
    if (offsets) offsets->push_back(r.anchors[i].offset);
  }
  std::string s;
  for (uint32_t i = 0; i < r.length; ++i) {
    switch (out[i]) {
      case 0x01: s += "[b]"; break;
      case 0x02: s += "[/b]"; break;
      case 0x03: s += "[i]"; break;
      case 0x04: s += "[/i]"; break;
      case 0x05: s += "[H]"; break;
      case 0x07: s += "[*]"; break;
      case 0x0B: s += "[br]"; break;
      case '\n': s += "|"; break;
      default: s += out[i];
    }
  }
  return s;
}

}  // namespace

void test_html_paragraphs_and_spaces() {
  TEST_ASSERT_EQUAL_STRING("One two three.|Next paragraph.|",
                           marked("<html><head><title>Not this</title><style>p{x:y}</style></head><body>\n"
                                  "  <p>One   two\n   three.</p>\n<p>  Next <span>paragraph</span>.</p></body></html>").c_str());
  // Text straight in <body> or a <div>, nested blocks: no empty paragraphs.
  TEST_ASSERT_EQUAL_STRING("Loose text|Inner|", marked("<body>Loose text<div><div><p>Inner</p></div></div></body>").c_str());
}

void test_html_styles_never_cross_paragraphs() {
  TEST_ASSERT_EQUAL_STRING("A [b]bold[/b] and [i]italic[/i] word.|",
                           marked("<p>A <b>bold</b> and <em>italic</em> word.</p>").c_str());
  // An <i> around two paragraphs: closed at the end of the first, reopened in the second.
  TEST_ASSERT_EQUAL_STRING("[i]one[/i]|[i]two[/i]|", marked("<i><p>one</p><p>two</p></i>").c_str());
  // Styles open only where text is (no empty [b][/b]).
  TEST_ASSERT_EQUAL_STRING("x|", marked("<p><b> </b>x</p>").c_str());
  TEST_ASSERT_EQUAL_STRING("[b][i]both[/b][/i]|", marked("<p><strong><i>both</i></strong></p>").c_str());
}

void test_html_headings_breaks_and_lists() {
  TEST_ASSERT_EQUAL_STRING("[H]Chapter 1: Nightmare Begins|Text.|",
                           marked("<h2 class='chapter-title'>Chapter 1: Nightmare Begins</h2><p>Text.</p>").c_str());
  TEST_ASSERT_EQUAL_STRING("line one[br]line two|", marked("<p>line one<br/>line two<br/><br/></p>").c_str());
  TEST_ASSERT_EQUAL_STRING("Before|[*]|After|", marked("<p>Before</p><hr/><p>After</p>").c_str());
  TEST_ASSERT_EQUAL_STRING("- a|- b|1. x|2. y|", marked("<ul><li>a</li><li>b</li></ul><ol><li>x</li><li>y</li></ol>").c_str());
  TEST_ASSERT_EQUAL_STRING("  keep  this[br]  and this|", marked("<pre>  keep  this\n  and this</pre>").c_str());
}

void test_html_spacers_entities_and_skips() {
  // Empty <p>s and &nbsp; paragraphs: one empty line, never two, none at the start.
  TEST_ASSERT_EQUAL_STRING("a||b|", marked("<p>&nbsp;</p><p>a</p><p></p><p>&#160;</p><p/><p>b</p>").c_str());
  TEST_ASSERT_EQUAL_STRING("Caf\xC3\xA9 \xE2\x80\x94 A&B\xC2\xA0" "C|", marked("<p>Caf&eacute; &mdash; A&amp;B&nbsp;C</p>").c_str());
  // Ruby: the reading (rt) dropped; hidden things dropped; scripts dropped.
  TEST_ASSERT_EQUAL_STRING("\xE6\xBC\xA2|shown|",
                           marked("<p><ruby>\xE6\xBC\xA2<rp>(</rp><rt>kan</rt><rp>)</rp></ruby></p>"
                                  "<p hidden=''>secret</p><script>var x = '<p>no</p>';</script><p>shown</p>").c_str());
  // A control character in the book can't pose as a mark.
  TEST_ASSERT_EQUAL_STRING("ab|", marked("<p>a\x01" "b</p>").c_str());
}

void test_html_anchors() {
  std::vector<std::string> ids;
  std::vector<uint32_t> at;
  int count = 0;
  const std::string text =
      marked("<p id='top'>First</p><h2 id='part2'>Two</h2><p>x <a id='note'/>y <span id='kobo.1.1'>z</span></p>",
             &count, &ids, &at);
  TEST_ASSERT_EQUAL(3, count);  // kobo.* ids are skipped
  TEST_ASSERT_EQUAL_STRING("top", ids[0].c_str());
  TEST_ASSERT_EQUAL(0, at[0]);
  TEST_ASSERT_EQUAL_STRING("part2", ids[1].c_str());
  TEST_ASSERT_EQUAL(6, at[1]);  // "First\n" is 6 bytes: the heading starts there
  TEST_ASSERT_EQUAL_STRING("note", ids[2].c_str());
}

void test_html_room() {
  // Too small an output: cut, flagged, still 0-terminated, never overrun.
  char out[8];
  memset(out, 'Z', sizeof(out));
  const char* html = "<p>a long paragraph of text</p>";
  const tome::ConvertedText r = tome::htmlToText(html, strlen(html), out, 6, nullptr);
  TEST_ASSERT_TRUE(r.truncated);
  TEST_ASSERT_EQUAL(5, r.length);
  TEST_ASSERT_EQUAL(0, out[5]);
  TEST_ASSERT_EQUAL('Z', out[6]);
  TEST_ASSERT_TRUE(tome::convertedRoom(4) >= strlen("\n12. "));  // "<li>" can become "12. "
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_xml_tags_text_and_attributes);
  RUN_TEST(test_xml_is_forgiving);
  RUN_TEST(test_entities);
  RUN_TEST(test_links_resolve);
  RUN_TEST(test_epub2_book);
  RUN_TEST(test_epub3_book);
  RUN_TEST(test_bare_book_still_reads);
  RUN_TEST(test_broken_books);
  RUN_TEST(test_html_paragraphs_and_spaces);
  RUN_TEST(test_html_styles_never_cross_paragraphs);
  RUN_TEST(test_html_headings_breaks_and_lists);
  RUN_TEST(test_html_spacers_entities_and_skips);
  RUN_TEST(test_html_anchors);
  RUN_TEST(test_html_room);
  return UNITY_END();
}
