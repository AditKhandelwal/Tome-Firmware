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
  int idles = 0;
  Response idleReply = Response::nothing();
  Response idle() override {
    ++idles;
    return idleReply;
  }
  bool isMenu() const override { return menu; }
  bool backButton = false;  // draws the "<" beside its title
  bool hasBackButton() const override { return backButton; }
  int backsHandled = 0;  // how many Back gestures it keeps for itself (like Files in a subfolder)
  bool handleBack() override {
    if (backsHandled == 0) return false;
    --backsHandled;
    return true;
  }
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

void test_replace_skips_the_screen_it_leaves() {
  // Home -> 2 (a book from Home's card); 2 replaces itself with 1 (the Library).
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.open(2);
  fakes[2].reply = Response::replace(1);
  nav.handle(kTap);
  TEST_ASSERT_EQUAL_UINT8(1, nav.current());
  TEST_ASSERT_EQUAL_size_t(1, nav.historyDepth());  // just Home
  nav.back();
  TEST_ASSERT_EQUAL_UINT8(0, nav.current());  // Back from it: Home, not the book again

  // Home -> 1 -> 2; replacing 2 with 1 is plain Back (no second 1 in the history).
  nav.open(1);
  nav.open(2);
  nav.handle(kTap);
  TEST_ASSERT_EQUAL_UINT8(1, nav.current());
  TEST_ASSERT_EQUAL_size_t(1, nav.historyDepth());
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

void test_screen_can_keep_back_for_itself() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.open(1);
  nav.takeRefresh();
  fakes[1].backsHandled = 2;  // two folders deep
  nav.handle(InputEvent::press(Button::Left));
  TEST_ASSERT_EQUAL_UINT8(1, nav.current());  // still Files, one folder up
  TEST_ASSERT_EQUAL(Refresh::Fast, nav.takeRefresh());
  nav.handle(InputEvent::swipe(SwipeDirection::Right, 10, 400));
  TEST_ASSERT_EQUAL_UINT8(1, nav.current());
  nav.handle(InputEvent::press(Button::Left));  // at the top: now Back leaves
  TEST_ASSERT_EQUAL_UINT8(0, nav.current());
}

void test_back_button_tap_is_back() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.open(1);
  nav.open(2);
  fakes[2].backButton = true;
  fakes[2].events = 0;
  nav.handle(InputEvent::tap(tome::kBackButtonX + tome::kBackButtonW, tome::kBackButtonY + 10));  // just right of it
  TEST_ASSERT_EQUAL_UINT8(2, nav.current());
  TEST_ASSERT_EQUAL(1, fakes[2].events);  // an ordinary tap for the screen
  nav.handle(InputEvent::tap(30, 80));    // on the arrow
  TEST_ASSERT_EQUAL_UINT8(1, nav.current());
  TEST_ASSERT_EQUAL(1, fakes[2].events);  // the screen never saw it

  // Files in a subfolder keeps it, like the gestures.
  fakes[1].backButton = true;
  fakes[1].backsHandled = 1;
  nav.handle(InputEvent::tap(30, 80));
  TEST_ASSERT_EQUAL_UINT8(1, nav.current());

  // No arrow (Home, the reading page): the tap goes to the screen.
  fakes[1].backButton = false;
  fakes[1].events = 0;
  nav.handle(InputEvent::tap(30, 80));
  TEST_ASSERT_EQUAL_UINT8(1, nav.current());
  TEST_ASSERT_EQUAL(1, fakes[1].events);
}

// --- Overlay (quick settings) ---
// fakes[11] plays the overlay; screens 0..10 are ordinary screens.

const InputEvent kPullDown = InputEvent::swipe(SwipeDirection::Down, 240, 10);

void test_swipe_down_from_top_opens_overlay() {
  Navigator nav(screens, kScreens, 0);
  nav.setOverlay(&fakes[11]);
  nav.start();
  nav.takeRefresh();
  nav.handle(InputEvent::swipe(SwipeDirection::Down, 240, Navigator::kTopEdgeHeight));  // too low
  TEST_ASSERT_FALSE(nav.overlayOpen());
  nav.handle(kPullDown);
  TEST_ASSERT_TRUE(nav.overlayOpen());
  TEST_ASSERT_EQUAL_INT(1, fakes[11].enters);
  TEST_ASSERT_EQUAL(Refresh::Fast, nav.takeRefresh());  // no flash
  TEST_ASSERT_EQUAL_UINT8(0, nav.current());            // the screen underneath stays
  TEST_ASSERT_EQUAL_size_t(0, nav.historyDepth());      // not in the Back history
}

void test_no_overlay_set_means_swipe_down_goes_to_screen() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.handle(kPullDown);
  TEST_ASSERT_FALSE(nav.overlayOpen());
  TEST_ASSERT_EQUAL_INT(1, fakes[0].events);
}

void test_overlay_opens_on_app_screens_too() {
  Navigator nav(screens, kScreens, 0);
  nav.setOverlay(&fakes[11]);
  nav.start();
  nav.open(1);
  fakes[1].menu = false;  // the reading page
  nav.handle(kPullDown);
  TEST_ASSERT_TRUE(nav.overlayOpen());
}

void test_open_overlay_gets_the_events() {
  Navigator nav(screens, kScreens, 0);
  nav.setOverlay(&fakes[11]);
  nav.start();
  nav.handle(kPullDown);
  nav.handle(kTap);
  nav.handle(InputEvent::press(Button::Right));
  TEST_ASSERT_EQUAL_INT(2, fakes[11].events);
  TEST_ASSERT_EQUAL_INT(0, fakes[0].events);
}

void test_overlay_close_response_closes_it() {
  Navigator nav(screens, kScreens, 0);
  nav.setOverlay(&fakes[11]);
  nav.start();
  nav.handle(kPullDown);
  nav.takeRefresh();
  fakes[11].reply = Response::close();
  nav.handle(kTap);
  TEST_ASSERT_FALSE(nav.overlayOpen());
  TEST_ASSERT_EQUAL_INT(1, fakes[11].exits);
  TEST_ASSERT_EQUAL(Refresh::Fast, nav.takeRefresh());
}

void test_back_closes_overlay_only() {
  Navigator nav(screens, kScreens, 0);
  nav.setOverlay(&fakes[11]);
  nav.start();
  nav.open(1);
  nav.handle(kPullDown);
  nav.handle(InputEvent::press(Button::Left));
  TEST_ASSERT_FALSE(nav.overlayOpen());
  TEST_ASSERT_EQUAL_UINT8(1, nav.current());  // still on the same screen
  nav.handle(kPullDown);
  nav.handle(InputEvent::swipe(SwipeDirection::Right, 10, 400));
  TEST_ASSERT_FALSE(nav.overlayOpen());
  TEST_ASSERT_EQUAL_UINT8(1, nav.current());
}

void test_home_key_closes_overlay_and_goes_home() {
  Navigator nav(screens, kScreens, 0);
  nav.setOverlay(&fakes[11]);
  nav.start();
  nav.open(1);
  nav.handle(kPullDown);
  nav.handle(InputEvent::press(Button::Home));
  TEST_ASSERT_FALSE(nav.overlayOpen());
  TEST_ASSERT_EQUAL_UINT8(0, nav.current());
}

void test_overlay_open_response_closes_then_opens() {
  Navigator nav(screens, kScreens, 0);
  nav.setOverlay(&fakes[11]);
  nav.start();
  nav.handle(kPullDown);
  fakes[11].reply = Response::open(4);  // its Settings button
  nav.handle(kTap);
  TEST_ASSERT_FALSE(nav.overlayOpen());
  TEST_ASSERT_EQUAL_UINT8(4, nav.current());
  TEST_ASSERT_EQUAL(Refresh::Full, nav.takeRefresh());  // a new screen
}

void test_overlay_sleep_and_clean() {
  Navigator nav(screens, kScreens, 0);
  nav.setOverlay(&fakes[11]);
  nav.start();
  nav.handle(kPullDown);
  nav.takeRefresh();
  fakes[11].reply = Response::clean();
  nav.handle(kTap);
  TEST_ASSERT_EQUAL(Refresh::Full, nav.takeRefresh());
  TEST_ASSERT_TRUE(nav.overlayOpen());  // Clean keeps the panel open
  TEST_ASSERT_FALSE(nav.takeSleepRequest());
  fakes[11].reply = Response::sleep();
  nav.handle(kTap);
  TEST_ASSERT_TRUE(nav.takeSleepRequest());
  TEST_ASSERT_FALSE(nav.takeSleepRequest());  // taking it clears it
  TEST_ASSERT_FALSE(nav.overlayOpen());
}

void test_draw_paints_screen_then_overlay() {
  Navigator nav(screens, kScreens, 0);
  nav.setOverlay(&fakes[11]);
  nav.start();
  uint8_t buffer[8] = {};
  Canvas canvas(buffer, 8, 8, Canvas::Rotation::Landscape);
  nav.draw(canvas);
  TEST_ASSERT_EQUAL_INT(0, fakes[11].draws);
  nav.handle(kPullDown);
  nav.draw(canvas);
  TEST_ASSERT_EQUAL_INT(2, fakes[0].draws);
  TEST_ASSERT_EQUAL_INT(1, fakes[11].draws);
}

void test_redraw_current_is_fast_unless_a_full_is_pending() {
  Navigator nav(screens, kScreens, 0);
  nav.start();
  nav.redrawCurrent();  // the minute ticked while the start's full refresh is pending
  TEST_ASSERT_EQUAL(Refresh::Full, nav.takeRefresh());
  nav.redrawCurrent();
  TEST_ASSERT_EQUAL(Refresh::Fast, nav.takeRefresh());
}

// Background work (the Library making a cover) runs on the current screen,
// and its redraw goes through like any other; never under quick settings.
void test_idle_runs_on_the_current_screen_only() {
  Navigator nav(screens, kScreens, 0);
  nav.setOverlay(&fakes[11]);
  nav.start();
  nav.takeRefresh();
  fakes[0].idleReply = Response::redraw();
  nav.idle();
  TEST_ASSERT_EQUAL(1, fakes[0].idles);
  TEST_ASSERT_EQUAL(Refresh::Fast, nav.takeRefresh());
  nav.handle(kPullDown);  // quick settings open
  TEST_ASSERT_TRUE(nav.overlayOpen());
  nav.takeRefresh();
  nav.idle();
  TEST_ASSERT_EQUAL(1, fakes[0].idles);
  TEST_ASSERT_EQUAL(0, fakes[11].idles);
  TEST_ASSERT_EQUAL(Refresh::None, nav.takeRefresh());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_start_shows_home_with_full_refresh);
  RUN_TEST(test_open_switches_and_remembers);
  RUN_TEST(test_back_returns_to_previous_screen);
  RUN_TEST(test_replace_skips_the_screen_it_leaves);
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
  RUN_TEST(test_screen_can_keep_back_for_itself);
  RUN_TEST(test_back_button_tap_is_back);
  RUN_TEST(test_swipe_down_from_top_opens_overlay);
  RUN_TEST(test_no_overlay_set_means_swipe_down_goes_to_screen);
  RUN_TEST(test_overlay_opens_on_app_screens_too);
  RUN_TEST(test_open_overlay_gets_the_events);
  RUN_TEST(test_overlay_close_response_closes_it);
  RUN_TEST(test_back_closes_overlay_only);
  RUN_TEST(test_home_key_closes_overlay_and_goes_home);
  RUN_TEST(test_overlay_open_response_closes_then_opens);
  RUN_TEST(test_overlay_sleep_and_clean);
  RUN_TEST(test_draw_paints_screen_then_overlay);
  RUN_TEST(test_idle_runs_on_the_current_screen_only);
  return UNITY_END();
}
