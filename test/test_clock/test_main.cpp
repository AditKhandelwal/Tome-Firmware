// Tests for CalendarTime: leap years, epoch seconds, weekdays, the SET command.
// Run on the computer with: pio test -e native

#include <unity.h>

#include "CalendarTime.h"

using tome::CivilTime;

namespace {
CivilTime at(int y, int mo, int d, int h = 0, int mi = 0, int s = 0) {
  CivilTime t;
  t.year = y;
  t.month = mo;
  t.day = d;
  t.hour = h;
  t.minute = mi;
  t.second = s;
  return t;
}
}  // namespace

void setUp() {}
void tearDown() {}

void test_leap_years() {
  TEST_ASSERT_TRUE(tome::isLeapYear(2024));
  TEST_ASSERT_FALSE(tome::isLeapYear(2026));
  TEST_ASSERT_FALSE(tome::isLeapYear(2100));  // divisible by 100
  TEST_ASSERT_TRUE(tome::isLeapYear(2000));   // ...but also by 400
  TEST_ASSERT_EQUAL(29, tome::daysInMonth(2028, 2));
  TEST_ASSERT_EQUAL(28, tome::daysInMonth(2026, 2));
  TEST_ASSERT_EQUAL(0, tome::daysInMonth(2026, 13));
}

void test_valid() {
  TEST_ASSERT_TRUE(tome::isValid(at(2026, 12, 13, 21, 30, 5)));
  TEST_ASSERT_FALSE(tome::isValid(at(2026, 2, 29)));  // not a leap year
  TEST_ASSERT_TRUE(tome::isValid(at(2028, 2, 29)));
  TEST_ASSERT_FALSE(tome::isValid(at(2026, 4, 31)));
  TEST_ASSERT_FALSE(tome::isValid(at(2026, 1, 1, 24)));
  TEST_ASSERT_FALSE(tome::isValid(at(1999, 12, 31)));  // the chip holds 2000-2099
}

void test_epoch_known_values() {
  TEST_ASSERT_EQUAL_INT64(0, tome::toEpochSeconds(at(1970, 1, 1)));
  TEST_ASSERT_EQUAL_INT64(946684800, tome::toEpochSeconds(at(2000, 1, 1)));
  // 2026-12-13 21:30:05, checked with Python's calendar.timegm.
  TEST_ASSERT_EQUAL_INT64(1797197405, tome::toEpochSeconds(at(2026, 12, 13, 21, 30, 5)));
}

void test_epoch_round_trip_across_month_and_leap_day() {
  const CivilTime cases[] = {at(2028, 2, 28, 23, 59, 59), at(2028, 2, 29), at(2028, 3, 1),
                             at(2026, 12, 31, 23, 59, 59), at(2099, 12, 31, 12)};
  for (const CivilTime& c : cases) {
    const CivilTime back = tome::fromEpochSeconds(tome::toEpochSeconds(c));
    TEST_ASSERT_EQUAL(c.year, back.year);
    TEST_ASSERT_EQUAL(c.month, back.month);
    TEST_ASSERT_EQUAL(c.day, back.day);
    TEST_ASSERT_EQUAL(c.hour, back.hour);
    TEST_ASSERT_EQUAL(c.minute, back.minute);
    TEST_ASSERT_EQUAL(c.second, back.second);
  }
}

void test_elapsed_over_midnight_new_year() {
  // One second before and after midnight on New Year's Eve.
  TEST_ASSERT_EQUAL_INT64(2, tome::toEpochSeconds(at(2027, 1, 1, 0, 0, 1)) -
                                 tome::toEpochSeconds(at(2026, 12, 31, 23, 59, 59)));
}

void test_weekday() {
  TEST_ASSERT_EQUAL(4, tome::weekdayOf(at(1970, 1, 1)));    // Thursday
  TEST_ASSERT_EQUAL(0, tome::weekdayOf(at(2026, 12, 13)));  // Sunday
  TEST_ASSERT_EQUAL(2, tome::weekdayOf(at(2028, 2, 29)));   // Tuesday
}

void test_parse_set_command() {
  CivilTime t;
  TEST_ASSERT_TRUE(tome::parseSetCommand("SET 2026-12-13 21:30:05\r\n", t));
  TEST_ASSERT_EQUAL(2026, t.year);
  TEST_ASSERT_EQUAL(13, t.day);
  TEST_ASSERT_EQUAL(5, t.second);
}

void test_parse_set_command_rejects_bad_input() {
  CivilTime t;
  TEST_ASSERT_FALSE(tome::parseSetCommand("SET 2026-02-30 10:00:00", t));  // no Feb 30
  TEST_ASSERT_FALSE(tome::parseSetCommand("SET 2026-12-13 21:30", t));     // no seconds
  TEST_ASSERT_FALSE(tome::parseSetCommand("SET 2026-12-13 21:30:05 x", t));
  TEST_ASSERT_FALSE(tome::parseSetCommand("GET", t));
}

void test_format_iso() {
  char s[24];
  tome::formatIso(at(2026, 1, 2, 3, 4, 5), s, sizeof(s));
  TEST_ASSERT_EQUAL_STRING("2026-01-02 03:04:05", s);
}

void test_format_time_12_hour() {
  char text[16];
  tome::formatTime12(at(2026, 12, 14, 0, 5), text, sizeof(text));  // just after midnight
  TEST_ASSERT_EQUAL_STRING("12:05", text);
  TEST_ASSERT_EQUAL_STRING("AM", tome::amPm(at(2026, 12, 14, 0, 5)));
  tome::formatTime12(at(2026, 12, 14, 9, 5), text, sizeof(text));   // no leading zero on the hour
  TEST_ASSERT_EQUAL_STRING("9:05", text);
  TEST_ASSERT_EQUAL_STRING("AM", tome::amPm(at(2026, 12, 14, 11, 59)));
  tome::formatTime12(at(2026, 12, 14, 12, 0), text, sizeof(text));  // noon
  TEST_ASSERT_EQUAL_STRING("12:00", text);
  TEST_ASSERT_EQUAL_STRING("PM", tome::amPm(at(2026, 12, 14, 12, 0)));
  tome::formatTime12(at(2026, 12, 14, 21, 30), text, sizeof(text));
  TEST_ASSERT_EQUAL_STRING("9:30", text);
  TEST_ASSERT_EQUAL_STRING("PM", tome::amPm(at(2026, 12, 14, 23, 59)));
}

void test_format_long_date() {
  char text[40];
  tome::formatLongDate(at(2026, 12, 14), text, sizeof(text));  // checked: a Monday
  TEST_ASSERT_EQUAL_STRING("Monday December 14", text);
  tome::formatLongDate(at(2024, 2, 29), text, sizeof(text));   // leap day, a Thursday
  TEST_ASSERT_EQUAL_STRING("Thursday February 29", text);
  TEST_ASSERT_EQUAL_STRING("?", tome::monthName(13));
  TEST_ASSERT_EQUAL_STRING("?", tome::weekdayName(7));
  char tiny[8];
  tome::formatLongDate(at(2026, 9, 30), tiny, sizeof(tiny));  // cut short, still ends in '\0'
  TEST_ASSERT_EQUAL_STRING("Wednesd", tiny);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_leap_years);
  RUN_TEST(test_valid);
  RUN_TEST(test_epoch_known_values);
  RUN_TEST(test_epoch_round_trip_across_month_and_leap_day);
  RUN_TEST(test_elapsed_over_midnight_new_year);
  RUN_TEST(test_weekday);
  RUN_TEST(test_parse_set_command);
  RUN_TEST(test_parse_set_command_rejects_bad_input);
  RUN_TEST(test_format_iso);
  RUN_TEST(test_format_time_12_hour);
  RUN_TEST(test_format_long_date);
  return UNITY_END();
}
