// Tests for InputEvent and TouchMapper.
// Run on the computer with: pio test -e native

#include <unity.h>

#include <cstring>

#include "Canvas.h"
#include "InputEvent.h"
#include "TouchMapper.h"

using tome::Canvas;
using tome::InputEvent;
using tome::SwipeDirection;
using tome::TouchMapper;

namespace {

constexpr int kPhysW = 800;
constexpr int kPhysH = 480;
uint8_t buffer[kPhysW * kPhysH / 8];

// Draw one logical pixel with Canvas and report which physical pixel it set.
void physicalOf(Canvas::Rotation rotation, int x, int y, int& px, int& py) {
  Canvas canvas(buffer, kPhysW, kPhysH, rotation);
  canvas.clear();
  canvas.setPixel(x, y, true);
  for (int i = 0; i < static_cast<int>(sizeof(buffer)); ++i) {
    if (buffer[i] == 0xFF) continue;
    for (int bit = 0; bit < 8; ++bit) {
      if (!(buffer[i] & (0x80 >> bit))) {
        py = i / (kPhysW / 8);
        px = (i % (kPhysW / 8)) * 8 + bit;
        return;
      }
    }
  }
  TEST_FAIL_MESSAGE("Canvas set no pixel");
}

// A touch in the middle of physical pixel (px, py), as FreeInk reports it.
void touchAt(int px, int py, float& nx, float& ny) {
  nx = (px + 0.5f) / kPhysW;
  ny = (py + 0.5f) / kPhysH;
}

void checkRoundTrip(Canvas::Rotation rotation, int x, int y) {
  int px, py;
  physicalOf(rotation, x, y, px, py);
  float nx, ny;
  touchAt(px, py, nx, ny);
  int gotX, gotY;
  TouchMapper(kPhysW, kPhysH, rotation).toLogical(nx, ny, gotX, gotY);
  TEST_ASSERT_EQUAL_MESSAGE(x, gotX, "x after round trip");
  TEST_ASSERT_EQUAL_MESSAGE(y, gotY, "y after round trip");
}

void checkRoundTripEverywhere(Canvas::Rotation rotation, int width, int height) {
  const int xs[] = {0, 1, width / 2, width - 2, width - 1};
  const int ys[] = {0, 1, height / 2, height - 2, height - 1};
  for (int x : xs)
    for (int y : ys) checkRoundTrip(rotation, x, y);
}

}  // namespace

void setUp() {}
void tearDown() {}

// --- TouchMapper: a tap lands where Canvas drew ----------------------------------

void test_round_trip_landscape() { checkRoundTripEverywhere(Canvas::Rotation::Landscape, 800, 480); }
void test_round_trip_portrait() { checkRoundTripEverywhere(Canvas::Rotation::Portrait, 480, 800); }
void test_round_trip_portrait_flipped() {
  checkRoundTripEverywhere(Canvas::Rotation::PortraitFlipped, 480, 800);
}

void test_out_of_range_touches_are_clamped_to_the_screen() {
  TouchMapper mapper(kPhysW, kPhysH, Canvas::Rotation::PortraitFlipped);
  const float values[] = {-0.5f, 0.0f, 1.0f, 1.5f};
  for (float nx : values) {
    for (float ny : values) {
      int x, y;
      mapper.toLogical(nx, ny, x, y);
      TEST_ASSERT_TRUE(x >= 0 && x < 480);
      TEST_ASSERT_TRUE(y >= 0 && y < 800);
    }
  }
}

void test_mirror_x_flips_the_touch_before_mapping() {
  TouchMapper plain(kPhysW, kPhysH, Canvas::Rotation::Landscape);
  TouchMapper mirrored(kPhysW, kPhysH, Canvas::Rotation::Landscape, true, false);
  int x1, y1, x2, y2;
  plain.toLogical(0.1f, 0.3f, x1, y1);
  mirrored.toLogical(0.9f, 0.3f, x2, y2);
  TEST_ASSERT_EQUAL(x1, x2);
  TEST_ASSERT_EQUAL(y1, y2);
}

// --- Swipe direction, as the user sees it ----------------------------------------

// Swipe from logical (x0, y0) to (x1, y1), going through Canvas to get the
// physical positions FreeInk would report.
SwipeDirection swipe(Canvas::Rotation rotation, int x0, int y0, int x1, int y1) {
  int px0, py0, px1, py1;
  physicalOf(rotation, x0, y0, px0, py0);
  physicalOf(rotation, x1, y1, px1, py1);
  float nx0, ny0, nx1, ny1;
  touchAt(px0, py0, nx0, ny0);
  touchAt(px1, py1, nx1, ny1);
  return TouchMapper(kPhysW, kPhysH, rotation).swipeDirection(nx0, ny0, nx1, ny1);
}

void test_swipe_directions_in_portrait_flipped() {
  const auto r = Canvas::Rotation::PortraitFlipped;
  TEST_ASSERT_EQUAL(SwipeDirection::Left, swipe(r, 400, 400, 100, 420));
  TEST_ASSERT_EQUAL(SwipeDirection::Right, swipe(r, 100, 400, 400, 380));
  TEST_ASSERT_EQUAL(SwipeDirection::Up, swipe(r, 240, 700, 260, 100));
  TEST_ASSERT_EQUAL(SwipeDirection::Down, swipe(r, 240, 100, 220, 700));
}

void test_swipe_directions_in_portrait() {
  const auto r = Canvas::Rotation::Portrait;
  TEST_ASSERT_EQUAL(SwipeDirection::Left, swipe(r, 400, 400, 100, 420));
  TEST_ASSERT_EQUAL(SwipeDirection::Up, swipe(r, 240, 700, 260, 100));
}

// --- InputEvent descriptions (what the test screen and log show) -----------------

void test_describe_events() {
  char text[32];
  tome::describe(InputEvent::press(tome::Button::Right), text, sizeof(text));
  TEST_ASSERT_EQUAL_STRING("Press Right", text);
  tome::describe(InputEvent::longPress(tome::Button::Home), text, sizeof(text));
  TEST_ASSERT_EQUAL_STRING("Long press Home", text);
  tome::describe(InputEvent::tap(240, 700), text, sizeof(text));
  TEST_ASSERT_EQUAL_STRING("Tap 240,700", text);
  tome::describe(InputEvent::longTouch(5, 6), text, sizeof(text));
  TEST_ASSERT_EQUAL_STRING("Long touch 5,6", text);
  tome::describe(InputEvent::swipe(SwipeDirection::Up), text, sizeof(text));
  TEST_ASSERT_EQUAL_STRING("Swipe up", text);

  // A swipe also keeps where the finger started.
  const InputEvent s = InputEvent::swipe(SwipeDirection::Right, 15, 420);
  TEST_ASSERT_EQUAL_INT16(15, s.x);
  TEST_ASSERT_EQUAL_INT16(420, s.y);
}

void test_describe_never_writes_past_the_buffer() {
  char text[8];
  std::memset(text, 'X', sizeof(text));
  tome::describe(InputEvent::longPress(tome::Button::Power), text, 6);
  TEST_ASSERT_EQUAL_STRING("Long ", text);  // cut to 5 chars + '\0'
  TEST_ASSERT_EQUAL_CHAR('X', text[6]);     // bytes past size untouched
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_round_trip_landscape);
  RUN_TEST(test_round_trip_portrait);
  RUN_TEST(test_round_trip_portrait_flipped);
  RUN_TEST(test_out_of_range_touches_are_clamped_to_the_screen);
  RUN_TEST(test_mirror_x_flips_the_touch_before_mapping);
  RUN_TEST(test_swipe_directions_in_portrait_flipped);
  RUN_TEST(test_swipe_directions_in_portrait);
  RUN_TEST(test_describe_events);
  RUN_TEST(test_describe_never_writes_past_the_buffer);
  return UNITY_END();
}
