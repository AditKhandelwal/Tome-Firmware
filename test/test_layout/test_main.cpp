// Tests for PageLayout (lines and pages from a byte position), with a fake
// font where every character is 10 px wide and lines are 20 px apart.

#include <unity.h>

#include <cstring>
#include <string>
#include <vector>

#include "GlyphCache.h"
#include "PageLayout.h"

using namespace tome;

namespace {

// Every character 10 px wide (so a 100 px line holds 10); '#' is missing.
class MonoSource : public GlyphSource {
 public:
  int ascender() const override { return 15; }
  int lineHeight() const override { return 20; }
  int maxGlyphWidth() const override { return 10; }
  int maxGlyphHeight() const override { return 20; }
  Result render(uint32_t cp, GlyphMetrics& m, uint8_t*, size_t) override {
    if (cp == '#') return Result::Missing;
    m = GlyphMetrics{};
    m.advance = 10;
    return Result::Ok;  // no picture needed for layout
  }
};

// A whole "book" in memory, as BookPager holds a section.
class StringBook {
 public:
  explicit StringBook(std::string text) : text_(std::move(text)) {}
  uint32_t size() const { return static_cast<uint32_t>(text_.size()); }
  TextSpan span() const {  // c_str() ends in a 0, as TextSpan needs
    return TextSpan{reinterpret_cast<const uint8_t*>(text_.c_str()), 0, size()};
  }
  std::string text_;
};

struct Fixture {
  MonoSource source;
  std::vector<uint64_t> memory = std::vector<uint64_t>(64 * 1024 / 8);
  GlyphCache glyphs{source, reinterpret_cast<uint8_t*>(memory.data()), 64 * 1024};
  PageLayout layout;
  Page page;
  explicit Fixture(int width = 100, int height = 200) : layout(width, height) {}

  // Lays out from `start` and returns the page's lines as strings.
  std::vector<std::string> lines(StringBook& book, uint32_t start = 0) {
    TEST_ASSERT_TRUE(layout.layout(glyphs, book.span(), start, page));
    std::vector<std::string> out;
    for (int i = 0; i < page.lineCount; ++i)
      out.push_back(book.text_.substr(page.lines[i].start, page.lines[i].end - page.lines[i].start));
    return out;
  }
};

void assertLines(const std::vector<std::string>& expected, const std::vector<std::string>& actual) {
  TEST_ASSERT_EQUAL_MESSAGE(expected.size(), actual.size(), "line count");
  for (size_t i = 0; i < expected.size(); ++i) TEST_ASSERT_EQUAL_STRING(expected[i].c_str(), actual[i].c_str());
}

const std::string kKanji = "\xE7\x8C\xAB";   // 猫 (3 bytes)
const std::string kMaru = "\xE3\x80\x82";    // 。
const std::string kKagi = "\xE3\x80\x8C";    // 「
std::string repeat(const std::string& s, int n) {
  std::string out;
  for (int i = 0; i < n; ++i) out += s;
  return out;
}

}  // namespace

void test_wraps_at_spaces() {
  Fixture f;
  StringBook book("hello world foo");
  assertLines({"hello", "world foo"}, f.lines(book));
  TEST_ASSERT_EQUAL(book.size(), f.page.next);
}

void test_word_that_exactly_fills_the_line_then_a_space() {
  Fixture f;
  StringBook book("aaaaaaaaaa bbb");  // 10 a's = exactly 100 px
  assertLines({"aaaaaaaaaa", "bbb"}, f.lines(book));
}

void test_spaces_at_a_wrap_are_dropped() {
  Fixture f;
  StringBook book("aaaaaaaa     bbbb");
  assertLines({"aaaaaaaa", "bbbb"}, f.lines(book));
}

void test_long_word_is_split() {
  Fixture f;
  StringBook book("abcdefghijklmno");
  assertLines({"abcdefghij", "klmno"}, f.lines(book));
}

void test_newlines_and_blank_lines() {
  Fixture f;
  StringBook book("one\n\ntwo\r\nthree\rfour");
  assertLines({"one", "", "two", "three", "four"}, f.lines(book));
}

void test_indentation_after_newline_is_kept() {
  Fixture f;
  StringBook book("a\n  b");
  assertLines({"a", "  b"}, f.lines(book));
}

void test_trailing_spaces_before_newline_not_drawn() {
  Fixture f;
  StringBook book("abc   \ndef");
  assertLines({"abc", "def"}, f.lines(book));
}

void test_japanese_breaks_between_any_characters() {
  Fixture f;
  StringBook book(repeat(kKanji, 12));
  assertLines({repeat(kKanji, 10), repeat(kKanji, 2)}, f.lines(book));
}

void test_kinsoku_closing_mark_never_starts_a_line() {
  Fixture f;
  // 10 kanji fill the line; 。 can't start the next, so the 10th kanji moves
  // down with it.
  StringBook book(repeat(kKanji, 10) + kMaru);
  assertLines({repeat(kKanji, 9), kKanji + kMaru}, f.lines(book));
}

void test_kinsoku_opening_bracket_never_ends_a_line() {
  Fixture f;
  // 「 as the 10th character would end line 1: it moves down instead.
  StringBook book(repeat(kKanji, 9) + kKagi + kKanji);
  assertLines({repeat(kKanji, 9), kKagi + kKanji}, f.lines(book));
}

void test_mixed_latin_and_japanese() {
  Fixture f;
  // "abc" then kanji: a break is allowed between c and the kanji.
  StringBook book("abcdefgh" + repeat(kKanji, 3));
  assertLines({"abcdefgh" + repeat(kKanji, 2), kKanji}, f.lines(book));
}

void test_missing_character_measured_as_question_mark() {
  Fixture f;
  StringBook book("#########ab");  // '#' is missing: drawn as '?', still 10 px
  assertLines({"#########a", "b"}, f.lines(book));
}

void test_byte_order_mark_skipped_at_start_only() {
  Fixture f;
  StringBook book("\xEF\xBB\xBFhi");
  assertLines({"hi"}, f.lines(book));
}

void test_pages_hold_as_many_lines_as_fit_and_chain() {
  Fixture f(100, 60);  // 60 / 20 = 3 lines
  StringBook book("1\n2\n3\n4\n5");
  assertLines({"1", "2", "3"}, f.lines(book));
  const uint32_t second = f.page.next;
  TEST_ASSERT_EQUAL(6, second);  // just after "3\n"
  assertLines({"4", "5"}, f.lines(book, second));
  TEST_ASSERT_EQUAL(book.size(), f.page.next);
}

void test_span_with_a_base_offset() {
  // A section that starts at book offset 1000: positions are book offsets.
  Fixture f;
  const std::string text = "hello world foo";
  const TextSpan span{reinterpret_cast<const uint8_t*>(text.c_str()), 1000, static_cast<uint32_t>(text.size())};
  TEST_ASSERT_TRUE(f.layout.layout(f.glyphs, span, 1000, f.page));
  TEST_ASSERT_EQUAL(2, f.page.lineCount);
  TEST_ASSERT_EQUAL(1000, f.page.lines[0].start);
  TEST_ASSERT_EQUAL(1005, f.page.lines[0].end);
  TEST_ASSERT_EQUAL(1006, f.page.lines[1].start);
  TEST_ASSERT_EQUAL(1000 + text.size(), f.page.next);
  TEST_ASSERT_FALSE(f.layout.layout(f.glyphs, span, 999, f.page));  // outside the span
}

void test_empty_page_at_end() {
  Fixture f;
  StringBook book("abc");
  TEST_ASSERT_TRUE(f.layout.layout(f.glyphs, book.span(), 3, f.page));
  TEST_ASSERT_EQUAL(0, f.page.lineCount);
  TEST_ASSERT_EQUAL(3, f.page.next);
}

void test_a_page_never_holds_more_lines_than_fit() {
  Fixture f(100, 20 * kMaxLinesPerPage + 500);  // taller than the line limit
  StringBook book(repeat(kKanji, 7000));
  TEST_ASSERT_TRUE(f.layout.layout(f.glyphs, book.span(), 0, f.page));
  TEST_ASSERT_EQUAL(kMaxLinesPerPage, f.page.lineCount);
  TEST_ASSERT_EQUAL(kMaxLinesPerPage * 10 * 3, f.page.next);  // 10 kanji of 3 bytes per line
}

void test_break_rules() {
  TEST_ASSERT_TRUE(isCjk(0x732B));
  TEST_ASSERT_FALSE(isCjk('a'));
  TEST_ASSERT_FALSE(canBreakBetween('a', 'b'));
  TEST_ASSERT_TRUE(canBreakBetween(0x732B, 0x732B));
  TEST_ASSERT_FALSE(canBreakBetween(0x732B, 0x3002));  // before 。
  TEST_ASSERT_FALSE(canBreakBetween(0x300C, 0x732B));  // after 「
}

void setUp() {}
void tearDown() {}


void test_marks_take_no_room() {
  // "\x01" bold on, "\x02" bold off: no width, so 10 characters still fit.
  Fixture f;
  StringBook book("ab\x01" "cdefgh\x02" "ij klm");
  assertLines({"ab\x01" "cdefgh\x02" "ij", "klm"}, f.lines(book));
  // A soft hyphen (C2 AD) takes no room either.
  StringBook soft("abcde\xC2\xAD" "fghij");
  assertLines({"abcde\xC2\xAD" "fghij"}, f.lines(soft));
}

void test_line_break_mark_ends_a_line() {
  Fixture f;
  StringBook book("one\x0Btwo\nthree");
  assertLines({"one", "two", "three"}, f.lines(book));
}

void test_mark_after_space_goes_with_the_next_word() {
  // "aaaa bbbb [b]cccc": the break before "cccc" keeps its bold mark.
  Fixture f;
  StringBook book("aaaa bbbb \x01" "cccc");
  assertLines({"aaaa bbbb", "\x01" "cccc"}, f.lines(book));
}


void test_paragraph_indent() {
  // 100 px lines, 20 px indent: an indented first line holds 8 characters.
  Fixture f;
  f.layout.setParagraphIndent(20);
  StringBook book("first par\nsecond paragraph\n\x05Heading\nafter heading\nnext\n\nafter empty\none\x0Btwo");
  const std::vector<std::string> lines = f.lines(book);
  assertLines({"first par", "second", "paragraph", "\x05Heading", "after", "heading", "next", "", "after", "empty"},
              lines);
  const int expected[] = {0, 20, 0, 0, 0, 0, 20, 0, 0, 0};
  for (int i = 0; i < 10; ++i) TEST_ASSERT_EQUAL_MESSAGE(expected[i], f.page.lines[i].indent, lines[i].c_str());
  // The rest: "one" indented (a new paragraph), "two" after a line break isn't.
  assertLines({"one", "two"}, f.lines(book, f.page.next));
  TEST_ASSERT_EQUAL(20, f.page.lines[0].indent);
  TEST_ASSERT_EQUAL(0, f.page.lines[1].indent);
  // Indent off (.txt): nothing moves.
  f.layout.setParagraphIndent(0);
  f.lines(book);
  TEST_ASSERT_EQUAL(0, f.page.lines[1].indent);
}

void test_line_spacing_and_paragraph_gap() {
  // 20 px font lines, 200 px tall: 10 lines; each line's y is its top.
  Fixture f;
  StringBook many("1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12");
  f.lines(many);
  TEST_ASSERT_EQUAL(10, f.page.lineCount);
  TEST_ASSERT_EQUAL(180, f.page.lines[9].y);
  // 150%: 30 px steps, 6 whole lines (a 7th would end at 210).
  f.layout.setSpacing(150, 0);
  TEST_ASSERT_EQUAL(30, f.layout.lineStep(f.glyphs));
  f.lines(many);
  TEST_ASSERT_EQUAL(6, f.page.lineCount);
  TEST_ASSERT_EQUAL(150, f.page.lines[5].y);
  // A 10 px gap after each paragraph ('\n'), none after a line break (0x0B).
  f.layout.setSpacing(100, 10);
  StringBook paras("a\nb\nc\x0B" "d\ne");
  f.lines(paras);
  const int ys[] = {0, 30, 60, 80, 110};
  for (int i = 0; i < 5; ++i) TEST_ASSERT_EQUAL(ys[i], f.page.lines[i].y);
  // Gaps count toward the page: 12 paragraphs at 30 px each -> 7 fit (7th ends at 200).
  f.lines(many);
  TEST_ASSERT_EQUAL(7, f.page.lineCount);
  TEST_ASSERT_EQUAL(f.page.lines[7 - 1].start, many.text_.find("7"));
}

void test_narrower_text_area_wraps_sooner() {
  Fixture f;
  StringBook book("aaaa bbbb cccc");
  assertLines({"aaaa bbbb", "cccc"}, f.lines(book));
  f.layout.setSize(60, 200);  // margins wider
  assertLines({"aaaa", "bbbb", "cccc"}, f.lines(book));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_line_spacing_and_paragraph_gap);
  RUN_TEST(test_narrower_text_area_wraps_sooner);
  RUN_TEST(test_wraps_at_spaces);
  RUN_TEST(test_word_that_exactly_fills_the_line_then_a_space);
  RUN_TEST(test_spaces_at_a_wrap_are_dropped);
  RUN_TEST(test_long_word_is_split);
  RUN_TEST(test_newlines_and_blank_lines);
  RUN_TEST(test_indentation_after_newline_is_kept);
  RUN_TEST(test_trailing_spaces_before_newline_not_drawn);
  RUN_TEST(test_japanese_breaks_between_any_characters);
  RUN_TEST(test_kinsoku_closing_mark_never_starts_a_line);
  RUN_TEST(test_kinsoku_opening_bracket_never_ends_a_line);
  RUN_TEST(test_mixed_latin_and_japanese);
  RUN_TEST(test_missing_character_measured_as_question_mark);
  RUN_TEST(test_byte_order_mark_skipped_at_start_only);
  RUN_TEST(test_pages_hold_as_many_lines_as_fit_and_chain);
  RUN_TEST(test_span_with_a_base_offset);
  RUN_TEST(test_empty_page_at_end);
  RUN_TEST(test_a_page_never_holds_more_lines_than_fit);
  RUN_TEST(test_break_rules);
  RUN_TEST(test_marks_take_no_room);
  RUN_TEST(test_line_break_mark_ends_a_line);
  RUN_TEST(test_mark_after_space_goes_with_the_next_word);
  RUN_TEST(test_paragraph_indent);
  return UNITY_END();
}
