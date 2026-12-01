// Ukrainian text formatting helpers (durations, dates, plurals).
#pragma once
#include <stdint.h>
#include <string>
#include "clock.h"

namespace clawd {

extern const char *const kWeekdayShort[7];  // "Пн".."Нд"
extern const char *const kWeekdayLong[7];   // "понеділок"..
extern const char *const kMonthGen[12];     // "січня"..

// 0 -> one, 1 -> few, 2 -> many (Ukrainian plural rules).
int plural_form(long n);
const char *plural(long n, const char *one, const char *few, const char *many);

std::string hhmm(const DateTime &dt);
std::string hhmm(int hour, int min);
// "3 год 12 хв", "45 хв", "2 дн 4 год", "<1 хв".
std::string duration_short(int64_t seconds);
// "через 3 год 12 хв" or "зараз".
std::string in_duration(int64_t seconds);
// "понеділок, 1 грудня"
std::string date_long(const DateTime &dt);
// "12 345", "1,2 млн", "34 тис."
std::string big_number(uint64_t n);
// Sub-string by UTF-8 code points, appends "…" when truncated.
std::string utf8_ellipsize(const std::string &s, size_t max_cp);
size_t utf8_length(const std::string &s);
// First letter to lower case (ASCII and Cyrillic А-Я, Є, І, Ї, Ґ).
std::string lower_first(const std::string &s);

}  // namespace clawd
