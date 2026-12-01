#include "logic.h"
#include <stdio.h>
#include "fmt.h"

namespace clawd {

// ================================================================ pomodoro

static int32_t phase_len(FocusPhase p, const Settings &s) {
    switch (p) {
        case FocusPhase::Focus: return s.focus_min * 60;
        case FocusPhase::ShortBreak: return s.short_break_min * 60;
        case FocusPhase::LongBreak: return s.long_break_min * 60;
        default: return 0;
    }
}

void Pomodoro::start_focus(int64_t now, const Settings &s) {
    phase = FocusPhase::Focus;
    paused = false;
    length = phase_len(phase, s);
    ends_at = now + length;
}

void Pomodoro::start_break(int64_t now, const Settings &s) {
    phase = (done_in_cycle >= 4) ? FocusPhase::LongBreak : FocusPhase::ShortBreak;
    if (phase == FocusPhase::LongBreak) done_in_cycle = 0;
    paused = false;
    length = phase_len(phase, s);
    ends_at = now + length;
}

void Pomodoro::toggle_pause(int64_t now) {
    if (phase == FocusPhase::Idle) return;
    if (paused) {
        ends_at = now + left_paused;
        paused = false;
    } else {
        left_paused = left(now);
        paused = true;
    }
}

void Pomodoro::reset() {
    phase = FocusPhase::Idle;
    paused = false;
    ends_at = 0;
    length = 0;
}

int32_t Pomodoro::left(int64_t now) const {
    if (phase == FocusPhase::Idle) return 0;
    if (paused) return left_paused;
    int64_t l = ends_at - now;
    return l > 0 ? (int32_t)l : 0;
}

float Pomodoro::progress(int64_t now) const {
    if (length <= 0) return 0;
    float p = 1.0f - (float)left(now) / (float)length;
    return p < 0 ? 0 : (p > 1 ? 1 : p);
}

FocusPhase Pomodoro::update(int64_t now, const Settings &s) {
    if (phase == FocusPhase::Idle || paused || now < ends_at) return FocusPhase::Idle;
    FocusPhase finished = phase;
    if (finished == FocusPhase::Focus) {
        done_in_cycle++;
        start_break(now, s);
    } else {
        start_focus(now, s);
        paused = true;  // wait for "До роботи"
        left_paused = length;
    }
    return finished;
}

// ================================================================ limits

float limit_pace(const LimitWindow &w, int64_t now, int64_t window_seconds) {
    if (!w.valid || w.resets_at <= 0 || window_seconds <= 0) return 0;
    int64_t start = w.resets_at - window_seconds;
    float p = (float)(now - start) / (float)window_seconds;
    return p < 0 ? 0 : (p > 1 ? 1 : p);
}

Level limit_level(float pct) {
    if (pct >= 90) return Level::Danger;
    if (pct >= 80) return Level::Warn;
    return Level::Ok;
}

std::string limit_reset_text(const LimitWindow &w, int64_t now, const TzRule &tz, bool long_window) {
    if (!w.valid || w.resets_at <= 0) return "немає даних";
    DateTime r = to_local(w.resets_at, tz);
    char b[96];
    if (long_window) {
        snprintf(b, sizeof b, "скидання %s о %s · %s", kWeekdayShort[r.wday], hhmm(r).c_str(),
                 in_duration(w.resets_at - now).c_str());
    } else {
        snprintf(b, sizeof b, "скидання о %s · %s", hhmm(r).c_str(), in_duration(w.resets_at - now).c_str());
    }
    return b;
}

// ================================================================ seasons

Season season_for(const DateTime &d) {
    switch (d.mon) {
        case 12: case 1: case 2: return Season::Winter;
        case 3: case 4: case 5: return Season::Spring;
        case 6: case 7: case 8: return Season::Summer;
        default: return Season::Autumn;
    }
}

void easter_date(int year, int &mon, int &day) {
    // Meeus Julian algorithm, then +13 days (valid 1900..2099).
    int a = year % 4, b = year % 7, c = year % 19;
    int d = (19 * c + 15) % 30;
    int e = (2 * a + 4 * b - d + 34) % 7;
    int m = (d + e + 114) / 31;
    int dd = (d + e + 114) % 31 + 1;
    int64_t days = days_from_civil(year, m, dd) + 13;
    int y;
    civil_from_days(days, y, mon, day);
}

Holiday holiday_for(const DateTime &d, const Settings &s) {
    if (s.birthday_mon && d.mon == s.birthday_mon && d.day == s.birthday_day) return Holiday::Birthday;
    if (d.mon == 12 && d.day >= 24 && d.day <= 26) return Holiday::Christmas;
    if ((d.mon == 12 && d.day == 31) || (d.mon == 1 && d.day <= 2)) return Holiday::NewYear;
    if (d.mon == 2 && d.day == 14) return Holiday::Valentine;
    if (d.mon == 10 && d.day == 31) return Holiday::Halloween;
    int em, ed;
    easter_date(d.year, em, ed);
    if (d.mon == em && d.day == ed) return Holiday::Easter;
    return Holiday::None;
}

const char *holiday_greeting(Holiday h) {
    switch (h) {
        case Holiday::Christmas: return "Веселого Різдва!";
        case Holiday::NewYear: return "З Новим роком!";
        case Holiday::Valentine: return "Обіймашки!";
        case Holiday::Easter: return "Христос воскрес!";
        case Holiday::Halloween: return "Бу! Цукерки є?";
        case Holiday::Birthday: return "З днем народження!";
        default: return "";
    }
}

int effective_outfit(const Pet &p, Season s, const Weather *w) {
    if (p.outfit >= 0) return p.outfit;  // owner's choice wins (D-32)
    auto owned = [&](int id) { return (p.owned >> id) & 1u; };
    switch (s) {
        case Season::Winter: return owned(0) ? 0 : (owned(1) ? 1 : -1);
        case Season::Spring: return owned(2) ? 2 : -1;
        case Season::Summer: return owned(3) ? 3 : -1;
        case Season::Autumn:
            if (w && w->valid && w->temp < 5 && owned(1)) return 1;
            return owned(4) ? 4 : -1;
    }
    return -1;
}

bool is_new_year_moment(const DateTime &d) { return d.mon == 1 && d.day == 1 && d.hour == 0 && d.min == 0; }

// ================================================================ alarms

int64_t alarm_next(const Alarm &a, int64_t now, const TzRule &tz) {
    if (!a.enabled) return 0;
    DateTime l = to_local(now, tz);
    for (int i = 0; i < 8; i++) {
        int64_t day = days_from_civil(l.year, l.mon, l.day) + i;
        int y, m, d;
        civil_from_days(day, y, m, d);
        int wday = (int)(((day % 7) + 7 + 3) % 7);
        if (a.days && !((a.days >> wday) & 1u)) continue;
        int64_t t = from_local(y, m, d, a.hour, a.min, tz);
        if (t > now) return t;
    }
    return 0;
}

std::string alarm_days_text(uint8_t days) {
    if (days == 0) return "один раз";
    if (days == 0x7F) return "щодня";
    if (days == 0x1F) return "будні";
    if (days == 0x60) return "вихідні";
    std::string s;
    for (int i = 0; i < 7; i++)
        if ((days >> i) & 1u) {
            if (!s.empty()) s += " ";
            s += kWeekdayShort[i];
        }
    return s;
}

// ================================================================ night

bool is_night_by_schedule(const DateTime &l, const Settings &s) {
    if (s.night_from == s.night_to) return false;
    if (s.night_from > s.night_to) return l.hour >= s.night_from || l.hour < s.night_to;
    return l.hour >= s.night_from && l.hour < s.night_to;
}

// ================================================================ weather

WeatherKind weather_kind(int c) {
    if (c == 0 || c == 1) return WeatherKind::Clear;
    if (c == 2) return WeatherKind::PartlyCloudy;
    if (c == 3) return WeatherKind::Cloudy;
    if (c == 45 || c == 48) return WeatherKind::Fog;
    if (c >= 51 && c <= 57) return WeatherKind::Drizzle;
    if ((c >= 61 && c <= 67) || (c >= 80 && c <= 82)) return WeatherKind::Rain;
    if ((c >= 71 && c <= 77) || c == 85 || c == 86) return WeatherKind::Snow;
    if (c >= 95) return WeatherKind::Storm;
    return WeatherKind::Unknown;
}

const char *weather_text(int c) {
    switch (c) {
        case 0: return "Ясно";
        case 1: return "Переважно ясно";
        case 2: return "Мінлива хмарність";
        case 3: return "Хмарно";
        case 45: case 48: return "Туман";
        case 51: case 53: case 55: return "Мряка";
        case 56: case 57: return "Крижана мряка";
        case 61: return "Невеликий дощ";
        case 63: return "Дощ";
        case 65: return "Злива";
        case 66: case 67: return "Крижаний дощ";
        case 71: return "Невеликий сніг";
        case 73: return "Сніг";
        case 75: return "Снігопад";
        case 77: return "Снігова крупа";
        case 80: case 81: return "Короткочасний дощ";
        case 82: return "Сильна злива";
        case 85: case 86: return "Заметіль";
        case 95: return "Гроза";
        case 96: case 99: return "Гроза з градом";
        default: return "—";
    }
}

const char *weather_advice(const Weather &w) {
    if (!w.valid) return "Погоду ще не знаю";
    WeatherKind k = weather_kind(w.code);
    WeatherKind nk = w.next_hour >= 0 ? weather_kind(w.next_code) : k;
    if (k == WeatherKind::Storm || nk == WeatherKind::Storm) return "Гроза! Краще вдома";
    if (k == WeatherKind::Rain || k == WeatherKind::Drizzle) return "Бери парасольку!";
    if (nk == WeatherKind::Rain || nk == WeatherKind::Drizzle) return "Згодом дощ — парасолька!";
    if (k == WeatherKind::Snow) return "Сніг! Теплі шкарпетки";
    if (w.temp <= -10) return "Дуже холодно, шарф!";
    if (w.temp <= 3) return "Холодно, вдягни шарф";
    if (w.temp >= 30) return "Спека! Пий воду";
    if (w.temp >= 24 && k == WeatherKind::Clear && w.is_day) return "Сонце! Окуляри";
    if (w.wind >= 40) return "Сильний вітер";
    if (k == WeatherKind::Fog) return "Туман, обережно";
    return "Гарна погода для прогулянки";
}

}  // namespace clawd
