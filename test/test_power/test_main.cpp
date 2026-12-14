// Tests for IdleTimer and formatDuration.
// Run on the computer with: pio test -e native

#include <unity.h>

#include "IdleTimer.h"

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

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_not_expired_before_timeout);
  RUN_TEST(test_activity_restarts_the_count);
  RUN_TEST(test_survives_millis_wrap);
  RUN_TEST(test_format_duration);
  return UNITY_END();
}
