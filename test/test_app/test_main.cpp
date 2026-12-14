// Tests for the Navigator (screen switching, Back history, refresh choice).
// Run on the computer with: pio test -e native

#include <unity.h>

#include "Navigator.h"

using tome::Button;
using tome::Canvas;
using tome::InputEvent;
using tome::Navigator;
using tome::Refresh;
using tome::Response;
using tome::Screen;
using tome::ScreenId;
using tome::SwipeDirection;

// A fake screen: counts enter/exit/draw calls and answers every event with
// whatever `reply` is set to.
class FakeScreen : public Screen {
 public:
  int enters = 0;
  int exits = 0;
  int events = 0;
  int draws = 0;
  Response reply = Response::nothing();
  bool menu = true;  // false = acts like the reading page or a Kioku review

  void onEnter() override { ++enters; }
  void onExit() override { ++exits; }
  Response onEvent(const InputEvent&) override {
    ++events;
    return reply;
  }
  void draw(Canvas&) override { ++draws; }
  bool isMenu() const override { return menu; }
};

constexpr size_t kScreens = 12;
FakeScreen fakes[kScreens];
Screen* screens[kScreens];

void setUp() {
  for (size_t i = 0; i < kScreens; ++i) {
    fakes[i] = FakeScreen();
    screens[i] = &fakes[i];
  }
}
void tearDown() {}

const InputEvent kTap = InputEvent::tap(100, 100);

void test_start_shows_home_with_full_refresh() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  TEST_ASSERT_EQUAL_UINT8(0, nav.current());
  TEST_ASSERT_EQUAL_INT(1, fakes[0].enters);
  TEST_ASSERT_EQUAL(Refresh::Full, nav.takeRefresh());
  TEST_ASSERT_EQUAL(Refresh::None, nav.takeRefresh());  // taking it clears it
}

void test_open_switches_and_remembers() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.takeRefresh();
  fakes[0].reply = Response::open(3);
  nav.handle(kTap);
  TEST_ASSERT_EQUAL_UINT8(3, nav.current());
  TEST_ASSERT_EQUAL_INT(1, fakes[0].exits);
  TEST_ASSERT_EQUAL_INT(1, fakes[3].enters);
  TEST_ASSERT_EQUAL_size_t(1, nav.historyDepth());
  TEST_ASSERT_EQUAL(Refresh::Full, nav.takeRefresh());
}

void test_back_returns_to_previous_screen() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.open(1);
  nav.open(2);
  nav.takeRefresh();
  fakes[2].reply = Response::back();
  nav.handle(kTap);
  TEST_ASSERT_EQUAL_UINT8(1, nav.current());
  TEST_ASSERT_EQUAL_INT(2, fakes[1].enters);  // entered again, same object
  TEST_ASSERT_EQUAL(Refresh::Full, nav.takeRefresh());
  nav.back();
  TEST_ASSERT_EQUAL_UINT8(0, nav.current());
  TEST_ASSERT_EQUAL_size_t(0, nav.historyDepth());
}

void test_back_on_home_does_nothing() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.takeRefresh();
  nav.back();
  TEST_ASSERT_EQUAL_UINT8(0, nav.current());
  TEST_ASSERT_EQUAL_INT(0, fakes[0].exits);
  TEST_ASSERT_EQUAL(Refresh::None, nav.takeRefresh());
}

void test_home_key_clears_history_and_skips_the_screen() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.open(1);
  nav.open(2);
  nav.open(3);
  nav.handle(InputEvent::press(Button::Home));
  TEST_ASSERT_EQUAL_UINT8(0, nav.current());
  TEST_ASSERT_EQUAL_size_t(0, nav.historyDepth());
  TEST_ASSERT_EQUAL_INT(0, fakes[3].events);  // screen never saw the Home key
  nav.back();
  TEST_ASSERT_EQUAL_UINT8(0, nav.current());  // nothing left to go back to
}

void test_home_key_on_home_does_nothing() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.takeRefresh();
  nav.handle(InputEvent::press(Button::Home));
  TEST_ASSERT_EQUAL_INT(1, fakes[0].enters);
  TEST_ASSERT_EQUAL(Refresh::None, nav.takeRefresh());
}

void test_full_history_drops_the_oldest() {
  // Home, then open screens 1..10: that's 10 entries for 8 places, so the
  // two oldest (0 and 1) are dropped and Back can reach screen 2 at most.
  Navigator nav(screens, kScreens, 0);
  nav.start();
  for (ScreenId id = 1; id <= 10; ++id) nav.open(id);
  TEST_ASSERT_EQUAL_size_t(Navigator::kMaxHistory, nav.historyDepth());
  for (size_t i = 0; i < Navigator::kMaxHistory; ++i) nav.back();
  TEST_ASSERT_EQUAL_UINT8(2, nav.current());
  nav.back();  // history empty but not Home: Back lands on Home
  TEST_ASSERT_EQUAL_UINT8(0, nav.current());
}

void test_redraw_asks_for_fast_refresh() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.takeRefresh();
  fakes[0].reply = Response::redraw();
  nav.handle(kTap);
  TEST_ASSERT_EQUAL(Refresh::Fast, nav.takeRefresh());
  fakes[0].reply = Response::nothing();
  nav.handle(kTap);
  TEST_ASSERT_EQUAL(Refresh::None, nav.takeRefresh());
}

void test_screen_change_wins_over_redraw() {
  // A redraw, then a screen change before the panel catches up: Full.
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.takeRefresh();
  fakes[0].reply = Response::redraw();
  nav.handle(kTap);
  nav.open(4);
  TEST_ASSERT_EQUAL(Refresh::Full, nav.takeRefresh());
}

void test_open_unknown_or_current_screen_is_ignored() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.takeRefresh();
  nav.open(kScreens);  // past the end of the list
  nav.open(0);         // already shown
  TEST_ASSERT_EQUAL_UINT8(0, nav.current());
  TEST_ASSERT_EQUAL_size_t(0, nav.historyDepth());
  TEST_ASSERT_EQUAL_INT(0, fakes[0].exits);
  TEST_ASSERT_EQUAL(Refresh::None, nav.takeRefresh());
}

void test_draw_goes_to_current_screen() {
  uint8_t buffer[8 * 8 / 8];
  Canvas canvas(buffer, 8, 8, Canvas::Rotation::Landscape);
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.open(5);
  nav.draw(canvas);
  TEST_ASSERT_EQUAL_INT(1, fakes[5].draws);
  TEST_ASSERT_EQUAL_INT(0, fakes[0].draws);
}

void test_left_button_is_back_in_menus() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.open(1);
  nav.handle(InputEvent::press(Button::Left));
  TEST_ASSERT_EQUAL_UINT8(0, nav.current());
  TEST_ASSERT_EQUAL_INT(0, fakes[1].events);  // the menu never saw it
}

void test_app_screen_gets_left_and_right() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.open(1);
  fakes[1].menu = false;  // like the reading page: Left = previous page
  nav.handle(InputEvent::press(Button::Left));
  nav.handle(InputEvent::press(Button::Right));
  TEST_ASSERT_EQUAL_UINT8(1, nav.current());
  TEST_ASSERT_EQUAL_INT(2, fakes[1].events);
}

void test_edge_swipe_right_is_back_in_menus() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.open(1);
  nav.handle(InputEvent::swipe(SwipeDirection::Right, Navigator::kBackEdgeWidth - 1, 400));
  TEST_ASSERT_EQUAL_UINT8(0, nav.current());
  TEST_ASSERT_EQUAL_INT(0, fakes[1].events);
}

void test_app_screen_gets_the_edge_swipe() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.open(1);
  fakes[1].menu = false;  // the reader may use it to turn pages
  nav.handle(InputEvent::swipe(SwipeDirection::Right, 10, 400));
  TEST_ASSERT_EQUAL_UINT8(1, nav.current());
  TEST_ASSERT_EQUAL_INT(1, fakes[1].events);
}

void test_home_key_works_on_app_screens() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.open(1);
  fakes[1].menu = false;
  nav.handle(InputEvent::press(Button::Home));
  TEST_ASSERT_EQUAL_UINT8(0, nav.current());
  TEST_ASSERT_EQUAL_INT(0, fakes[1].events);
}

void test_other_swipes_go_to_the_screen() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.open(1);
  // Right swipe starting mid-screen (e.g. scrolling), and a left swipe from the edge.
  nav.handle(InputEvent::swipe(SwipeDirection::Right, Navigator::kBackEdgeWidth, 400));
  nav.handle(InputEvent::swipe(SwipeDirection::Left, 10, 400));
  TEST_ASSERT_EQUAL_UINT8(1, nav.current());
  TEST_ASSERT_EQUAL_INT(2, fakes[1].events);
}

void test_current_is_menu_follows_the_screen() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  TEST_ASSERT_TRUE(nav.currentIsMenu());
  fakes[1].menu = false;
  nav.open(1);
  TEST_ASSERT_FALSE(nav.currentIsMenu());
}

void test_redraw_current_is_fast_unless_a_full_is_pending() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.redrawCurrent();  // the minute ticked while the start's full refresh is pending
  TEST_ASSERT_EQUAL(Refresh::Full, nav.takeRefresh());
  nav.redrawCurrent();
  TEST_ASSERT_EQUAL(Refresh::Fast, nav.takeRefresh());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_start_shows_home_with_full_refresh);
  RUN_TEST(test_open_switches_and_remembers);
  RUN_TEST(test_back_returns_to_previous_screen);
  RUN_TEST(test_back_on_home_does_nothing);
  RUN_TEST(test_home_key_clears_history_and_skips_the_screen);
  RUN_TEST(test_home_key_on_home_does_nothing);
  RUN_TEST(test_full_history_drops_the_oldest);
  RUN_TEST(test_redraw_asks_for_fast_refresh);
  RUN_TEST(test_screen_change_wins_over_redraw);
  RUN_TEST(test_open_unknown_or_current_screen_is_ignored);
  RUN_TEST(test_draw_goes_to_current_screen);
  RUN_TEST(test_left_button_is_back_in_menus);
  RUN_TEST(test_app_screen_gets_left_and_right);
  RUN_TEST(test_edge_swipe_right_is_back_in_menus);
  RUN_TEST(test_app_screen_gets_the_edge_swipe);
  RUN_TEST(test_home_key_works_on_app_screens);
  RUN_TEST(test_other_swipes_go_to_the_screen);
  RUN_TEST(test_current_is_menu_follows_the_screen);
  RUN_TEST(test_redraw_current_is_fast_unless_a_full_is_pending);
  return UNITY_END();
}
