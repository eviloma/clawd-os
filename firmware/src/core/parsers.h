// Parsers for data the device fetches itself: ICS calendars and Open-Meteo.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>
#include "clock.h"
#include "model.h"

namespace clawd {

// Streaming ICS parser: feed it raw text chunks (any split), then finish().
// Keeps only occurrences that overlap [from, to) — memory stays small even
// for big calendars. Supports DTSTART/DTEND (UTC, TZID treated as device
// zone, all-day DATE), DURATION, SUMMARY, LOCATION, UID and basic RRULE
// (DAILY/WEEKLY/MONTHLY/YEARLY, INTERVAL, COUNT, UNTIL, BYDAY for weekly).
class IcsParser {
public:
    IcsParser(int64_t from, int64_t to, const TzRule &tz, size_t max_events = 16)
        : from_(from), to_(to), tz_(tz), max_(max_events) {}
    void feed(const char *data, size_t len);
    void finish();
    std::vector<CalEvent> &events() { return out_; }

private:
    void line(const std::string &l);
    void end_event();
    int64_t parse_time(const std::string &params, const std::string &value, bool *all_day);
    void add(const CalEvent &e);

    int64_t from_, to_;
    TzRule tz_;
    size_t max_;
    std::string cur_, pending_;
    bool in_event_ = false;
    CalEvent ev_;
    bool has_end_ = false;
    int64_t duration_ = -1;
    std::string rrule_;
    std::vector<CalEvent> out_;
};

std::string ics_unescape(const std::string &s);

// Open-Meteo /v1/forecast response with
// current=temperature_2m,apparent_temperature,weather_code,wind_speed_10m,is_day
// hourly=temperature_2m,weather_code  daily=temperature_2m_max,temperature_2m_min,sunrise,sunset
// timezone=auto, timeformat=unixtime, forecast_days=2
bool parse_open_meteo(const char *json, size_t len, int64_t now, Weather &out);

}  // namespace clawd
