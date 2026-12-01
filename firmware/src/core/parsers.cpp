#include "parsers.h"
#include <ArduinoJson.h>
#include "logic.h"
#include <stdlib.h>
#include <string.h>
#include <algorithm>

namespace clawd {

// ================================================================ ICS

std::string ics_unescape(const std::string &s) {
    std::string o;
    o.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char n = s[++i];
            if (n == 'n' || n == 'N') o += ' ';
            else o += n;
        } else {
            o += s[i];
        }
    }
    return o;
}

// cur_ = current physical line (may span chunks); pending_ = logical line
// being assembled from a physical line plus its folded continuations.
void IcsParser::feed(const char *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        char c = data[i];
        if (c == '\r') continue;
        if (c != '\n') {
            if (cur_.size() < 2048) cur_ += c;
            continue;
        }
        if (!cur_.empty() && (cur_[0] == ' ' || cur_[0] == '\t')) {
            if (pending_.size() < 4096) pending_.append(cur_, 1, std::string::npos);
        } else {
            if (!pending_.empty()) line(pending_);
            pending_ = cur_;
        }
        cur_.clear();
    }
}

void IcsParser::finish() {
    if (!cur_.empty()) feed("\n", 1);
    if (!pending_.empty()) line(pending_);
    pending_.clear();
    std::sort(out_.begin(), out_.end(), [](const CalEvent &a, const CalEvent &b) { return a.start < b.start; });
    if (out_.size() > max_) out_.resize(max_);
}

static bool parse_digits(const char *s, int n, int &out) {
    out = 0;
    for (int i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') return false;
        out = out * 10 + (s[i] - '0');
    }
    return true;
}

int64_t IcsParser::parse_time(const std::string &params, const std::string &v, bool *all_day) {
    int y, m, d, hh = 0, mm = 0, ss = 0;
    if (v.size() < 8 || !parse_digits(v.c_str(), 4, y) || !parse_digits(v.c_str() + 4, 2, m) ||
        !parse_digits(v.c_str() + 6, 2, d))
        return 0;
    bool date_only = v.size() < 15 || params.find("VALUE=DATE") != std::string::npos;
    if (all_day) *all_day = date_only;
    if (!date_only) {
        parse_digits(v.c_str() + 9, 2, hh);
        parse_digits(v.c_str() + 11, 2, mm);
        parse_digits(v.c_str() + 13, 2, ss);
    }
    if (!date_only && v.back() == 'Z') return days_from_civil(y, m, d) * 86400 + hh * 3600 + mm * 60 + ss;
    return from_local(y, m, d, hh, mm, tz_) + ss;
}

static int64_t parse_duration(const std::string &v) {
    // e.g. PT1H30M, P1D, -PT15M
    int64_t total = 0, num = 0;
    bool neg = !v.empty() && v[0] == '-';
    for (char c : v) {
        if (c >= '0' && c <= '9') num = num * 10 + (c - '0');
        else {
            switch (c) {
                case 'W': total += num * 7 * 86400; break;
                case 'D': total += num * 86400; break;
                case 'H': total += num * 3600; break;
                case 'M': total += num * 60; break;
                case 'S': total += num; break;
                default: break;
            }
            num = 0;
        }
    }
    return neg ? -total : total;
}

void IcsParser::line(const std::string &l) {
    size_t colon = l.find(':');
    if (colon == std::string::npos) return;
    std::string head = l.substr(0, colon), value = l.substr(colon + 1);
    size_t semi = head.find(';');
    std::string name = head.substr(0, semi), params = semi == std::string::npos ? "" : head.substr(semi);

    if (name == "BEGIN" && value == "VEVENT") {
        in_event_ = true;
        ev_ = CalEvent{};
        has_end_ = false;
        duration_ = -1;
        rrule_.clear();
        return;
    }
    if (!in_event_) return;
    if (name == "END" && value == "VEVENT") {
        end_event();
        in_event_ = false;
        return;
    }
    if (name == "SUMMARY") ev_.title = ics_unescape(value);
    else if (name == "LOCATION") ev_.location = ics_unescape(value);
    else if (name == "UID") ev_.uid = value;
    else if (name == "DTSTART") ev_.start = parse_time(params, value, &ev_.all_day);
    else if (name == "DTEND") {
        ev_.end = parse_time(params, value, nullptr);
        has_end_ = true;
    } else if (name == "DURATION") duration_ = parse_duration(value);
    else if (name == "RRULE") rrule_ = value;
}

void IcsParser::add(const CalEvent &e) {
    if (e.end <= from_ || e.start >= to_) return;
    out_.push_back(e);
    // keep memory bounded: drop the latest when we have too many
    if (out_.size() > max_ * 2) {
        std::sort(out_.begin(), out_.end(), [](const CalEvent &a, const CalEvent &b) { return a.start < b.start; });
        out_.resize(max_);
    }
}

static std::string rule_part(const std::string &rr, const char *key) {
    std::string k = std::string(key) + "=";
    size_t p = 0;
    while (p < rr.size()) {
        size_t e = rr.find(';', p);
        if (e == std::string::npos) e = rr.size();
        if (rr.compare(p, k.size(), k) == 0) return rr.substr(p + k.size(), e - p - k.size());
        p = e + 1;
    }
    return "";
}

void IcsParser::end_event() {
    if (ev_.start == 0) return;
    if (!has_end_) ev_.end = ev_.start + (duration_ >= 0 ? duration_ : (ev_.all_day ? 86400 : 3600));
    int64_t len = ev_.end - ev_.start;
    if (rrule_.empty()) {
        add(ev_);
        return;
    }
    std::string freq = rule_part(rrule_, "FREQ");
    int interval = atoi(rule_part(rrule_, "INTERVAL").c_str());
    if (interval <= 0) interval = 1;
    int count = atoi(rule_part(rrule_, "COUNT").c_str());
    std::string until_s = rule_part(rrule_, "UNTIL");
    int64_t until = until_s.empty() ? INT64_MAX : parse_time("", until_s, nullptr);
    std::string byday = rule_part(rrule_, "BYDAY");
    static const char *const kDays[] = {"MO", "TU", "WE", "TH", "FR", "SA", "SU"};
    uint8_t mask = 0;
    for (int i = 0; i < 7; i++)
        if (byday.find(kDays[i]) != std::string::npos) mask |= 1u << i;

    DateTime s = to_local(ev_.start, tz_);
    int produced = 0;
    for (int step = 0; step < 4000; step++) {
        int64_t base_day;
        int y = s.year, m = s.mon, d = s.day;
        if (freq == "DAILY") base_day = days_from_civil(y, m, d) + (int64_t)step * interval;
        else if (freq == "WEEKLY") base_day = days_from_civil(y, m, d) + (int64_t)step * 7 * interval;
        else if (freq == "MONTHLY") {
            int mm = m - 1 + step * interval;
            y += mm / 12;
            m = mm % 12 + 1;
            if (d > days_in_month(y, m)) continue;
            base_day = days_from_civil(y, m, d);
        } else if (freq == "YEARLY") {
            y += step * interval;
            if (d > days_in_month(y, m)) continue;
            base_day = days_from_civil(y, m, d);
        } else {
            add(ev_);
            return;
        }
        // Weekly with BYDAY: expand inside the week of base_day.
        int n_variants = (freq == "WEEKLY" && mask) ? 7 : 1;
        int64_t week_monday = base_day - (((base_day % 7) + 7 + 3) % 7);
        for (int v = 0; v < n_variants; v++) {
            int64_t day = base_day;
            if (n_variants == 7) {
                if (!((mask >> v) & 1u)) continue;
                day = week_monday + v;
                if (day < days_from_civil(s.year, s.mon, s.day)) continue;
            }
            int yy, mo, dd;
            civil_from_days(day, yy, mo, dd);
            CalEvent e = ev_;
            e.start = ev_.all_day ? from_local(yy, mo, dd, 0, 0, tz_) : from_local(yy, mo, dd, s.hour, s.min, tz_);
            e.end = e.start + len;
            if (e.start > until) return;
            if (count && produced >= count) return;
            produced++;
            if (e.start >= to_) return;
            add(e);
        }
    }
}

// ================================================================ Open-Meteo

static bool weather_kind_differs(int a, int b) { return weather_kind(a) != weather_kind(b); }

bool parse_open_meteo(const char *json, size_t len, int64_t now, Weather &w) {
    JsonDocument doc;
    if (deserializeJson(doc, json, len)) return false;
    JsonObject cur = doc["current"];
    if (cur.isNull()) return false;
    w.temp = cur["temperature_2m"] | 0.0f;
    w.feels = cur["apparent_temperature"] | w.temp;
    w.code = cur["weather_code"] | 0;
    w.wind = cur["wind_speed_10m"] | 0.0f;
    w.is_day = (cur["is_day"] | 1) != 0;
    JsonObject daily = doc["daily"];
    if (!daily.isNull()) {
        w.t_max = daily["temperature_2m_max"][0] | w.temp;
        w.t_min = daily["temperature_2m_min"][0] | w.temp;
        w.sunrise = daily["sunrise"][0] | (int64_t)0;
        w.sunset = daily["sunset"][0] | (int64_t)0;
    }
    // "далі": first hour (within 12 h) whose weather kind differs from now,
    // otherwise the reading 3 hours ahead.
    JsonArray ht = doc["hourly"]["time"], hc = doc["hourly"]["weather_code"], htmp = doc["hourly"]["temperature_2m"];
    int offset = doc["utc_offset_seconds"] | 0;
    w.next_hour = -1;
    if (!ht.isNull()) {
        int idx_now = -1;
        for (size_t i = 0; i < ht.size(); i++) {
            int64_t t = ht[i] | (int64_t)0;
            if (t > now) {
                idx_now = (int)i;
                break;
            }
        }
        if (idx_now >= 0) {
            int pick = -1;
            for (int i = idx_now; i < (int)ht.size() && i < idx_now + 12; i++)
                if (weather_kind_differs(hc[i] | 0, w.code)) {
                    pick = i;
                    break;
                }
            if (pick < 0) pick = idx_now + 2 < (int)ht.size() ? idx_now + 2 : idx_now;
            int64_t t = ht[pick] | (int64_t)0;
            w.next_hour = (int)(((t + offset) % 86400) / 3600);
            w.next_code = hc[pick] | 0;
            w.next_temp = htmp[pick] | w.temp;
        }
    }
    w.valid = true;
    w.at = now;
    return true;
}

}  // namespace clawd
