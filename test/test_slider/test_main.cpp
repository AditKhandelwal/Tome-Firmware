// Tests for Slider: tap position -> value, value -> filled width, button steps.
// Run on the computer with: pio test -e native

#include <unity.h>

#include "Slider.h"

using tome::Slider;

namespace {

// A bar like the one on the frontlight test screen: x 40..439 (400 px wide).
Slider bar() {
  Slider s;
  s.x = 40;
  s.y = 200;
  s.width = 400;
  s.height = 60;
  return s;
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_value_at_ends_and_middle() {
  const Slider s = bar();
  TEST_ASSERT_EQUAL(0, s.valueAt(40));     // left edge
  TEST_ASSERT_EQUAL(100, s.valueAt(439));  // right edge
  TEST_ASSERT_EQUAL(50, s.valueAt(240));   // middle
}

void test_value_at_clamps_outside_the_bar() {
  const Slider s = bar();
  TEST_ASSERT_EQUAL(0, s.valueAt(0));
  TEST_ASSERT_EQUAL(0, s.valueAt(-500));
  TEST_ASSERT_EQUAL(100, s.valueAt(479));
}

void test_fill_width() {
  const Slider s = bar();
  TEST_ASSERT_EQUAL(0, s.fillWidth(0));
  TEST_ASSERT_EQUAL(200, s.fillWidth(50));
  TEST_ASSERT_EQUAL(400, s.fillWidth(100));
  TEST_ASSERT_EQUAL(400, s.fillWidth(150));  // clamped
  TEST_ASSERT_EQUAL(0, s.fillWidth(-5));
}

void test_contains_with_slack() {
  const Slider s = bar();
  TEST_ASSERT_TRUE(s.contains(40, 200));
  TEST_ASSERT_TRUE(s.contains(439, 259));
  TEST_ASSERT_FALSE(s.contains(440, 230));  // just past the right edge
  TEST_ASSERT_FALSE(s.contains(100, 180));  // 20 px above
  TEST_ASSERT_TRUE(s.contains(100, 180, 30));  // ...but inside with 30 px slack
}

void test_step_fine_at_dim_end() {
  TEST_ASSERT_EQUAL(1, tome::stepPercent(0, true));
  TEST_ASSERT_EQUAL(10, tome::stepPercent(9, true));
  TEST_ASSERT_EQUAL(9, tome::stepPercent(10, false));
  TEST_ASSERT_EQUAL(0, tome::stepPercent(1, false));
}

void test_step_coarse_above_ten() {
  TEST_ASSERT_EQUAL(15, tome::stepPercent(10, true));
  TEST_ASSERT_EQUAL(10, tome::stepPercent(15, false));
  TEST_ASSERT_EQUAL(100, tome::stepPercent(98, true));  // clamped
}

void test_step_stays_in_range() {
  TEST_ASSERT_EQUAL(0, tome::stepPercent(0, false));
  TEST_ASSERT_EQUAL(100, tome::stepPercent(100, true));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_value_at_ends_and_middle);
  RUN_TEST(test_value_at_clamps_outside_the_bar);
  RUN_TEST(test_fill_width);
  RUN_TEST(test_contains_with_slack);
  RUN_TEST(test_step_fine_at_dim_end);
  RUN_TEST(test_step_coarse_above_ten);
  RUN_TEST(test_step_stays_in_range);
  return UNITY_END();
}
