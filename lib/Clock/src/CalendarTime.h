// CalendarTime: plain date-and-time arithmetic for the clock.
//
// The clock chip stores a calendar date and time (year, month, day, hour...).
// To measure how much time passed between two readings, both are turned into
// "seconds since 1970-01-01 00:00:00" and subtracted. That conversion has to
// get month lengths and leap years right, so it lives here, tested on the computer.
//
// Plain C++: builds and tests on the computer.

#pragma once

#include <cstddef>
#include <cstdint>

namespace tome {

struct CivilTime {
  int year = 2000;
  int month = 1;  // 1-12
  int day = 1;    // 1-31
  int hour = 0;   // 0-23
  int minute = 0;
  int second = 0;
};

bool isLeapYear(int year);
int daysInMonth(int year, int month);  // 0 for a month outside 1..12

// True if every field is in range, including the day for that month and year.
bool isValid(const CivilTime& t);

// Seconds since 1970-01-01 00:00:00 (no time zone: the clock holds local time).
int64_t toEpochSeconds(const CivilTime& t);
CivilTime fromEpochSeconds(int64_t seconds);

// 0 = Sunday .. 6 = Saturday.
int weekdayOf(const CivilTime& t);

// Parse "SET 2026-12-13 21:30:05" (what tools/clock.py sends). False if the
// line is not exactly that shape or the date/time is not valid.
bool parseSetCommand(const char* line, CivilTime& out);

// "2026-12-13 21:30:05"
void formatIso(const CivilTime& t, char* out, size_t outSize);

// 12-hour clock, the way Home shows it: time "9:30" (no leading zero on the
// hour, always two digits for minutes) and, separately, "AM" or "PM".
// Midnight is 12:00 AM, noon is 12:00 PM.
void formatTime12(const CivilTime& t, char* out, size_t outSize);
const char* amPm(const CivilTime& t);

// "Monday December 14" (weekday, month name, day; no year).
void formatLongDate(const CivilTime& t, char* out, size_t outSize);

const char* weekdayName(int weekday);  // 0 = Sunday; "?" if out of range
const char* monthName(int month);      // 1 = January; "?" if out of range

}  // namespace tome
