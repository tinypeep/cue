// New Year snow: whether the home's seasonal snow shows today. The window is
// the local dates 25 December through 7 January, inclusive. Pure date logic
// plus a local-time conversion, so tests never depend on the system clock.
#pragma once
#include <cstdint>
#include <ctime>

namespace new_year_snow {

inline bool day(int month, int day_of_month) {
  return (month == 12 && day_of_month >= 25) || (month == 1 && day_of_month <= 7);
}

inline bool active(int64_t unix_seconds) {
  std::time_t t = (std::time_t)unix_seconds;
  std::tm tm{};
#ifdef _WIN32
  if (localtime_s(&tm, &t) != 0) return false;
#else
  if (!localtime_r(&t, &tm)) return false;
#endif
  return day(tm.tm_mon + 1, tm.tm_mday);
}

}  // namespace new_year_snow
