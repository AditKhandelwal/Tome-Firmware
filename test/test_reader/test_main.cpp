// Tests for the reading screen, drawn with a built-in font (NotoSerif32)
// through BitmapGlyphSource. Set TOME_PREVIEW_DIR to also save the pages as
// reading-1.pbm, reading-2.pbm (plain black-and-white images).

#include <unity.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "BitmapGlyphSource.h"
#include "ReadingScreen.h"
#include "fonts/NotoSerif32.h"

using namespace tome;

namespace {

// Jane Austen, "Pride and Prejudice" (1813, public domain), opening.
const char kText[] =
    "It is a truth universally acknowledged, that a single man in possession of a good fortune, must be in want "
    "of a wife.\n\n"
    "However little known the feelings or views of such a man may be on his first entering a neighbourhood, this "
    "truth is so well fixed in the minds of the surrounding families, that he is considered the rightful property "
    "of some one or other of their daughters.\n\n"
    "\"My dear Mr. Bennet,\" said his lady to him one day, \"have you heard that Netherfield Park is let at "
    "last?\"\n\n"
    "Mr. Bennet replied that he had not.\n\n"
    "\"But it is,\" returned she; \"for Mrs. Long has just been here, and she told me all about it.\"\n\n"
    "Mr. Bennet made no answer.\n\n"
    "\"Do you not want to know who has taken it?\" cried his wife impatiently.\n\n"
    "\"You want to tell me, and I have no objection to hearing it.\"\n\n"
    "This was invitation enough.\n\n"
    "\"Why, my dear, you must know, Mrs. Long says that Netherfield is taken by a young man of large fortune from "
    "the north of England; that he came down on Monday in a chaise and four to see the place, and was so much "
    "delighted with it, that he agreed with Mr. Morris immediately; that he is to take possession before "
    "Michaelmas, and some of his servants are to be in the house by the end of next week.\"\n";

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

SystemStatus ninePm() {
  SystemStatus s;
  s.timeValid = true;
  s.now.hour = 21;
  s.now.minute = 30;
  s.batteryPercent = 80;
  return s;
}

struct Fixture {
  SystemStatus status = ninePm();
  BitmapGlyphSource source{fonts::NotoSerif32};
  std::vector<uint64_t> memory = std::vector<uint64_t>(256 * 1024 / 8);
  GlyphCache glyphs{source, reinterpret_cast<uint8_t*>(memory.data()), 256 * 1024};
  StringBook book{kText};
  ReadingScreen screen{status};
  std::vector<uint8_t> sectionMemory = std::vector<uint8_t>(BookPager::kMemoryBytes);
  std::vector<uint8_t> framebuffer = std::vector<uint8_t>(800 * 480 / 8, 0xFF);
  Canvas canvas{framebuffer.data(), 800, 480, Canvas::Rotation::Portrait};

  Fixture() {
    screen.setSectionMemory(sectionMemory.data(), sectionMemory.size());
    screen.setGlyphs(&glyphs);
    screen.openBook(&book, "Pride and Prejudice", 0);
    screen.onEnter();
  }
};

void savePreview(const Canvas& c, const char* name) {
  const char* dir = std::getenv("TOME_PREVIEW_DIR");
  if (dir == nullptr) return;
  char path[512];
  snprintf(path, sizeof(path), "%s/%s", dir, name);
  FILE* f = fopen(path, "w");
  if (f == nullptr) return;
  fprintf(f, "P1\n%d %d\n", c.width(), c.height());
  for (int y = 0; y < c.height(); ++y) {
    for (int x = 0; x < c.width(); ++x) fputc(c.isBlack(x, y) ? '1' : '0', f);
    fputc('\n', f);
  }
  fclose(f);
}

bool anyBlack(const Canvas& c, int x0, int y0, int x1, int y1) {
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x)
      if (c.isBlack(x, y)) return true;
  return false;
}

}  // namespace

void test_first_page_draws_text_and_footer() {
  Fixture f;
  f.screen.draw(f.canvas);
  savePreview(f.canvas, "reading-1.pbm");
  TEST_ASSERT_GREATER_THAN(10, f.screen.page().lineCount);
  TEST_ASSERT_TRUE(anyBlack(f.canvas, 24, 28, 456, 120));  // text at the top
  TEST_ASSERT_TRUE(anyBlack(f.canvas, 24, 760, 160, 800));  // time, bottom left
  TEST_ASSERT_TRUE(anyBlack(f.canvas, 400, 760, 456, 800));  // %, bottom right
  TEST_ASSERT_FALSE(anyBlack(f.canvas, 0, 0, 22, 740));     // left margin stays white
  TEST_ASSERT_FALSE(anyBlack(f.canvas, 458, 0, 480, 740));  // right margin too
}

void test_right_button_tap_and_swipe_turn_forward() {
  Fixture f;
  const uint32_t second = f.screen.page().next;
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, f.screen.onEvent(InputEvent::press(Button::Right)).kind);
  TEST_ASSERT_EQUAL(second, f.screen.position());
  f.screen.draw(f.canvas);
  savePreview(f.canvas, "reading-2.pbm");

  const uint32_t third = f.screen.page().next;
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, f.screen.onEvent(InputEvent::tap(400, 400)).kind);
  TEST_ASSERT_EQUAL(third, f.screen.position());

  const uint32_t fourth = f.screen.page().next;
  if (fourth < f.book.size()) {
    f.screen.onEvent(InputEvent::swipe(SwipeDirection::Left, 300, 400));
    TEST_ASSERT_EQUAL(fourth, f.screen.position());
  }
}

void test_last_page_does_not_turn() {
  Fixture f;
  for (int i = 0; i < 50 && f.screen.page().next < f.book.size(); ++i) f.screen.onEvent(InputEvent::press(Button::Right));
  TEST_ASSERT_EQUAL(f.book.size(), f.screen.page().next);
  const uint32_t last = f.screen.position();
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, f.screen.onEvent(InputEvent::press(Button::Right)).kind);
  TEST_ASSERT_EQUAL(last, f.screen.position());
  f.screen.draw(f.canvas);
  savePreview(f.canvas, "reading-last.pbm");
}

void test_left_button_tap_and_swipe_turn_back() {
  Fixture f;
  // At the very start there's nothing before.
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, f.screen.onEvent(InputEvent::press(Button::Left)).kind);
  for (int i = 0; i < 3; ++i) f.screen.onEvent(InputEvent::press(Button::Right));
  const uint32_t third = f.screen.position();
  f.screen.onEvent(InputEvent::press(Button::Left));
  const uint32_t second = f.screen.position();
  TEST_ASSERT_LESS_THAN(third, second);
  TEST_ASSERT_EQUAL(third, f.screen.page().next);  // exactly the page before
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, f.screen.onEvent(InputEvent::tap(40, 400)).kind);
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, f.screen.onEvent(InputEvent::swipe(SwipeDirection::Right, 100, 400)).kind);
  TEST_ASSERT_EQUAL(0, f.screen.position());
}

void test_middle_tap_opens_the_menu_and_the_page_closes_it() {
  Fixture f;
  f.screen.onEvent(InputEvent::press(Button::Right));
  const uint32_t at = f.screen.position();
  TEST_ASSERT_FALSE(f.screen.isMenu());
  TEST_ASSERT_FALSE(f.screen.redrawsForStatus());
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, f.screen.onEvent(InputEvent::tap(240, 400)).kind);
  TEST_ASSERT_TRUE(f.screen.menuOpen());
  TEST_ASSERT_TRUE(f.screen.isMenu());          // Back gestures now close it
  TEST_ASSERT_TRUE(f.screen.redrawsForStatus());  // its clock stays current

  f.screen.draw(f.canvas);
  savePreview(f.canvas, "reading-menu.pbm");
  // The page still shows between the panels; the panels are drawn.
  TEST_ASSERT_TRUE(anyBlack(f.canvas, 0, ReadingMenu::topPanelBottom(false), 480, ReadingMenu::kBottomPanelTop));
  TEST_ASSERT_TRUE(anyBlack(f.canvas, 0, ReadingMenu::kBottomPanelTop, 480, 800));

  // Taps on a panel do nothing (yet); swipes and page taps don't turn.
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, f.screen.onEvent(InputEvent::tap(240, 790)).kind);
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, f.screen.onEvent(InputEvent::tap(400, 20)).kind);
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, f.screen.onEvent(InputEvent::swipe(SwipeDirection::Left, 300, 400)).kind);
  TEST_ASSERT_TRUE(f.screen.menuOpen());
  // A tap on the page (even its right side) closes it without turning.
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, f.screen.onEvent(InputEvent::tap(440, 400)).kind);
  TEST_ASSERT_FALSE(f.screen.menuOpen());
  TEST_ASSERT_EQUAL(at, f.screen.position());
}

void test_right_button_and_back_close_the_menu_without_turning() {
  Fixture f;
  const uint32_t at = f.screen.position();
  f.screen.onEvent(InputEvent::tap(240, 400));
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, f.screen.onEvent(InputEvent::press(Button::Right)).kind);
  TEST_ASSERT_FALSE(f.screen.menuOpen());
  TEST_ASSERT_EQUAL(at, f.screen.position());

  f.screen.onEvent(InputEvent::tap(240, 400));
  TEST_ASSERT_TRUE(f.screen.handleBack());  // what the Navigator calls for Left / edge swipe
  TEST_ASSERT_FALSE(f.screen.menuOpen());
  TEST_ASSERT_FALSE(f.screen.handleBack());  // closed: Back isn't the screen's any more
  TEST_ASSERT_EQUAL(at, f.screen.position());
}

void test_menu_arrow_leaves_the_book() {
  Fixture f;
  f.screen.onEvent(InputEvent::tap(240, 400));
  const ReadingMenu::Area a = ReadingMenu::backArea();
  TEST_ASSERT_EQUAL(Response::Kind::Back, f.screen.onEvent(InputEvent::tap(a.x + 20, a.y + 30)).kind);
  TEST_ASSERT_FALSE(f.screen.menuOpen());  // not still open when the book comes back
}

void test_middle_tap_without_a_book_goes_back() {
  Fixture f;
  f.screen.openBook(nullptr, "", 0);
  TEST_ASSERT_EQUAL(Response::Kind::Back, f.screen.onEvent(InputEvent::tap(240, 400)).kind);
  TEST_ASSERT_FALSE(f.screen.menuOpen());
}

void test_every_20th_turn_asks_for_a_full_refresh() {
  // A long book: the sample 10 times.
  Fixture f;
  std::string longText;
  for (int i = 0; i < 10; ++i) longText += kText;
  StringBook book(longText);
  f.screen.openBook(&book, "Long", 0);
  f.screen.onEnter();
  for (int i = 1; i < ReadingScreen::kFullRefreshEvery; ++i)
    TEST_ASSERT_EQUAL(Response::Kind::Redraw, f.screen.onEvent(InputEvent::press(Button::Right)).kind);
  TEST_ASSERT_EQUAL(Response::Kind::Clean, f.screen.onEvent(InputEvent::press(Button::Right)).kind);
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, f.screen.onEvent(InputEvent::press(Button::Right)).kind);
}

void test_opening_at_a_saved_position() {
  Fixture f;
  const uint32_t second = f.screen.page().next;
  f.screen.openBook(&f.book, "Pride and Prejudice", second);
  f.screen.onEnter();
  TEST_ASSERT_EQUAL(second, f.screen.position());
}

void test_not_a_menu_and_ignores_clock_ticks() {
  Fixture f;
  TEST_ASSERT_FALSE(f.screen.isMenu());
  TEST_ASSERT_FALSE(f.screen.redrawsForStatus());
}

void test_without_a_font_says_so() {
  SystemStatus status = ninePm();
  ReadingScreen screen(status);
  StringBook book("text");
  screen.openBook(&book, "t", 0);
  screen.onEnter();
  std::vector<uint8_t> fb(800 * 480 / 8, 0xFF);
  Canvas canvas(fb.data(), 800, 480, Canvas::Rotation::Portrait);
  screen.draw(canvas);
  TEST_ASSERT_TRUE(anyBlack(canvas, 24, 90, 456, 130));  // the message
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, screen.onEvent(InputEvent::press(Button::Right)).kind);
}

void test_zones() {
  TEST_ASSERT_EQUAL(ReadingScreen::Zone::Previous, ReadingScreen::zoneAt(0, 480));
  TEST_ASSERT_EQUAL(ReadingScreen::Zone::Previous, ReadingScreen::zoneAt(159, 480));
  TEST_ASSERT_EQUAL(ReadingScreen::Zone::Middle, ReadingScreen::zoneAt(160, 480));
  TEST_ASSERT_EQUAL(ReadingScreen::Zone::Middle, ReadingScreen::zoneAt(319, 480));
  TEST_ASSERT_EQUAL(ReadingScreen::Zone::Next, ReadingScreen::zoneAt(320, 480));
}

void setUp() {}
void tearDown() {}


namespace {
// Three chapters, the middle one empty; counts loads like an EPUB would.
class FakeChapters : public tome::ChapterSource {
 public:
  std::vector<StringBook> texts{StringBook(std::string(3000, 'a') + " end of one."), StringBook(""),
                                StringBook("Chapter three starts here.")};
  int loads = 0;
  int chapterCount() const override { return static_cast<int>(texts.size()); }
  ByteReader* loadChapter(int i) override {
    ++loads;
    return &texts[i];
  }
  uint32_t chapterWeight(int i) const override { return static_cast<uint32_t>(texts[i].size()); }
};

// Chapters with set weights (their HTML sizes); the text isn't needed.
class WeightedChapters : public tome::ChapterSource {
 public:
  std::vector<uint32_t> weights{1000, 3000, 0, 1000};
  int chapterCount() const override { return static_cast<int>(weights.size()); }
  ByteReader* loadChapter(int) override { return nullptr; }
  uint32_t chapterWeight(int i) const override { return weights[i]; }
};
}  // namespace

void test_book_percent_counts_whole_book() {
  WeightedChapters book;  // 5000 in all
  TEST_ASSERT_EQUAL(0, tome::bookPercent(book, 0, 0, 800, false));
  TEST_ASSERT_EQUAL(10, tome::bookPercent(book, 0, 400, 800, false));  // half of chapter 0 = 500
  TEST_ASSERT_EQUAL(20, tome::bookPercent(book, 1, 0, 2000, false));   // chapter 0 done
  TEST_ASSERT_EQUAL(50, tome::bookPercent(book, 1, 1000, 2000, false));
  TEST_ASSERT_EQUAL(80, tome::bookPercent(book, 3, 0, 900, false));    // the empty one adds nothing
  TEST_ASSERT_EQUAL(99, tome::bookPercent(book, 3, 899, 900, false));  // never 100 before the end
  TEST_ASSERT_EQUAL(100, tome::bookPercent(book, 3, 500, 900, true));  // the last page
  TEST_ASSERT_EQUAL(50, tome::bookPercent(book, 1, 1000, 2000, true));  // last page of a middle chapter: no jump to 100
  TEST_ASSERT_EQUAL(0, tome::bookPercent(book, 9, 0, 10, false));      // a bad chapter
}

void test_pages_run_on_across_chapters() {
  Fixture f;
  FakeChapters chapters;
  TEST_ASSERT_TRUE(f.screen.openChapters(&chapters, "Book", 0, 0));
  f.screen.onEnter();
  TEST_ASSERT_EQUAL(0, f.screen.chapter());
  // Turn forward until the chapter changes: the empty chapter 1 is skipped.
  int turns = 0;
  while (f.screen.chapter() == 0 && turns < 200) {
    f.screen.onEvent(InputEvent::press(Button::Right));
    ++turns;
  }
  TEST_ASSERT_EQUAL(2, f.screen.chapter());
  TEST_ASSERT_EQUAL(0, f.screen.position());  // its first page
  // At the very end: nothing happens.
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, f.screen.onEvent(InputEvent::press(Button::Right)).kind);
  TEST_ASSERT_EQUAL(2, f.screen.chapter());
  // Back: chapter 0's LAST page (not its start).
  f.screen.onEvent(InputEvent::press(Button::Left));
  TEST_ASSERT_EQUAL(0, f.screen.chapter());
  TEST_ASSERT_TRUE(f.screen.position() > 2000);
  // At the very start of the book: nothing happens.
  while (f.screen.position() > 0) f.screen.onEvent(InputEvent::press(Button::Left));
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, f.screen.onEvent(InputEvent::press(Button::Left)).kind);
  TEST_ASSERT_EQUAL(0, f.screen.chapter());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_first_page_draws_text_and_footer);
  RUN_TEST(test_right_button_tap_and_swipe_turn_forward);
  RUN_TEST(test_last_page_does_not_turn);
  RUN_TEST(test_left_button_tap_and_swipe_turn_back);
  RUN_TEST(test_middle_tap_opens_the_menu_and_the_page_closes_it);
  RUN_TEST(test_right_button_and_back_close_the_menu_without_turning);
  RUN_TEST(test_menu_arrow_leaves_the_book);
  RUN_TEST(test_middle_tap_without_a_book_goes_back);
  RUN_TEST(test_every_20th_turn_asks_for_a_full_refresh);
  RUN_TEST(test_opening_at_a_saved_position);
  RUN_TEST(test_not_a_menu_and_ignores_clock_ticks);
  RUN_TEST(test_without_a_font_says_so);
  RUN_TEST(test_zones);
  RUN_TEST(test_pages_run_on_across_chapters);
  RUN_TEST(test_book_percent_counts_whole_book);
  return UNITY_END();
}
