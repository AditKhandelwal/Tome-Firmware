#include "CalendarTime.h"

#include <cstdio>

namespace tome {

bool isLeapYear(int year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

int daysInMonth(int year, int month) {
  static const int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month < 1 || month > 12) return 0;
  return (month == 2 && isLeapYear(year)) ? 29 : kDays[month - 1];
}

bool isValid(const CivilTime& t) {
  return t.year >= 2000 && t.year <= 2099 &&  // what the clock chip can hold
         t.month >= 1 && t.month <= 12 && t.day >= 1 && t.day <= daysInMonth(t.year, t.month) &&
         t.hour >= 0 && t.hour <= 23 && t.minute >= 0 && t.minute <= 59 && t.second >= 0 &&
         t.second <= 59;
}

// Days between 1970-01-01 and the given date. This is Howard Hinnant's
// "days_from_civil" algorithm (public domain, from his paper "chrono-Compatible
// Low-Level Date Algorithms"). It treats March as the first month of the year,
// so the leap day falls at the very end and needs no special case.
namespace {
int64_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;                                 // year of era, 0..399
  const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;  // day of year, 0..365
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;          // day of era, 0..146096
  return era * 146097 + doe - 719468;
}

// The reverse ("civil_from_days", same source).
void civilFromDays(int64_t z, int& y, int& m, int& d) {
  z += 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
  m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
  y = static_cast<int>(yoe + era * 400 + (m <= 2));
}
}  // namespace

int64_t toEpochSeconds(const CivilTime& t) {
  return daysFromCivil(t.year, t.month, t.day) * 86400 + t.hour * 3600 + t.minute * 60 + t.second;
}

CivilTime fromEpochSeconds(int64_t seconds) {
  int64_t days = seconds / 86400;
  int64_t rest = seconds % 86400;
  if (rest < 0) {  // before 1970: keep the time of day positive
    rest += 86400;
    --days;
  }
  CivilTime t;
  civilFromDays(days, t.year, t.month, t.day);
  t.hour = static_cast<int>(rest / 3600);
  t.minute = static_cast<int>(rest / 60 % 60);
  t.second = static_cast<int>(rest % 60);
  return t;
}

int weekdayOf(const CivilTime& t) {
  // 1970-01-01 was a Thursday (4).
  const int64_t days = daysFromCivil(t.year, t.month, t.day);
  return static_cast<int>(((days % 7) + 7 + 4) % 7);
}

bool parseSetCommand(const char* line, CivilTime& out) {
  CivilTime t;
  int consumed = 0;
  // %n records how many characters were read, so trailing junk can be rejected.
  if (sscanf(line, "SET %4d-%2d-%2d %2d:%2d:%2d%n", &t.year, &t.month, &t.day, &t.hour, &t.minute,
             &t.second, &consumed) != 6) {
    return false;
  }
  const char* rest = line + consumed;
  while (*rest == '\r' || *rest == '\n' || *rest == ' ') ++rest;
  if (*rest != '\0' || !isValid(t)) return false;
  out = t;
  return true;
}

void formatIso(const CivilTime& t, char* out, size_t outSize) {
  snprintf(out, outSize, "%04d-%02d-%02d %02d:%02d:%02d", t.year, t.month, t.day, t.hour, t.minute,
           t.second);
}

void formatTime12(const CivilTime& t, char* out, size_t outSize) {
  int hour = t.hour % 12;  // 0..11
  if (hour == 0) hour = 12;  // 00:xx and 12:xx both show as 12
  snprintf(out, outSize, "%d:%02d", hour, t.minute);
}

const char* amPm(const CivilTime& t) { return t.hour < 12 ? "AM" : "PM"; }

const char* weekdayName(int weekday) {
  static const char* const kNames[] = {"Sunday", "Monday", "Tuesday", "Wednesday",
                                       "Thursday", "Friday", "Saturday"};
  return weekday >= 0 && weekday < 7 ? kNames[weekday] : "?";
}

const char* monthName(int month) {
  static const char* const kNames[] = {"January", "February", "March",     "April",
                                       "May",     "June",     "July",      "August",
                                       "September", "October", "November", "December"};
  return month >= 1 && month <= 12 ? kNames[month - 1] : "?";
}

void formatLongDate(const CivilTime& t, char* out, size_t outSize) {
  snprintf(out, outSize, "%s %s %d", weekdayName(weekdayOf(t)), monthName(t.month), t.day);
}

}  // namespace tome
