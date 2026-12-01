// AppCore: the single owner of device state. Platform code (device or
// simulator) feeds it time, sensor readings and bridge messages; the UI reads
// it and calls its actions. No LVGL / Arduino here.
#pragma once
#include <stdint.h>
#include <functional>
#include <string>
#include <vector>
#include "logic.h"
#include "model.h"
#include "pet.h"

namespace clawd {

enum class LinkResult : uint8_t {
    Ok,         // handled
    Authed,     // connection is now authenticated (hello / paired)
    Rejected,   // bad token or code: close the connection
    Ignored,    // unknown or not allowed before auth
};

enum class Effect : uint8_t { None, Perm, Alarm, Reminder, FocusEnd, BreakEnd, NewYear, Toast, Event };

class App {
public:
    App();

    // ---- platform → app
    void set_time(int64_t utc, bool valid);
    void tick();  // call ~1/s (cheap to call more often)
    // Bridge message (one JSON object). `authed` is per connection; `reply`
    // gets a message to send back on the same connection (may stay empty).
    LinkResult on_link(const char *json, size_t len, bool authed, std::string &reply);
    void on_link_state(bool connected, bool usb);
    std::function<void(const std::string &)> send;  // broadcast to the bridge
    std::function<uint32_t()> rand32;               // platform RNG
    std::function<void(Effect)> effect;             // sound / LED cues
    std::function<void()> request_save;             // persist state soon
    std::function<void(int64_t)> set_clock;         // set the system clock (time from the bridge)

    // ---- persistence (see persist.cpp)
    std::string save_json() const;
    bool load_json(const char *json, size_t len);

    // ---- data
    Settings settings;
    Pet pet;
    Stats stats;
    Economy eco{pet, stats};
    Limits limits;
    std::vector<Session> sessions;
    std::vector<PermRequest> perms;
    std::vector<Event> events;  // newest first, max 20
    ClaudeTasks tasks;
    PcStats pc;
    Media media;
    Weather weather;
    Calendar cal;
    std::vector<Todo> todos;
    std::vector<Alarm> alarms;
    SysStatus sys;
    Pomodoro pomo;

    int64_t now = 0;
    DateTime local;
    int local_day() const { return (int)days_from_civil(local.year, local.mon, local.day); }

    uint32_t rev = 1;  // bumps on every visible change; UI refreshes on change
    void touch() { rev++; }

    // ---- derived
    const Session *active_session() const;
    bool claude_working() const;
    Season season() const { return season_for(local); }
    Holiday holiday() const { return holiday_for(local, settings); }
    int outfit() const { return effective_outfit(pet, season(), &weather); }
    int unread_events = 0;

    // ---- overlays
    int ringing_alarm = -1;  // alarm id while ringing
    int64_t alarm_snooze_until = 0;
    int64_t salute_until = 0;
    int salute_year = 0;
    const CalEvent *reminder() const;
    std::vector<std::string> toasts;  // UI pops them

    // ---- actions (UI → app)
    void perm_answer(const std::string &id, const char *decision);  // allow / deny / always
    void media_cmd(const char *cmd);
    void subscribe(bool pc_topic, bool media_topic);
    void accept_update();
    void decline_update();
    void open_pairing();  // shows a 6-digit code for 2 minutes
    void close_pairing();

    void todo_toggle(uint16_t id);
    uint16_t todo_add(const std::string &title, const std::string &time);
    void todo_remove(uint16_t id);

    uint8_t alarm_add(uint8_t h, uint8_t m, uint8_t days);
    void alarm_update(const Alarm &a);
    void alarm_remove(uint8_t id);
    void alarm_stop();
    void alarm_snooze();
    int64_t next_alarm(int *id = nullptr) const;

    void focus_start();
    void focus_pause();
    void focus_reset();
    void focus_break();

    void reminder_ok();
    void reminder_snooze();

    void game_over(int cookies, int bugs);
    void saved_changed();  // settings/pet/todos changed → request_save
    void clear_events() { events.clear(); unread_events = 0; touch(); }

private:
    void push_event(EventKind k, const std::string &project, const std::string &text, int64_t at);
    void collect_news();
    void check_alarms();
    void recompute_alarms();
    std::string random_token(int len);

    std::vector<int64_t> alarm_next_;
    int64_t last_tick_ = 0;
    int last_season_ = -1;
    bool time_valid_ = false;
    std::string reminder_shown_;
};

}  // namespace clawd
