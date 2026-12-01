// Small pure-logic pieces: pomodoro, limits pace, seasons/holidays, alarms, night.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>
#include "clock.h"
#include "model.h"
#include "pet.h"

namespace clawd {

// ---------------------------------------------------------------- pomodoro (D-12)
enum class FocusPhase : uint8_t { Idle, Focus, ShortBreak, LongBreak };

struct Pomodoro {
    FocusPhase phase = FocusPhase::Idle;
    bool paused = false;
    int64_t ends_at = 0;       // UTC seconds, valid when running
    int32_t left_paused = 0;   // seconds left while paused
    int32_t length = 0;        // seconds of the current phase
    uint8_t done_in_cycle = 0; // finished focus blocks since the last long break

    void start_focus(int64_t now, const Settings &s);
    void start_break(int64_t now, const Settings &s);
    void toggle_pause(int64_t now);
    void reset();
    int32_t left(int64_t now) const;
    float progress(int64_t now) const;  // 0..1 elapsed
    // Returns the phase that just finished (Idle if nothing happened).
    FocusPhase update(int64_t now, const Settings &s);
};

// ---------------------------------------------------------------- limits (D-09)
enum class Level : uint8_t { Ok, Warn, Danger };

// Elapsed share of the window (white "even pace" mark), 0..1.
float limit_pace(const LimitWindow &w, int64_t now, int64_t window_seconds);
Level limit_level(float pct);
// "скидання о 19:46 · через 3 год 12 хв"
std::string limit_reset_text(const LimitWindow &w, int64_t now, const TzRule &tz, bool long_window);

// ---------------------------------------------------------------- seasons (D-30..D-32)
Season season_for(const DateTime &local);
enum class Holiday : uint8_t { None, Christmas, NewYear, Valentine, Easter, Halloween, Birthday };
Holiday holiday_for(const DateTime &local, const Settings &s);
const char *holiday_greeting(Holiday h);
// Outfit priority: owner's choice wins, otherwise the season item (D-32).
int effective_outfit(const Pet &p, Season s, const Weather *w);
// Orthodox Easter (Julian computus -> Gregorian), Ukraine.
void easter_date(int year, int &mon, int &day);
// Midnight of January 1st (local) => salute window [start, start+60s).
bool is_new_year_moment(const DateTime &local);

// ---------------------------------------------------------------- alarms (D-29)
// Next ring time (UTC) for an alarm after `now`, or 0 if disabled.
int64_t alarm_next(const Alarm &a, int64_t now, const TzRule &tz);
std::string alarm_days_text(uint8_t days);

// ---------------------------------------------------------------- night mode
bool is_night_by_schedule(const DateTime &local, const Settings &s);

// ---------------------------------------------------------------- weather (Open-Meteo WMO codes)
WeatherKind weather_kind(int code);
const char *weather_text(int code);
// Short advice from Clawd-the-forecaster.
const char *weather_advice(const Weather &w);

}  // namespace clawd
