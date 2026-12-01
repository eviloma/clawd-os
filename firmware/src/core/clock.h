// Calendar maths and local time without libc time zones, so the device, the
// simulator and the tests behave identically. Default zone: Europe/Kyiv.
#pragma once
#include <stdint.h>

namespace clawd {

struct DateTime {
    int year = 1970;
    int mon = 1;   // 1..12
    int day = 1;   // 1..31
    int hour = 0;
    int min = 0;
    int sec = 0;
    int wday = 3;  // 0 = Monday .. 6 = Sunday
    int yday = 0;  // 0..365
};

struct TzRule {
    int16_t base_min = 120;  // UTC+2
    bool eu_dst = true;      // +1 h from last Sunday of March 01:00 UTC to last Sunday of October 01:00 UTC
};

int64_t days_from_civil(int y, int m, int d);
void civil_from_days(int64_t z, int &y, int &m, int &d);
int days_in_month(int y, int m);
bool is_leap(int y);

DateTime utc_to_dt(int64_t utc);
int64_t dt_to_utc(const DateTime &dt);  // treats dt as UTC fields

int offset_min(int64_t utc, const TzRule &tz);
DateTime to_local(int64_t utc, const TzRule &tz);
// Local wall-clock fields -> UTC (ambiguous hour resolves to the earlier offset).
int64_t from_local(int y, int m, int d, int hh, int mm, const TzRule &tz);

// Seconds since local midnight.
inline int local_sod(const DateTime &dt) { return dt.hour * 3600 + dt.min * 60 + dt.sec; }

}  // namespace clawd
