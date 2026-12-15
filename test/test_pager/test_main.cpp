// Tests for Sections (where a long book is cut) and BookPager (moving page
// by page, one section in memory), with a fake font where every character is
// 10 px wide and lines are 20 px apart.

#include <unity.h>

#include <cstring>
#include <string>
#include <vector>

#include "BookPager.h"
#include "GlyphCache.h"
#include "Sections.h"

using namespace tome;

namespace {

class MonoSource : public GlyphSource {
 public:
  int ascender() const override { return 15; }
  int lineHeight() const override { return 20; }
  int maxGlyphWidth() const override { return 10; }
  int maxGlyphHeight() const override { return 20; }
  Result render(uint32_t, GlyphMetrics& m, uint8_t*, size_t) override {
    m = GlyphMetrics{};
    m.advance = 10;
    return Result::Ok;
  }
};

class StringBook : public ByteReader {
 public:
  explicit StringBook(std::string text) : text_(std::move(text)) {}
  uint32_t size() const override { return static_cast<uint32_t>(text_.size()); }
  size_t read(uint32_t offset, uint8_t* out, size_t count) override {
    ++reads;
    if (failFrom >= 0 && offset >= static_cast<uint32_t>(failFrom)) return 0;
    if (offset >= text_.size()) return 0;
    const size_t n = std::min(count, text_.size() - offset);
    std::memcpy(out, text_.data() + offset, n);
    return n;
  }
  std::string text_;
  int reads = 0;
  long failFrom = -1;  // reads at or after this offset fail
};

// "line 00001\n" ... : 11 bytes a line, 10 characters (fits one 100 px line).
std::string numberedLines(int count) {
  std::string out;
  char line[16];
  for (int i = 1; i <= count; ++i) {
    snprintf(line, sizeof(line), "line %05d\n", i);
    out += line;
  }
  return out;
}

const std::string kKanji = "\xE7\x8C\xAB";  // 猫 (3 bytes)

struct Fixture {
  MonoSource source;
  std::vector<uint64_t> cacheMemory = std::vector<uint64_t>(64 * 1024 / 8);
  GlyphCache glyphs{source, reinterpret_cast<uint8_t*>(cacheMemory.data()), 64 * 1024};
  std::vector<uint8_t> sectionMemory = std::vector<uint8_t>(BookPager::kMemoryBytes);
  BookPager pager{100, 20 * 30};  // 30 lines a page
  Fixture() { pager.setMemory(sectionMemory.data(), sectionMemory.size()); }
};

}  // namespace

// ---------------------------------------------------------------- Sections

void test_section_starts_after_the_first_line_break_past_its_mark() {
  StringBook book(numberedLines(10000));  // 110,000 bytes
  const uint32_t s1 = sectionStart(book, 1);
  TEST_ASSERT_GREATER_OR_EQUAL(kSectionBytes, s1);
  TEST_ASSERT_LESS_THAN(kSectionBytes + 11, s1);
  TEST_ASSERT_EQUAL_CHAR('\n', book.text_[s1 - 1]);
  TEST_ASSERT_EQUAL(0, sectionStart(book, 0));
  TEST_ASSERT_EQUAL(4, sectionCount(book));  // marks at 0, 32K, 64K, 96K
  TEST_ASSERT_EQUAL(book.size(), sectionStart(book, 9));  // past the end
}

void test_section_without_line_breaks_starts_on_a_character() {
  std::string text;
  for (int i = 0; i < 20000; ++i) text += kKanji;  // 60,000 bytes, no newline
  StringBook book(text);
  // 32768 = 3 * 10922 + 2: the mark is the last byte of a kanji, so the
  // section starts at the next character.
  TEST_ASSERT_EQUAL(32769, sectionStart(book, 1));
}

void test_section_after_crlf_and_lone_cr() {
  std::string text(kSectionBytes + 5, 'a');
  text[kSectionBytes + 2] = '\r';
  text[kSectionBytes + 3] = '\n';
  StringBook crlf(text);
  TEST_ASSERT_EQUAL(kSectionBytes + 4, sectionStart(crlf, 1));
  text[kSectionBytes + 3] = 'b';
  StringBook cr(text);
  TEST_ASSERT_EQUAL(kSectionBytes + 3, sectionStart(cr, 1));
}

void test_last_mark_past_the_text_end_is_no_section() {
  // Just over 32 KB, and its only line break after the mark is the end.
  std::string text(kSectionBytes + 3, 'a');
  text.back() = '\n';
  StringBook book(text);
  TEST_ASSERT_EQUAL(1, sectionCount(book));
  TEST_ASSERT_EQUAL(0, sectionOf(book, kSectionBytes + 1));
}

void test_section_of_positions_near_a_boundary() {
  StringBook book(numberedLines(10000));
  const uint32_t s1 = sectionStart(book, 1);
  TEST_ASSERT_EQUAL(0, sectionOf(book, s1 - 1));
  TEST_ASSERT_EQUAL(1, sectionOf(book, s1));
  TEST_ASSERT_EQUAL(3, sectionOf(book, book.size() + 100));
  StringBook empty("");
  TEST_ASSERT_EQUAL(0, sectionCount(empty));
}

// ---------------------------------------------------------------- BookPager

void test_walk_forward_then_back_through_every_section() {
  Fixture f;
  StringBook book(numberedLines(10000));
  TEST_ASSERT_TRUE(f.pager.open(f.glyphs, book, 0));

  // Forward to the end: pages chain with no gaps or overlaps, across sections.
  std::vector<uint32_t> starts{f.pager.position()};
  int sectionsSeen = 1;
  while (true) {
    const uint32_t expectedNext = f.pager.page().next;
    const int section = f.pager.section();
    if (!f.pager.next()) break;
    TEST_ASSERT_EQUAL(expectedNext, f.pager.position());
    if (f.pager.section() != section) ++sectionsSeen;
    starts.push_back(f.pager.position());
  }
  TEST_ASSERT_EQUAL(4, sectionsSeen);
  TEST_ASSERT_EQUAL(book.size(), f.pager.page().next);
  TEST_ASSERT_FALSE(f.pager.failed());

  // Back to the start: the same pages in reverse, including back into each
  // earlier section (which must be laid out to find its last page).
  for (int i = static_cast<int>(starts.size()) - 2; i >= 0; --i) {
    TEST_ASSERT_TRUE(f.pager.previous());
    TEST_ASSERT_EQUAL(starts[i], f.pager.position());
  }
  TEST_ASSERT_FALSE(f.pager.previous());  // the start of the book
  TEST_ASSERT_EQUAL(0, f.pager.position());
}

void test_forward_reading_lays_out_pages_only_as_reached() {
  Fixture f;
  StringBook book(numberedLines(10000));
  TEST_ASSERT_TRUE(f.pager.open(f.glyphs, book, 0));
  TEST_ASSERT_LESS_OR_EQUAL(2, f.pager.pagesKnown());
  TEST_ASSERT_FALSE(f.pager.sectionComplete());
}

void test_page_turns_inside_a_section_dont_read_the_book() {
  Fixture f;
  StringBook book(numberedLines(10000));
  TEST_ASSERT_TRUE(f.pager.open(f.glyphs, book, 0));
  const int readsAfterOpen = book.reads;
  for (int i = 0; i < 10; ++i) TEST_ASSERT_TRUE(f.pager.next());
  for (int i = 0; i < 5; ++i) TEST_ASSERT_TRUE(f.pager.previous());
  TEST_ASSERT_EQUAL(readsAfterOpen, book.reads);
  TEST_ASSERT_EQUAL(0, f.pager.section());
}

void test_open_at_a_saved_position_finds_its_page() {
  Fixture f;
  StringBook book(numberedLines(10000));
  // Somewhere in the middle of section 2, not on a page start.
  const uint32_t saved = sectionStart(book, 2) + 1234;
  TEST_ASSERT_TRUE(f.pager.open(f.glyphs, book, saved));
  TEST_ASSERT_EQUAL(2, f.pager.section());
  TEST_ASSERT_LESS_OR_EQUAL(saved, f.pager.position());
  TEST_ASSERT_GREATER_THAN(saved, f.pager.page().next);

  // Opening exactly at a page start shows that page.
  f.pager.next();
  const uint32_t pageStart = f.pager.position();
  TEST_ASSERT_TRUE(f.pager.open(f.glyphs, book, pageStart));
  TEST_ASSERT_EQUAL(pageStart, f.pager.position());
}

void test_open_with_a_different_layout_keeps_the_place() {
  // Same position, different layout (7 lines a page instead of 30, as with
  // a bigger font): the page shown still holds the saved position.
  Fixture f;
  StringBook book(numberedLines(10000));
  TEST_ASSERT_TRUE(f.pager.open(f.glyphs, book, 0));
  for (int i = 0; i < 37; ++i) f.pager.next();
  const uint32_t saved = f.pager.position();
  BookPager bigger(100, 20 * 7);
  bigger.setMemory(f.sectionMemory.data(), f.sectionMemory.size());
  TEST_ASSERT_TRUE(bigger.open(f.glyphs, book, saved));
  TEST_ASSERT_LESS_OR_EQUAL(saved, bigger.position());
  TEST_ASSERT_GREATER_THAN(saved, bigger.page().next);
}

void test_empty_book() {
  Fixture f;
  StringBook book("");
  TEST_ASSERT_TRUE(f.pager.open(f.glyphs, book, 0));
  TEST_ASSERT_EQUAL(0, f.pager.page().lineCount);
  TEST_ASSERT_FALSE(f.pager.next());
  TEST_ASSERT_FALSE(f.pager.previous());
}

void test_read_error_in_the_next_section_is_reported() {
  Fixture f;
  StringBook book(numberedLines(10000));
  TEST_ASSERT_TRUE(f.pager.open(f.glyphs, book, 0));
  book.failFrom = static_cast<long>(sectionStart(book, 1));  // e.g. the card pulled
  bool ok = true;
  for (int i = 0; i < 1000 && ok; ++i) ok = f.pager.next();
  TEST_ASSERT_FALSE(ok);
  TEST_ASSERT_TRUE(f.pager.failed());
}

void setUp() {}
void tearDown() {}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_section_starts_after_the_first_line_break_past_its_mark);
  RUN_TEST(test_section_without_line_breaks_starts_on_a_character);
  RUN_TEST(test_section_after_crlf_and_lone_cr);
  RUN_TEST(test_last_mark_past_the_text_end_is_no_section);
  RUN_TEST(test_section_of_positions_near_a_boundary);
  RUN_TEST(test_walk_forward_then_back_through_every_section);
  RUN_TEST(test_forward_reading_lays_out_pages_only_as_reached);
  RUN_TEST(test_page_turns_inside_a_section_dont_read_the_book);
  RUN_TEST(test_open_at_a_saved_position_finds_its_page);
  RUN_TEST(test_open_with_a_different_layout_keeps_the_place);
  RUN_TEST(test_empty_book);
  RUN_TEST(test_read_error_in_the_next_section_is_reported);
  return UNITY_END();
}
