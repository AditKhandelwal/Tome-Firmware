// Tests for IdleTimer, formatDuration, Timeline and HoldDetector.
// Run on the computer with: pio test -e native

#include <unity.h>

#include "HoldDetector.h"
#include "IdleTimer.h"
#include "Timeline.h"

using tome::IdleTimer;

void setUp() {}
void tearDown() {}

void test_not_expired_before_timeout() {
  IdleTimer t(60000);
  t.activity(1000);
  TEST_ASSERT_FALSE(t.expired(1000));
  TEST_ASSERT_FALSE(t.expired(60999));
  TEST_ASSERT_TRUE(t.expired(61000));
}

void test_activity_restarts_the_count() {
  IdleTimer t(60000);
  t.activity(0);
  t.activity(50000);
  TEST_ASSERT_FALSE(t.expired(100000));
  TEST_ASSERT_TRUE(t.expired(110000));
  TEST_ASSERT_EQUAL_UINT32(10000, t.idleMs(60000));
}

void test_survives_millis_wrap() {
  // Activity 10 s before the counter wraps to 0; 55 s later it reads 45 000.
  IdleTimer t(60000);
  const uint32_t beforeWrap = 0xFFFFFFFFu - 9999u;
  t.activity(beforeWrap);
  TEST_ASSERT_FALSE(t.expired(45000));
  TEST_ASSERT_EQUAL_UINT32(55000, t.idleMs(45000));
  TEST_ASSERT_TRUE(t.expired(50000));  // exactly 60 s
}

void test_format_duration() {
  char s[24];
  tome::formatDuration(0, s, sizeof(s));
  TEST_ASSERT_EQUAL_STRING("0 s", s);
  tome::formatDuration(45, s, sizeof(s));
  TEST_ASSERT_EQUAL_STRING("45 s", s);
  tome::formatDuration(187, s, sizeof(s));
  TEST_ASSERT_EQUAL_STRING("3 min 07 s", s);
  tome::formatDuration(7500, s, sizeof(s));
  TEST_ASSERT_EQUAL_STRING("2 h 05 min", s);
  tome::formatDuration(30 * 3600, s, sizeof(s));  // overnight and then some
  TEST_ASSERT_EQUAL_STRING("30 h 00 min", s);
}

void test_timeline_steps() {
  tome::Timeline t;
  t.start(1000);
  t.mark("a", 1500);
  t.mark("b", 4000);
  TEST_ASSERT_EQUAL(2, t.count());
  TEST_ASSERT_EQUAL_UINT64(500, t.stepUs(0));
  TEST_ASSERT_EQUAL_UINT64(2500, t.stepUs(1));
  TEST_ASSERT_EQUAL_UINT64(3000, t.endUs(1));
  TEST_ASSERT_EQUAL_UINT64(3000, t.totalUs());
  TEST_ASSERT_EQUAL_STRING("b", t.name(1));
}

void test_timeline_full_and_empty() {
  tome::Timeline t;
  t.start(0);
  TEST_ASSERT_EQUAL_UINT64(0, t.totalUs());
  for (int i = 0; i < tome::Timeline::kMaxSteps; ++i) TEST_ASSERT_TRUE(t.mark("x", i));
  TEST_ASSERT_FALSE(t.mark("too many", 99));
  TEST_ASSERT_EQUAL(tome::Timeline::kMaxSteps, t.count());
}

void test_timeline_format() {
  tome::Timeline t;
  t.start(0);
  t.mark("display.begin", 412345);
  char s[40];
  t.formatStep(0, s, sizeof(s));
  TEST_ASSERT_EQUAL_STRING("display.begin      412.3 ms", s);
}

void test_hold_fires_once_at_the_hold_time() {
  tome::HoldDetector hold(3000);
  TEST_ASSERT_FALSE(hold.update(1000, true));  // pressed at 1.000 s
  TEST_ASSERT_FALSE(hold.update(3999, true));  // 2.999 s held
  TEST_ASSERT_TRUE(hold.update(4000, true));   // 3 s: fires
  TEST_ASSERT_FALSE(hold.update(9000, true));  // still held: no second fire
  TEST_ASSERT_TRUE(hold.down());
}

void test_hold_short_press_never_fires() {
  tome::HoldDetector hold(3000);
  hold.update(0, true);
  TEST_ASSERT_FALSE(hold.update(2500, false));  // let go at 2.5 s
  TEST_ASSERT_FALSE(hold.down());
  TEST_ASSERT_FALSE(hold.update(3500, true));   // a new press starts the count again
  TEST_ASSERT_FALSE(hold.update(6499, true));
  TEST_ASSERT_TRUE(hold.update(6500, true));
}

void test_hold_can_fire_again_after_release() {
  tome::HoldDetector hold(3000);
  hold.update(0, true);
  TEST_ASSERT_TRUE(hold.update(3000, true));
  hold.update(3100, false);
  hold.update(4000, true);
  TEST_ASSERT_TRUE(hold.update(7000, true));
}

void test_hold_survives_millis_wrap() {
  tome::HoldDetector hold(3000);
  hold.update(0xFFFFFFFFu - 999u, true);       // 1 s before the counter wraps
  TEST_ASSERT_FALSE(hold.update(1999, true));  // 2.999 s later
  TEST_ASSERT_TRUE(hold.update(2000, true));   // 3 s later
}

void test_idle_timer_never_and_set_timeout() {
  tome::IdleTimer idle(0);  // "Never"
  idle.activity(0);
  TEST_ASSERT_FALSE(idle.expired(4000000000u));
  idle.setTimeout(1000);
  TEST_ASSERT_FALSE(idle.expired(999));
  TEST_ASSERT_TRUE(idle.expired(1000));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_idle_timer_never_and_set_timeout);
  RUN_TEST(test_timeline_steps);
  RUN_TEST(test_timeline_full_and_empty);
  RUN_TEST(test_timeline_format);
  RUN_TEST(test_not_expired_before_timeout);
  RUN_TEST(test_activity_restarts_the_count);
  RUN_TEST(test_survives_millis_wrap);
  RUN_TEST(test_format_duration);
  RUN_TEST(test_hold_fires_once_at_the_hold_time);
  RUN_TEST(test_hold_short_press_never_fires);
  RUN_TEST(test_hold_can_fire_again_after_release);
  RUN_TEST(test_hold_survives_millis_wrap);
  return UNITY_END();
}
