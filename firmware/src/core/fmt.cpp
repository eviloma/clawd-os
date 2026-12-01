#include "fmt.h"
#include <stdio.h>

namespace clawd {

const char *const kWeekdayShort[7] = {"Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Нд"};
const char *const kWeekdayLong[7] = {"понеділок", "вівторок", "середа", "четвер", "п'ятниця", "субота", "неділя"};
const char *const kMonthGen[12] = {"січня",  "лютого",  "березня",  "квітня",  "травня",    "червня",
                                   "липня",  "серпня",  "вересня",  "жовтня",  "листопада", "грудня"};

int plural_form(long n) {
    if (n < 0) n = -n;
    long d = n % 10, h = n % 100;
    if (d == 1 && h != 11) return 0;
    if (d >= 2 && d <= 4 && (h < 12 || h > 14)) return 1;
    return 2;
}

const char *plural(long n, const char *one, const char *few, const char *many) {
    switch (plural_form(n)) {
        case 0: return one;
        case 1: return few;
        default: return many;
    }
}

std::string hhmm(int hour, int min) {
    char b[8];
    snprintf(b, sizeof b, "%02d:%02d", hour, min);
    return b;
}

std::string hhmm(const DateTime &dt) { return hhmm(dt.hour, dt.min); }

std::string duration_short(int64_t s) {
    if (s < 0) s = 0;
    char b[32];
    int64_t days = s / 86400, hours = (s % 86400) / 3600, mins = (s % 3600) / 60;
    if (days > 0) {
        if (hours) snprintf(b, sizeof b, "%d дн %d год", (int)days, (int)hours);
        else snprintf(b, sizeof b, "%d дн", (int)days);
    } else if (hours > 0) {
        if (mins) snprintf(b, sizeof b, "%d год %d хв", (int)hours, (int)mins);
        else snprintf(b, sizeof b, "%d год", (int)hours);
    } else if (mins > 0) {
        snprintf(b, sizeof b, "%d хв", (int)mins);
    } else {
        snprintf(b, sizeof b, "<1 хв");
    }
    return b;
}

std::string in_duration(int64_t s) {
    if (s <= 30) return "зараз";
    return "через " + duration_short(s);
}

std::string date_long(const DateTime &dt) {
    char b[64];
    snprintf(b, sizeof b, "%s, %d %s", kWeekdayLong[dt.wday], dt.day, kMonthGen[(dt.mon - 1) % 12]);
    return b;
}

std::string big_number(uint64_t n) {
    char b[32];
    if (n >= 1000000000ULL) {
        unsigned long whole = (unsigned long)(n / 1000000000ULL);
        unsigned long frac = (unsigned long)((n % 1000000000ULL) / 100000000ULL);
        if (whole >= 100 || frac == 0) snprintf(b, sizeof b, "%lu млрд", whole);
        else snprintf(b, sizeof b, "%lu,%lu млрд", whole, frac);
    } else if (n >= 1000000ULL) {
        unsigned long whole = (unsigned long)(n / 1000000ULL);
        unsigned long frac = (unsigned long)((n % 1000000ULL) / 100000ULL);
        if (whole >= 100 || frac == 0) snprintf(b, sizeof b, "%lu млн", whole);
        else snprintf(b, sizeof b, "%lu,%lu млн", whole, frac);
    } else if (n >= 100000ULL) {
        snprintf(b, sizeof b, "%lu тис.", (unsigned long)(n / 1000ULL));
    } else if (n >= 1000ULL) {
        snprintf(b, sizeof b, "%lu %03lu", (unsigned long)(n / 1000ULL), (unsigned long)(n % 1000ULL));
    } else {
        snprintf(b, sizeof b, "%lu", (unsigned long)n);
    }
    return b;
}

std::string lower_first(const std::string &s) {
    std::string o = s;
    if (o.empty()) return o;
    unsigned char a = o[0];
    if (a >= 'A' && a <= 'Z') {
        o[0] = (char)(a + 32);
        return o;
    }
    if (o.size() < 2) return o;
    unsigned char b = o[1];
    if (a == 0xD0 && b >= 0x90 && b <= 0x9F) o[1] = (char)(b + 0x20);                 // А..П
    else if (a == 0xD0 && b >= 0xA0 && b <= 0xAF) o[0] = (char)0xD1, o[1] = (char)(b - 0x20);  // Р..Я
    else if (a == 0xD0 && (b == 0x84 || b == 0x86 || b == 0x87)) o[0] = (char)0xD1, o[1] = (char)(b + 0x10);  // Є І Ї
    else if (a == 0xD2 && b == 0x90) o[1] = (char)0x91;                                  // Ґ
    return o;
}

size_t utf8_length(const std::string &s) {
    size_t n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) n++;
    return n;
}

std::string utf8_ellipsize(const std::string &s, size_t max_cp) {
    if (utf8_length(s) <= max_cp) return s;
    size_t cp = 0, i = 0;
    for (; i < s.size(); i++) {
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) {
            if (cp == max_cp - 1) break;
            cp++;
        }
    }
    return s.substr(0, i) + "…";
}

}  // namespace clawd
