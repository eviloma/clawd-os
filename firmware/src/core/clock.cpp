#include "clock.h"

namespace clawd {

// Howard Hinnant's algorithms.
int64_t days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<int64_t>(doe) - 719468;
}

void civil_from_days(int64_t z, int &y, int &m, int &d) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t yy = static_cast<int64_t>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    y = static_cast<int>(yy + (m <= 2));
}

bool is_leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

int days_in_month(int y, int m) {
    static const int dm[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m == 2 && is_leap(y)) return 29;
    return dm[(m - 1) % 12];
}

DateTime utc_to_dt(int64_t t) {
    DateTime dt;
    int64_t days = t >= 0 ? t / 86400 : -((-t + 86399) / 86400);
    int64_t sod = t - days * 86400;
    civil_from_days(days, dt.year, dt.mon, dt.day);
    dt.hour = static_cast<int>(sod / 3600);
    dt.min = static_cast<int>((sod / 60) % 60);
    dt.sec = static_cast<int>(sod % 60);
    // 1970-01-01 was a Thursday (index 3 with Monday = 0).
    dt.wday = static_cast<int>(((days % 7) + 7 + 3) % 7);
    dt.yday = static_cast<int>(days - days_from_civil(dt.year, 1, 1));
    return dt;
}

int64_t dt_to_utc(const DateTime &dt) {
    return days_from_civil(dt.year, dt.mon, dt.day) * 86400 + dt.hour * 3600 + dt.min * 60 + dt.sec;
}

static int64_t last_sunday_utc(int y, int m, int hour_utc) {
    int last = days_in_month(y, m);
    int64_t days = days_from_civil(y, m, last);
    int wday = static_cast<int>(((days % 7) + 7 + 3) % 7);  // Monday = 0
    days -= (wday + 1) % 7;                                 // back to Sunday (6)
    return days * 86400 + hour_utc * 3600;
}

int offset_min(int64_t utc, const TzRule &tz) {
    if (!tz.eu_dst) return tz.base_min;
    DateTime u = utc_to_dt(utc);
    int64_t start = last_sunday_utc(u.year, 3, 1);
    int64_t end = last_sunday_utc(u.year, 10, 1);
    return (utc >= start && utc < end) ? tz.base_min + 60 : tz.base_min;
}

DateTime to_local(int64_t utc, const TzRule &tz) { return utc_to_dt(utc + offset_min(utc, tz) * 60); }

int64_t from_local(int y, int m, int d, int hh, int mm, const TzRule &tz) {
    int64_t naive = days_from_civil(y, m, d) * 86400 + hh * 3600 + mm * 60;
    // Try the larger (summer) offset first so ambiguous times map to the earlier instant.
    static const int kExtra[] = {60, 0};
    for (int extra : kExtra) {
        int off = tz.base_min + (tz.eu_dst ? extra : 0);
        int64_t guess = naive - off * 60;
        if (offset_min(guess, tz) == off) return guess;
    }
    return naive - tz.base_min * 60;  // non-existent spring-forward hour
}

}  // namespace clawd
