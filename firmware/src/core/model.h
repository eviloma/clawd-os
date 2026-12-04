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
    Settings,
    // wave 2 (D-64…D-68)
    Session,
    Project,
    Drinks,
    Diary,
    Rates,
    Count
};
// Music, PC monitor and PC remote were removed (D-76), the photo frame (D-77).
// Stored carousels carry the numbering version ("screens"; none = 1); these map
// older ids to the current ones, -1 = dropped.
constexpr int kScreenIdsVersion = 3;
inline int screen_id_from_v2(int v) {  // v2 → v3: Photo (11) removed
    return v < 0 ? -1 : v < 11 ? v : v == 11 ? -1 : v - 1;
}
inline int screen_id_from_v1(int v) {  // v1 → v2 (D-76)
    static const int8_t map[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, -1, -1, 12, 13, 14, 15, 16, 17, -1};
    return v >= 0 && v < (int)sizeof(map) ? map[v] : -1;
}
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

// Claude Code permission mode (D-64)
enum class ClaudeMode : uint8_t { Unknown, Plan, Normal, Auto };

struct DaySegment {
    int64_t from = 0, to = 0;
    uint8_t kind = 0;  // 0 work, 1 wait, 2 pause
};

struct SessionStats {
    std::string sid, project;
    ClaudeMode mode = ClaudeMode::Unknown;
    uint64_t tokens_in = 0, tokens_out = 0, per_hour = 0;
    std::vector<DaySegment> day;
    int64_t at = 0;
};

// Git, CI and PR of the current project (D-65)
struct Commit {
    std::string sha, msg, author;
    int64_t at = 0;
    uint32_t add = 0, del = 0, files = 0;
};

enum class CiState : uint8_t { None, Passing, Failing, Running };

struct Project {
    bool valid = false;
    std::string repo, branch;
    uint32_t dirty = 0, ahead = 0, behind = 0;
    std::vector<Commit> commits;  // newest first
    CiState ci = CiState::None;
    uint16_t ci_passed = 0, ci_total = 0;
    int pr_number = 0;
    std::string pr_title, pr_state;
    int64_t at = 0;
};

struct ClaudeTasks {
    std::string sid;
    std::vector<ClaudeTask> items;
    int64_t at = 0;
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

// Exchange rates (D-68): USD and EUR in hryvnia (NBU), BTC in dollars (CoinGecko)
struct Rate {
    std::string code;          // "USD", "EUR", "BTC"
    bool valid = false;
    float value = 0;
    float week[7] = {0, 0, 0, 0, 0, 0, 0};  // oldest → today
    float change_pct() const { return week[0] > 0 ? (value - week[0]) * 100.0f / week[0] : 0; }
};

struct Rates {
    Rate items[3];
    int64_t at = 0;
    Rates() {
        items[0].code = "USD";
        items[1].code = "EUR";
        items[2].code = "BTC";
    }
};

// ---------------------------------------------------------------- personal data
struct Todo {
    uint16_t id = 0;
    std::string title, time;  // time tag "HH:MM" or ""
    bool done = false;
    int64_t done_at = 0;
};

// Drinks (D-66): water, tea, coffee, cola
enum class Drink : uint8_t { Water, Tea, Coffee, Cola, Count };
constexpr int kDrinkCount = static_cast<int>(Drink::Count);

struct Drinks {
    uint8_t count[kDrinkCount] = {0, 0, 0, 0};       // today
    uint8_t goal[kDrinkCount] = {8, 4, 3, 2};         // target (water, tea) or limit (coffee, cola)
    uint8_t left = 0, right = 2;                      // shown drinks (Drink index)
    int32_t day = 0;
    int32_t water_reward_day = 0;                     // the day the water goal paid out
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
    int32_t badge_day[32] = {};   // local day each badge was earned (diary, D-67)
    int32_t fortune_day = 0;      // day the fortune cookie was opened (D-71)
    uint16_t fortune_idx = 0;
    int64_t last_tick = 0;        // UTC seconds of last needs update
    std::string name = "Clawd";
};

struct DayStats {
    int32_t day = 0;  // days since epoch (local)
    uint32_t tokens = 0, sessions = 0, minutes = 0, lines_added = 0, lines_removed = 0;
    uint16_t xp = 0, pomodoros = 0, todos = 0;
    uint16_t bugs = 0;   // caught in the game that day
    uint8_t water = 0;   // glasses (D-66)
};

struct Stats {
    uint64_t tokens_total = 0;
    uint32_t sessions_total = 0, minutes_total = 0, lines_total = 0;
    uint32_t pomodoros_total = 0, todos_total = 0, games_total = 0, bugs_caught = 0;
    uint16_t water_goal_days = 0, ttt_wins = 0;  // wave 2 badges (D-66, D-72)
    uint16_t streak = 0, best_streak = 0;
    int32_t last_active_day = 0;
    DayStats today;
    std::vector<DayStats> history;  // last 30 days, newest last
};

// ---------------------------------------------------------------- settings
struct Settings {
    uint8_t brightness = 70;  // %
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
    // touch calibration (raw XPT2046 units), 0 = default
    uint16_t cal[8] = {0, 0, 0, 0, 0, 0, 0, 0};
};

// ---------------------------------------------------------------- system status
struct SysStatus {
    bool wifi = false;       // connected as station
    bool ap_mode = false;    // "Clawd-setup" access point active
    bool bridge = false;     // PC bridge connected and authenticated
    bool usb_bridge = false; // bridge connected over USB serial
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
