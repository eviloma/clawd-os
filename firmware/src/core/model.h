// Everything the device knows. Plain data, no LVGL / Arduino dependencies.
// Persistent parts are serialised by persist.cpp; the rest is live data from
// the PC bridge, the network or sensors.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>
#include "clock.h"

namespace clawd {

// ---------------------------------------------------------------- screens
enum class ScreenId : uint8_t {
    Home,
    Limits,
    Notify,
    Clock,
    Focus,
    Todo,
    Calendar,
    Stats,
    Care,
    Games,
    Oracle,
    Photo,
    Music,
    Alarm,
    PcMonitor,
    Settings,
    Count
};
constexpr int kScreenCount = static_cast<int>(ScreenId::Count);

// ---------------------------------------------------------------- Claude
struct LimitWindow {
    bool valid = false;
    float pct = 0;          // 0..100
    int64_t resets_at = 0;  // UTC seconds
};

struct Limits {
    LimitWindow five_hour, seven_day;
    int64_t at = 0;  // when received
};

enum class SessionState : uint8_t { Idle, Working, Waiting, Ended };

struct Session {
    std::string sid, project, activity;
    SessionState state = SessionState::Idle;
    int64_t updated = 0;
};

struct PermRequest {
    std::string id, sid, project, tool, summary;
    bool can_always = true;
    int64_t at = 0;
};

enum class EventKind : uint8_t { Done, Asks, Error, Limit, Info };

struct Event {
    EventKind kind = EventKind::Info;
    std::string project, text;
    int64_t at = 0;
};

enum class TaskStatus : uint8_t { Pending, InProgress, Completed };

struct ClaudeTask {
    std::string id, title;
    TaskStatus status = TaskStatus::Pending;
};

struct ClaudeTasks {
    std::string sid;
    std::vector<ClaudeTask> items;
    int64_t at = 0;
};

// ---------------------------------------------------------------- PC & media
struct PcStats {
    bool valid = false;
    float cpu = 0, cpu_temp = -1, gpu = -1, gpu_temp = -1, ram = 0;
    std::string top;
    int64_t at = 0;
};

enum class MediaState : uint8_t { None, Playing, Paused };

struct Media {
    MediaState state = MediaState::None;
    std::string title, artist, source;
    int pos = 0, dur = 0;  // seconds
    int64_t at = 0;        // when pos was sampled
};

// ---------------------------------------------------------------- world
enum class WeatherKind : uint8_t { Clear, PartlyCloudy, Cloudy, Fog, Drizzle, Rain, Snow, Storm, Unknown };

struct Weather {
    bool valid = false;
    float temp = 0, feels = 0, wind = 0;
    int code = 0;
    bool is_day = true;
    float t_min = 0, t_max = 0;
    // "далі": the most notable change in the next hours
    int next_hour = -1;
    int next_code = 0;
    float next_temp = 0;
    int64_t sunrise = 0, sunset = 0;
    int64_t at = 0;
};

struct CalEvent {
    std::string uid, title, location;
    int64_t start = 0, end = 0;
    bool all_day = false;
};

struct Calendar {
    std::vector<CalEvent> events;  // sorted by start, future-ish only
    int64_t at = 0;
    bool ok = false;
    std::string snoozed_uid;
    int64_t snooze_until = 0;
    std::string dismissed_uid;
};

// ---------------------------------------------------------------- personal data
struct Todo {
    uint16_t id = 0;
    std::string title, time;  // time tag "HH:MM" or ""
    bool done = false;
    int64_t done_at = 0;
};

struct Alarm {
    uint8_t id = 0;
    uint8_t hour = 7, min = 0;
    uint8_t days = 0x1F;  // bit0 = Monday .. bit6 = Sunday; 0 = once
    bool enabled = true;
    std::string label;
};

// ---------------------------------------------------------------- pet & economy
struct Pet {
    float food = 80, mood = 80, energy = 80;  // 0..100
    bool sleeping = false;
    uint32_t xp = 0;
    uint32_t cookies = 5;
    uint8_t game_cookies_today = 0;
    uint32_t owned = 0;           // bitmask of item ids (see pet.cpp catalogue)
    uint32_t seen = 0;            // items whose "нове" mark was seen
    int8_t outfit = -1;           // item id chosen by the owner, -1 = none (season decides)
    uint32_t room_items = 0;      // placed furniture bitmask
    uint32_t badges = 0;          // bitmask of badge ids
    int64_t last_tick = 0;        // UTC seconds of last needs update
    std::string name = "Clawd";
};

struct DayStats {
    int32_t day = 0;  // days since epoch (local)
    uint32_t tokens = 0, sessions = 0, minutes = 0, lines_added = 0, lines_removed = 0;
    uint16_t xp = 0, pomodoros = 0, todos = 0;
};

struct Stats {
    uint64_t tokens_total = 0;
    uint32_t sessions_total = 0, minutes_total = 0, lines_total = 0;
    uint32_t pomodoros_total = 0, todos_total = 0, games_total = 0, bugs_caught = 0;
    uint16_t streak = 0, best_streak = 0;
    int32_t last_active_day = 0;
    DayStats today;
    std::vector<DayStats> history;  // last 30 days, newest last
};

// ---------------------------------------------------------------- settings
struct Settings {
    uint8_t brightness = 70;  // %
    uint8_t volume = 50;      // %
    bool dnd = false;
    bool auto_night = true;
    uint8_t night_from = 23, night_to = 7;  // hours, used when no light sensor reading
    std::vector<ScreenId> carousel = {ScreenId::Home, ScreenId::Limits, ScreenId::Clock, ScreenId::Focus,
                                      ScreenId::Todo};
    std::string city = "Київ";
    float lat = 50.45f, lon = 30.52f;
    std::string ics_url;
    std::string owner;
    uint8_t birthday_day = 0, birthday_mon = 0;
    TzRule tz;
    uint8_t focus_min = 25, short_break_min = 5, long_break_min = 15;
    bool first_run_done = false;
    std::string pair_token;   // the single paired bridge
    std::string bridge_name;
    uint8_t photo_interval_s = 0;  // 0 = static
    // touch calibration (raw XPT2046 units), 0 = default
    uint16_t cal[8] = {0, 0, 0, 0, 0, 0, 0, 0};
};

// ---------------------------------------------------------------- system status
struct SysStatus {
    bool wifi = false;       // connected as station
    bool ap_mode = false;    // "Clawd-setup" access point active
    bool bridge = false;     // PC bridge connected and authenticated
    bool usb_bridge = false; // bridge connected over USB serial
    bool sd = false;
    bool time_valid = false;
    bool night = false;      // night mode active
    int rssi = 0;
    std::string ip, ssid;
    std::string fw = "1.0.0", assets = "-";
    int64_t bridge_seen = 0;
    std::string pair_code;   // shown on the device while pairing is open
    int64_t pair_until = 0;
    bool update_offer = false;
    std::string update_fw, update_notes;
    uint32_t free_heap = 0, min_free_heap = 0;
};

}  // namespace clawd
