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
#include "BookmarksScreen.h"
#include "ContentsScreen.h"
#include "ReadingScreen.h"
#include "ScreenIds.h"
#include "fonts/NotoSans24.h"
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
  ReadingSettings reading;
  reading.footerChoice = ReadingSettings::kFooterTimePercent;
  f.screen.setReadingSettings(&reading);
  f.screen.onEnter();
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
  const Response r = f.screen.onEvent(InputEvent::tap(a.x + 20, a.y + 30));
  TEST_ASSERT_EQUAL(Response::Kind::Replace, r.kind);  // to the Library, whatever opened the book
  TEST_ASSERT_EQUAL(tome::screens::kLibrary, r.target);
  TEST_ASSERT_FALSE(f.screen.menuOpen());  // not still open when the book comes back
}

namespace {
// Stands in for main.cpp's FreeType reopen: a smaller built-in font for
// sizes under 30 px, the usual one otherwise.
struct FakeFontLoader : tome::TextFontLoader {
  BitmapGlyphSource smallSource{fonts::NotoSans24};
  std::vector<uint64_t> memory = std::vector<uint64_t>(128 * 1024 / 8);
  GlyphCache small{smallSource, reinterpret_cast<uint8_t*>(memory.data()), 128 * 1024};
  GlyphCache* usual = nullptr;
  int loads = 0;
  int layoutChanges = 0;
  tome::TextSettings last;
  void textChanged(const tome::TextSettings& text) override {
    ++layoutChanges;
    last = text;
  }
  GlyphCache* loadTextFont(const tome::TextSettings& text) override {
    ++loads;
    last = text;
    return text.sizePx() < 30 ? &small : usual;
  }
};

void tapArea(Fixture& f, const ReadingMenu::Area& a) { f.screen.onEvent(InputEvent::tap(a.x + a.w / 2, a.y + a.h / 2)); }
}  // namespace

void test_text_panel_changes_size_and_keeps_the_place() {
  Fixture f;
  tome::TextSettings text;
  FakeFontLoader loader;
  loader.usual = &f.glyphs;
  f.screen.setTextSettings(&text, &loader);
  for (int i = 0; i < 3; ++i) f.screen.onEvent(InputEvent::press(Button::Right));
  const uint32_t at = f.screen.position();
  const uint32_t nextBefore = f.screen.page().next;

  f.screen.onEvent(InputEvent::tap(240, 400));  // open the menu
  tapArea(f, ReadingMenu::buttonArea(1));       // Text
  TEST_ASSERT_EQUAL(ReadingMenu::Panel::Font, f.screen.menuPanel());  // Layout opens on its Font tab
  f.screen.draw(f.canvas);
  savePreview(f.canvas, "reading-text.pbm");

  // Smaller: the font is reopened and the page shown is the one (in the new
  // size) that holds the old page's first byte, so its first words stay on screen.
  tapArea(f, ReadingMenu::minusArea(0));
  TEST_ASSERT_EQUAL(1, loader.loads);
  TEST_ASSERT_EQUAL(28, text.sizePx());
  TEST_ASSERT_LESS_OR_EQUAL(at, f.screen.page().start);
  TEST_ASSERT_GREATER_THAN(at, f.screen.page().next);
  TEST_ASSERT_GREATER_THAN(nextBefore - at, f.screen.page().next - f.screen.page().start);  // more per page
  const uint32_t afterSize = f.screen.position();
  TEST_ASSERT_TRUE(f.screen.menuOpen());  // still on the panel, to keep adjusting

  // Weight: down to Light, then the end of the list does nothing.
  tapArea(f, ReadingMenu::minusArea(1));
  TEST_ASSERT_EQUAL_STRING("Light", text.weightName());
  TEST_ASSERT_EQUAL(2, loader.loads);
  TEST_ASSERT_EQUAL(Response::Kind::Nothing,
                    f.screen.onEvent(InputEvent::tap(ReadingMenu::minusArea(1).x + 5, ReadingMenu::minusArea(1).y + 5)).kind);
  TEST_ASSERT_EQUAL(2, loader.loads);

  // Back from Text: the options again; Done does the same.
  TEST_ASSERT_TRUE(f.screen.handleBack());
  TEST_ASSERT_EQUAL(ReadingMenu::Panel::Main, f.screen.menuPanel());
  TEST_ASSERT_TRUE(f.screen.menuOpen());
  tapArea(f, ReadingMenu::buttonArea(1));
  tapArea(f, ReadingMenu::doneArea());
  TEST_ASSERT_EQUAL(ReadingMenu::Panel::Main, f.screen.menuPanel());
  // Reopened menus start on the options.
  tapArea(f, ReadingMenu::buttonArea(1));
  f.screen.onEvent(InputEvent::tap(240, 400));  // the page: closes
  TEST_ASSERT_FALSE(f.screen.menuOpen());
  f.screen.onEvent(InputEvent::tap(240, 400));
  TEST_ASSERT_EQUAL(ReadingMenu::Panel::Main, f.screen.menuPanel());
  TEST_ASSERT_LESS_OR_EQUAL(afterSize, f.screen.position());  // weight changes keep it too
  TEST_ASSERT_GREATER_THAN(at, f.screen.page().next);
}

void test_text_changes_keep_one_anchor_until_a_page_turn() {
  Fixture f;
  tome::TextSettings text;
  FakeFontLoader loader;
  loader.usual = &f.glyphs;
  f.screen.setTextSettings(&text, &loader);
  StringBook book(std::string(kText) + kText);  // pages to spare after the last turn
  f.screen.openBook(&book, "Twice", 0);
  f.screen.onEnter();
  for (int i = 0; i < 3; ++i) f.screen.onEvent(InputEvent::press(Button::Right));
  const uint32_t at = f.screen.position();
  const uint32_t pageEnd = f.screen.page().next;

  f.screen.onEvent(InputEvent::tap(240, 400));
  tapArea(f, ReadingMenu::buttonArea(1));
  tapArea(f, ReadingMenu::minusArea(0));  // 28 px: the small font, a different page edge
  TEST_ASSERT_EQUAL(at, f.screen.position());  // what's saved: the anchor, not the shifted page start
  TEST_ASSERT_LESS_OR_EQUAL(at, f.screen.page().start);
  tapArea(f, ReadingMenu::plusArea(0));   // back to 30 px: exactly the page we started on
  TEST_ASSERT_EQUAL(at, f.screen.page().start);
  TEST_ASSERT_EQUAL(pageEnd, f.screen.page().next);
  for (int i = 0; i < 4; ++i) {  // many changes: still no drift
    tapArea(f, ReadingMenu::minusArea(0));
    tapArea(f, ReadingMenu::plusArea(0));
  }
  TEST_ASSERT_EQUAL(at, f.screen.page().start);

  // A page turn ends it: the place is the page shown again.
  tapArea(f, ReadingMenu::minusArea(0));
  f.screen.onEvent(InputEvent::tap(240, 300));  // close the menu
  f.screen.onEvent(InputEvent::press(Button::Right));
  TEST_ASSERT_EQUAL(f.screen.page().start, f.screen.position());
  TEST_ASSERT_GREATER_THAN(at, f.screen.position());
}

void test_layout_tab_spacing_paragraphs_and_margins() {
  Fixture f;
  tome::TextSettings text;
  FakeFontLoader loader;
  loader.usual = &f.glyphs;
  f.screen.setTextSettings(&text, &loader);
  f.screen.setIndentParagraphs(true);  // as for an EPUB
  f.screen.openBook(&f.book, "Book", 0);
  f.screen.onEnter();
  const uint32_t defaultEnd = f.screen.page().next;
  const int defaultLines = f.screen.page().lineCount;

  f.screen.onEvent(InputEvent::tap(240, 400));
  tapArea(f, ReadingMenu::buttonArea(1));
  tapArea(f, ReadingMenu::tabArea(1));
  TEST_ASSERT_EQUAL(ReadingMenu::Panel::Layout, f.screen.menuPanel());
  f.screen.draw(f.canvas);
  savePreview(f.canvas, "reading-layout.pbm");

  // More spacing: fewer lines, lines further apart; no new font, but saved.
  tapArea(f, ReadingMenu::plusArea(0));
  TEST_ASSERT_EQUAL(115, text.spacingPercent());
  TEST_ASSERT_EQUAL(0, loader.loads);
  TEST_ASSERT_EQUAL(1, loader.layoutChanges);
  TEST_ASSERT_LESS_THAN(defaultLines, f.screen.page().lineCount);
  TEST_ASSERT_EQUAL((f.glyphs.lineHeight() * 115 + 50) / 100, f.screen.page().lines[1].y - f.screen.page().lines[0].y);  // rounded
  tapArea(f, ReadingMenu::minusArea(0));
  TEST_ASSERT_EQUAL(defaultEnd, f.screen.page().next);  // back to 100%: the same page as before

  // Wide margins: shorter lines, so less on the page.
  tapArea(f, ReadingMenu::choiceArea(2, 2, TextSettings::kMarginChoices));
  TEST_ASSERT_EQUAL(40, text.marginPx());
  TEST_ASSERT_LESS_THAN(defaultEnd, f.screen.page().next);
  // Tapping the chosen one again changes nothing.
  TEST_ASSERT_EQUAL(Response::Kind::Nothing,
                    f.screen.onEvent(InputEvent::tap(ReadingMenu::choiceArea(2, 2, 3).x + 10,
                                                     ReadingMenu::choiceArea(2, 2, 3).y + 10)).kind);
  tapArea(f, ReadingMenu::choiceArea(2, 1, TextSettings::kMarginChoices));

  // Paragraphs: a gap instead of the indent.
  tapArea(f, ReadingMenu::choiceArea(1, 1, TextSettings::kParagraphChoices));
  TEST_ASSERT_EQUAL(TextSettings::kGap, text.paragraphChoice);
  for (int i = 0; i < f.screen.page().lineCount; ++i) TEST_ASSERT_EQUAL(0, f.screen.page().lines[i].indent);
  TEST_ASSERT_EQUAL(0, f.screen.position());  // all along: the same place

  // Back-to-back paragraphs (no blank lines, as EPUB text is): Gap moves the
  // second one down without an indent; Both moves it down AND indents it.
  StringBook paras("One.\nTwo.\nThree.");
  f.screen.openBook(&paras, "Paras", 0);
  f.screen.onEnter();
  const int step = f.glyphs.lineHeight();
  TEST_ASSERT_GREATER_THAN(step, f.screen.page().lines[1].y);  // the gap
  TEST_ASSERT_EQUAL(0, f.screen.page().lines[1].indent);
  f.screen.onEvent(InputEvent::tap(240, 400));
  tapArea(f, ReadingMenu::buttonArea(1));
  tapArea(f, ReadingMenu::tabArea(1));
  tapArea(f, ReadingMenu::choiceArea(1, 2, TextSettings::kParagraphChoices));
  TEST_ASSERT_EQUAL(TextSettings::kBoth, text.paragraphChoice);
  TEST_ASSERT_GREATER_THAN(step, f.screen.page().lines[1].y);
  TEST_ASSERT_GREATER_THAN(0, f.screen.page().lines[1].indent);
  tapArea(f, ReadingMenu::choiceArea(1, 0, TextSettings::kParagraphChoices));  // Indent: no gap
  TEST_ASSERT_EQUAL(step, f.screen.page().lines[1].y);
  TEST_ASSERT_GREATER_THAN(0, f.screen.page().lines[1].indent);
}

void test_paragraphs_are_greyed_out_for_txt() {
  Fixture f;  // a .txt: no paragraph indent
  tome::TextSettings text;
  FakeFontLoader loader;
  loader.usual = &f.glyphs;
  f.screen.setTextSettings(&text, &loader);
  f.screen.onEvent(InputEvent::tap(240, 400));
  tapArea(f, ReadingMenu::buttonArea(1));
  tapArea(f, ReadingMenu::tabArea(1));
  f.screen.draw(f.canvas);
  savePreview(f.canvas, "reading-layout-txt.pbm");
  const ReadingMenu::Area gap = ReadingMenu::choiceArea(1, 1, TextSettings::kParagraphChoices);
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, f.screen.onEvent(InputEvent::tap(gap.x + 10, gap.y + 10)).kind);
  TEST_ASSERT_EQUAL(TextSettings::kIndent, text.paragraphChoice);
  tapArea(f, ReadingMenu::choiceArea(2, 0, TextSettings::kMarginChoices));  // margins still work
  TEST_ASSERT_EQUAL(12, text.marginPx());
}

namespace {
// A book with contents: a part heading (no link), chapter 1 at its start and
// at an id 2000 bytes in, chapter 2. Chapter 0 is a title page nothing names.
class ContentsBook : public tome::ChapterSource {
 public:
  std::vector<StringBook> texts;
  int loaded = -1;
  ContentsBook() {
    std::string words;
    for (int i = 0; i < 600; ++i) words += "word ";
    texts = {StringBook("Title page."), StringBook(words), StringBook("Chapter two starts here.")};
  }
  int chapterCount() const override { return 3; }
  ByteReader* loadChapter(int i) override {
    loaded = i;
    return &texts[i];
  }
  uint32_t chapterWeight(int i) const override { return static_cast<uint32_t>(texts[i].size()); }
  int contentsCount() const override { return 4; }
  tome::ContentsEntry contentsEntry(int i) const override {
    const tome::ContentsEntry e[4] = {
        {"Part One", -1, "", 0}, {"Chapter 1", 1, "", 1}, {"Chapter 1, later", 1, "s2", 1}, {"Chapter 2", 2, "", 1}};
    return e[i];
  }
  int32_t anchorOffset(const char* fragment) const override {
    if (fragment[0] == '\0') return 0;
    return loaded == 1 && std::string(fragment) == "s2" ? 2000 : -1;
  }
};
}  // namespace

void test_contents_jump_and_where_you_are() {
  Fixture f;
  ContentsBook book;
  TEST_ASSERT_TRUE(f.screen.openChapters(&book, "Book", 0, 0));
  f.screen.onEnter();
  TEST_ASSERT_TRUE(f.screen.hasContents());
  TEST_ASSERT_EQUAL(-1, f.screen.currentContentsEntry());  // the title page: nothing names it

  // An entry inside a chapter: the page holding its id.
  TEST_ASSERT_TRUE(f.screen.goToContents(2));
  f.screen.onEnter();
  TEST_ASSERT_EQUAL(1, f.screen.chapter());
  TEST_ASSERT_LESS_OR_EQUAL(2000, f.screen.page().start);
  TEST_ASSERT_GREATER_THAN(2000, f.screen.page().next);
  TEST_ASSERT_EQUAL(2, f.screen.currentContentsEntry());
  // Back to the chapter's start: "Chapter 1" (its id-less entry), not the later one.
  TEST_ASSERT_TRUE(f.screen.goToContents(1));
  f.screen.onEnter();
  TEST_ASSERT_EQUAL(0, f.screen.position());
  TEST_ASSERT_EQUAL(1, f.screen.currentContentsEntry());
  // A part heading points nowhere.
  TEST_ASSERT_FALSE(f.screen.goToContents(0));
  TEST_ASSERT_FALSE(f.screen.goToContents(9));
}

void test_contents_screen_from_the_menu() {
  Fixture f;
  ContentsBook book;
  f.screen.setContentsScreen(tome::screens::kContents);
  f.screen.openChapters(&book, "Book", 1, 2100);  // already past the id
  f.screen.onEnter();
  f.screen.onEvent(InputEvent::tap(240, 400));
  const Response open = f.screen.onEvent(InputEvent::tap(ReadingMenu::buttonArea(0).x + 40, ReadingMenu::buttonArea(0).y + 40));
  TEST_ASSERT_EQUAL(Response::Kind::Open, open.kind);
  TEST_ASSERT_EQUAL(tome::screens::kContents, open.target);
  TEST_ASSERT_FALSE(f.screen.menuOpen());

  ContentsScreen contents(f.status, f.screen);
  contents.onEnter();
  TEST_ASSERT_EQUAL(2, contents.current());  // "Chapter 1, later"
  contents.draw(f.canvas);
  savePreview(f.canvas, "contents.pbm");
  // The part heading does nothing; "Chapter 2" jumps and goes back to the page.
  const ListLayout l = ContentsScreen::layout(4);
  TEST_ASSERT_EQUAL(Response::Kind::Nothing, contents.onEvent(InputEvent::tap(200, l.rowTop(0) + 20)).kind);
  TEST_ASSERT_EQUAL(Response::Kind::Back, contents.onEvent(InputEvent::tap(200, l.rowTop(3) + 20)).kind);
  f.screen.onEnter();
  TEST_ASSERT_EQUAL(2, f.screen.chapter());
  TEST_ASSERT_EQUAL(0, f.screen.position());
}

void test_contents_greyed_out_for_txt() {
  Fixture f;  // a .txt
  TEST_ASSERT_FALSE(f.screen.hasContents());
  f.screen.onEvent(InputEvent::tap(240, 400));
  TEST_ASSERT_EQUAL(Response::Kind::Nothing,
                    f.screen.onEvent(InputEvent::tap(ReadingMenu::buttonArea(0).x + 40, ReadingMenu::buttonArea(0).y + 40)).kind);
  TEST_ASSERT_TRUE(f.screen.menuOpen());
  f.screen.draw(f.canvas);
  savePreview(f.canvas, "reading-menu-txt.pbm");
}

namespace {
struct CountingSaver : BookmarkSaver {
  int saves = 0;
  void saveBookmarks() override { ++saves; }
};
Bookmarks gMarks;  // ~14 KB: not on the stack
}  // namespace

void test_corner_tap_marks_and_unmarks_the_page() {
  Fixture f;
  gMarks.clear();
  CountingSaver saver;
  f.screen.setBookmarks(&gMarks, &saver);
  TEST_ASSERT_FALSE(f.screen.pageMarked());
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, f.screen.onEvent(InputEvent::tap(460, 20)).kind);
  TEST_ASSERT_TRUE(f.screen.pageMarked());
  TEST_ASSERT_EQUAL(1, gMarks.count());
  TEST_ASSERT_EQUAL(1, saver.saves);
  TEST_ASSERT_EQUAL(0, gMarks.at(0).position);
  TEST_ASSERT_EQUAL_STRING_LEN("It is a truth universally", gMarks.at(0).snippet, 25);
  TEST_ASSERT_LESS_OR_EQUAL(Bookmark::kTextMax, strlen(gMarks.at(0).snippet));
  TEST_ASSERT_NOT_EQUAL(0u, gMarks.at(0).created);  // the clock is set
  f.screen.draw(f.canvas);
  savePreview(f.canvas, "reading-marked.pbm");
  TEST_ASSERT_TRUE(anyBlack(f.canvas, 400, 0, 456, 24));  // the ribbon
  TEST_ASSERT_FALSE(f.screen.menuOpen());                 // the corner isn't the menu or a page turn
  TEST_ASSERT_EQUAL(0, f.screen.position());

  // The next page isn't marked; back on the first it is. Tap again: unmarked.
  f.screen.onEvent(InputEvent::press(Button::Right));
  TEST_ASSERT_FALSE(f.screen.pageMarked());
  f.screen.onEvent(InputEvent::press(Button::Left));
  TEST_ASSERT_TRUE(f.screen.pageMarked());
  f.screen.onEvent(InputEvent::tap(460, 20));
  TEST_ASSERT_FALSE(f.screen.pageMarked());
  TEST_ASSERT_EQUAL(0, gMarks.count());
  TEST_ASSERT_EQUAL(2, saver.saves);
  f.screen.draw(f.canvas);
  TEST_ASSERT_FALSE(anyBlack(f.canvas, 400, 0, 456, 24));
}

void test_without_bookmarks_the_corner_turns_the_page() {
  Fixture f;
  f.screen.onEvent(InputEvent::tap(460, 20));
  TEST_ASSERT_GREATER_THAN(0, f.screen.position());
}

void test_bookmarks_screen_lists_jumps_and_deletes() {
  Fixture f;
  gMarks.clear();
  CountingSaver saver;
  f.screen.setBookmarks(&gMarks, &saver);
  f.screen.setBookmarksScreen(tome::screens::kBookmarks);
  f.screen.toggleMark();  // page 1
  f.screen.onEvent(InputEvent::press(Button::Right));
  const uint32_t page2 = f.screen.position();
  f.screen.toggleMark();  // page 2
  f.screen.onEvent(InputEvent::press(Button::Right));  // reading page 3
  TEST_ASSERT_EQUAL(2, gMarks.count());

  // Menu > Bookmarks opens the list.
  f.screen.onEvent(InputEvent::tap(240, 400));
  const ReadingMenu::Area b = ReadingMenu::buttonArea(2);
  const Response open = f.screen.onEvent(InputEvent::tap(b.x + 40, b.y + 40));
  TEST_ASSERT_EQUAL(Response::Kind::Open, open.kind);
  TEST_ASSERT_EQUAL(tome::screens::kBookmarks, open.target);

  BookmarksScreen list(f.status, f.screen);
  list.onEnter();
  list.draw(f.canvas);
  savePreview(f.canvas, "bookmarks.pbm");
  // "Add this page" marks page 3 and stays.
  const BookmarksScreen::Area add = BookmarksScreen::buttonArea();
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, list.onEvent(InputEvent::tap(add.x + 20, add.y + 20)).kind);
  TEST_ASSERT_EQUAL(3, gMarks.count());
  TEST_ASSERT_TRUE(f.screen.pageMarked());
  // The X on row 0 deletes page 1's mark.
  const ListLayout l = BookmarksScreen::layout(3);
  TEST_ASSERT_EQUAL(Response::Kind::Redraw, list.onEvent(InputEvent::tap(460, l.rowTop(0) + 40)).kind);
  TEST_ASSERT_EQUAL(2, gMarks.count());
  TEST_ASSERT_EQUAL(page2, gMarks.at(0).position);
  TEST_ASSERT_EQUAL(4, saver.saves);
  // A row jumps there and goes back to the page.
  TEST_ASSERT_EQUAL(Response::Kind::Back, list.onEvent(InputEvent::tap(200, l.rowTop(0) + 40)).kind);
  f.screen.onEnter();
  TEST_ASSERT_EQUAL(page2, f.screen.position());
  TEST_ASSERT_TRUE(f.screen.pageMarked());
}

void test_bookmarks_in_chapters() {
  Fixture f;
  gMarks.clear();
  f.screen.setBookmarks(&gMarks, nullptr);
  ContentsBook book;
  f.screen.openChapters(&book, "Book", 2, 0);
  f.screen.onEnter();
  TEST_ASSERT_TRUE(f.screen.toggleMark());
  TEST_ASSERT_EQUAL(2, gMarks.at(0).chapter);
  TEST_ASSERT_EQUAL_STRING("Chapter two starts here.", gMarks.at(0).snippet);
  f.screen.goToContents(1);
  f.screen.onEnter();
  TEST_ASSERT_FALSE(f.screen.pageMarked());  // same byte, another chapter
  TEST_ASSERT_TRUE(f.screen.goToBookmark(0));
  f.screen.onEnter();
  TEST_ASSERT_EQUAL(2, f.screen.chapter());
  TEST_ASSERT_TRUE(f.screen.pageMarked());
}

namespace {
struct SavingLoader : TextFontLoader {
  int readingSaves = 0;
  GlyphCache* loadTextFont(const TextSettings&) override { return nullptr; }
  void readingChanged() override { ++readingSaves; }
};
void tapIn(Fixture& f, const ReadingMenu::Area& a) { f.screen.onEvent(InputEvent::tap(a.x + a.w / 2, a.y + a.h / 2)); }
}  // namespace

void test_settings_panel_footer_refresh_buttons_corner() {
  Fixture f;
  ReadingSettings reading;  // defaults: no footer
  SavingLoader loader;
  TextSettings text;
  f.screen.setTextSettings(&text, &loader);
  f.screen.setReadingSettings(&reading);
  f.screen.onEnter();
  f.screen.draw(f.canvas);
  TEST_ASSERT_FALSE(anyBlack(f.canvas, 24, 772, 456, 800));  // no footer
  const int linesWithout = f.screen.page().lineCount;

  // Menu > Settings.
  f.screen.onEvent(InputEvent::tap(240, 400));
  tapIn(f, ReadingMenu::buttonArea(3));
  TEST_ASSERT_TRUE(ReadingMenu::Panel::Settings == f.screen.menuPanel());
  f.screen.draw(f.canvas);
  savePreview(f.canvas, "reading-settings.pbm");
  constexpr auto kSet = ReadingMenu::Panel::Settings;

  // Footer: Time + %. The text loses its room at the bottom; same first page.
  tapIn(f, ReadingMenu::choiceArea(0, 2, ReadingSettings::kFooterChoices, kSet));
  TEST_ASSERT_EQUAL(ReadingSettings::kFooterTimePercent, reading.footerChoice);
  TEST_ASSERT_EQUAL(1, loader.readingSaves);
  TEST_ASSERT_LESS_THAN(linesWithout, f.screen.page().lineCount);
  TEST_ASSERT_EQUAL(0, f.screen.page().start);
  // Refresh: - goes to every 10 pages.
  tapIn(f, ReadingMenu::minusArea(1, kSet));
  TEST_ASSERT_EQUAL(10, reading.refreshEvery());
  // Next page: Left. Corner: Next page.
  tapIn(f, ReadingMenu::choiceArea(2, 1, ReadingSettings::kNextButtonChoices, kSet));
  tapIn(f, ReadingMenu::choiceArea(3, 1, ReadingSettings::kCornerChoices, kSet));
  TEST_ASSERT_TRUE(reading.nextIsLeft());
  TEST_ASSERT_FALSE(reading.cornerMarks());
  TEST_ASSERT_EQUAL(4, loader.readingSaves);
  // The same choice again changes nothing (and saves nothing).
  tapIn(f, ReadingMenu::choiceArea(3, 1, ReadingSettings::kCornerChoices, kSet));
  TEST_ASSERT_EQUAL(4, loader.readingSaves);
  // Done, then close.
  tapIn(f, ReadingMenu::doneArea(kSet));
  TEST_ASSERT_TRUE(ReadingMenu::Panel::Main == f.screen.menuPanel());
  f.screen.onEvent(InputEvent::tap(240, 400));
  TEST_ASSERT_FALSE(f.screen.menuOpen());
  f.screen.draw(f.canvas);
  TEST_ASSERT_TRUE(anyBlack(f.canvas, 24, 772, 160, 800));  // the time is back

  // Left turns forward now, Right back.
  f.screen.onEvent(InputEvent::press(Button::Left));
  const uint32_t second = f.screen.position();
  TEST_ASSERT_GREATER_THAN(0, second);
  f.screen.onEvent(InputEvent::press(Button::Right));
  TEST_ASSERT_EQUAL(0, f.screen.position());
  // The corner turns the page (no bookmark) even with a list set.
  gMarks.clear();
  f.screen.setBookmarks(&gMarks, nullptr);
  f.screen.onEvent(InputEvent::tap(460, 20));
  TEST_ASSERT_EQUAL(second, f.screen.position());
  TEST_ASSERT_EQUAL(0, gMarks.count());
  // Every 10 turns now asks for a full refresh (a long book: the sample 10 times).
  std::string longText;
  for (int i = 0; i < 10; ++i) longText += kText;
  StringBook book(longText);
  f.screen.openBook(&book, "Long", 0);
  f.screen.onEnter();
  for (int i = 1; i < 10; ++i) {
    TEST_ASSERT_EQUAL(Response::Kind::Redraw, f.screen.onEvent(InputEvent::press(Button::Left)).kind);
  }
  TEST_ASSERT_EQUAL(Response::Kind::Clean, f.screen.onEvent(InputEvent::press(Button::Left)).kind);
}

void test_reading_settings_sanitize() {
  ReadingSettings r;
  r.footerChoice = 9;
  r.refreshChoice = 9;
  r.nextButtonChoice = 9;
  r.cornerChoice = 9;
  TEST_ASSERT_TRUE(sanitize(r));
  TEST_ASSERT_TRUE(r == ReadingSettings{});
  TEST_ASSERT_FALSE(sanitize(r));
  r.refreshChoice = 4;
  TEST_ASSERT_EQUAL(0, r.refreshEvery());
  TEST_ASSERT_EQUAL_STRING("Chapters", ReadingSettings::refreshName(4));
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
  for (int i = 1; i < 20; ++i)  // the default: every 20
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
  RUN_TEST(test_text_panel_changes_size_and_keeps_the_place);
  RUN_TEST(test_text_changes_keep_one_anchor_until_a_page_turn);
  RUN_TEST(test_layout_tab_spacing_paragraphs_and_margins);
  RUN_TEST(test_paragraphs_are_greyed_out_for_txt);
  RUN_TEST(test_contents_jump_and_where_you_are);
  RUN_TEST(test_contents_screen_from_the_menu);
  RUN_TEST(test_contents_greyed_out_for_txt);
  RUN_TEST(test_corner_tap_marks_and_unmarks_the_page);
  RUN_TEST(test_settings_panel_footer_refresh_buttons_corner);
  RUN_TEST(test_reading_settings_sanitize);
  RUN_TEST(test_without_bookmarks_the_corner_turns_the_page);
  RUN_TEST(test_bookmarks_screen_lists_jumps_and_deletes);
  RUN_TEST(test_bookmarks_in_chapters);
  RUN_TEST(test_every_20th_turn_asks_for_a_full_refresh);
  RUN_TEST(test_opening_at_a_saved_position);
  RUN_TEST(test_not_a_menu_and_ignores_clock_ticks);
  RUN_TEST(test_without_a_font_says_so);
  RUN_TEST(test_zones);
  RUN_TEST(test_pages_run_on_across_chapters);
  RUN_TEST(test_book_percent_counts_whole_book);
  return UNITY_END();
}
