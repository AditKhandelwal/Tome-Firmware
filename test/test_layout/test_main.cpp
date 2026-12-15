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

class StringBook : public ByteReader {
 public:
  explicit StringBook(std::string text) : text_(std::move(text)) {}
  uint32_t size() const override { return static_cast<uint32_t>(text_.size()); }
  size_t read(uint32_t offset, uint8_t* out, size_t count) override {
    if (offset >= text_.size()) return 0;
    const size_t n = std::min(count, text_.size() - offset);
    std::memcpy(out, text_.data() + offset, n);
    return n;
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
    TEST_ASSERT_TRUE(layout.layout(glyphs, book, start, book.size(), page));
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

void test_limit_stops_at_section_end() {
  Fixture f;
  StringBook book("first parts|second part");
  TEST_ASSERT_TRUE(f.layout.layout(f.glyphs, book, 0, 11, f.page));  // up to the '|'
  TEST_ASSERT_EQUAL(11, f.page.next);
  TEST_ASSERT_EQUAL(2, f.page.lineCount);  // "first" / "parts" (11 characters don't fit in 10)
}

void test_empty_page_at_end() {
  Fixture f;
  StringBook book("abc");
  TEST_ASSERT_TRUE(f.layout.layout(f.glyphs, book, 3, 3, f.page));
  TEST_ASSERT_EQUAL(0, f.page.lineCount);
  TEST_ASSERT_EQUAL(3, f.page.next);
}

void test_window_end_never_splits_a_character_or_line() {
  // A text far longer than one window, on a page tall enough to want it all:
  // the page must stop on a whole line inside the window.
  Fixture f(100, 20 * kMaxLinesPerPage);
  // Lines of 9 kanji + newline = 28 bytes; 64 lines would need 1,792 bytes,
  // so make the window the limit by using a very long single paragraph
  // instead: 20 KB of kanji with no newline.
  StringBook book(repeat(kKanji, 7000));  // 21,000 bytes > 16 KB window
  TEST_ASSERT_TRUE(f.layout.layout(f.glyphs, book, 0, book.size(), f.page));
  TEST_ASSERT_EQUAL(kMaxLinesPerPage, f.page.lineCount);
  TEST_ASSERT_EQUAL(0, f.page.next % 3);  // on a character boundary
  TEST_ASSERT_EQUAL(kMaxLinesPerPage * 10 * 3, f.page.next);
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

int main() {
  UNITY_BEGIN();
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
  RUN_TEST(test_limit_stops_at_section_end);
  RUN_TEST(test_empty_page_at_end);
  RUN_TEST(test_window_end_never_splits_a_character_or_line);
  RUN_TEST(test_break_rules);
  return UNITY_END();
}
