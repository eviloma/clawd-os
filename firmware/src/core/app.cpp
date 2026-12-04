#include "app.h"
#include <ArduinoJson.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace clawd {

static constexpr size_t kMaxEvents = 20;
static constexpr size_t kMaxPerms = 8;
static constexpr size_t kMaxTodos = 30;

App::App() {
    rand32 = []() -> uint32_t { return (uint32_t)rand(); };
}

// ================================================================ time & tick

void App::set_time(int64_t utc, bool valid) {
    // A clock jump (NTP sync after boot, time from the bridge): keep a running
    // focus timer relative, so it does not end by accident.
    bool jumped = now != 0 && (utc - now > 3600 || now - utc > 3600);
    if (jumped && pomo.phase != FocusPhase::Idle && !pomo.paused) pomo.ends_at += utc - now;
    now = utc;
    time_valid_ = valid;
    sys.time_valid = valid;
    local = to_local(utc, settings.tz);
}

void App::tick() {
    if (now == last_tick_) return;  // at most once per second
    int64_t prev = last_tick_;
    last_tick_ = now;

    if (time_valid_) {
        eco.tick(now, local_day(), sys.night, claude_working());
        drinks_roll(drinks, local_day());
        int s = (int)season();
        if (s != last_season_) {
            eco.grant_season((Season)s);
            last_season_ = s;
        }
        // New Year salute (D-30): once per year, at local midnight.
        if (is_new_year_moment(local) && salute_year != local.year) {
            salute_year = local.year;
            salute_until = now + 60;
            if (effect) effect(Effect::NewYear);
            touch();
        }
        // Calendar reminder: fire effect once per event.
        const CalEvent *r = reminder();
        if (r && reminder_shown_ != r->uid + std::to_string(cal.snooze_until)) {
            reminder_shown_ = r->uid + std::to_string(cal.snooze_until);
            if (effect) effect(Effect::Reminder);
            touch();
        }
    }

    FocusPhase done = pomo.update(now, settings);
    if (done == FocusPhase::Focus) {
        eco.on_pomodoro(local_day());
        if (effect) effect(Effect::FocusEnd);
        saved_changed();
    } else if (done != FocusPhase::Idle) {
        if (effect) effect(Effect::BreakEnd);
        touch();
    }

    if (!sys.pair_code.empty() && now > sys.pair_until) close_pairing();
    if (salute_until && now >= salute_until) {
        salute_until = 0;
        touch();
    }
    // the clock on screen changes every minute
    if (prev / 60 != now / 60) touch();
    collect_news();
}

void App::collect_news() {
    if (eco.news.items.empty()) return;
    for (auto &n : eco.news.items) toasts.push_back(n);
    eco.news.items.clear();
    if (effect) effect(Effect::Toast);
    saved_changed();
}

void App::saved_changed() {
    touch();
    if (request_save) request_save();
}

// ================================================================ derived

const Session *App::active_session() const {
    const Session *best = nullptr;
    for (auto &s : sessions) {
        if (s.state == SessionState::Ended) continue;
        if (!best || s.updated > best->updated) best = &s;
    }
    return best;
}

bool App::claude_working() const {
    const Session *s = active_session();
    return s && s->state == SessionState::Working && now - s->updated < 15 * 60;
}

const CalEvent *App::reminder() const {
    for (auto &e : cal.events) {
        if (e.all_day) continue;
        if (now < e.start - 300 || now >= e.start + 300) continue;
        if (e.uid == cal.dismissed_uid) continue;
        if (e.uid == cal.snoozed_uid && now < cal.snooze_until) continue;
        return &e;
    }
    return nullptr;
}

// ================================================================ bridge protocol (docs/protocol.md)

static SessionState parse_state(const char *s) {
    if (!s) return SessionState::Idle;
    if (!strcmp(s, "working")) return SessionState::Working;
    if (!strcmp(s, "waiting")) return SessionState::Waiting;
    if (!strcmp(s, "ended")) return SessionState::Ended;
    return SessionState::Idle;
}

static EventKind parse_kind(const char *s) {
    if (!s) return EventKind::Info;
    if (!strcmp(s, "done")) return EventKind::Done;
    if (!strcmp(s, "asks")) return EventKind::Asks;
    if (!strcmp(s, "error")) return EventKind::Error;
    if (!strcmp(s, "limit")) return EventKind::Limit;
    return EventKind::Info;
}

static TaskStatus parse_task(const char *s) {
    if (!s) return TaskStatus::Pending;
    if (!strcmp(s, "in_progress")) return TaskStatus::InProgress;
    if (!strcmp(s, "completed")) return TaskStatus::Completed;
    return TaskStatus::Pending;
}

static void read_window(JsonVariantConst v, LimitWindow &w) {
    if (v.isNull()) {
        w.valid = false;
        return;
    }
    w.valid = true;
    w.pct = v["pct"] | 0.0f;
    w.resets_at = v["resets_at"] | (int64_t)0;
}

std::string App::random_token(int len) {
    static const char a[] = "abcdefghijkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    std::string t;
    for (int i = 0; i < len; i++) t += a[rand32() % (sizeof a - 1)];
    return t;
}

void App::push_event(EventKind k, const std::string &project, const std::string &text, int64_t at) {
    Event e;
    e.kind = k;
    e.project = project;
    e.text = text;
    e.at = at ? at : now;
    events.insert(events.begin(), e);
    if (events.size() > kMaxEvents) events.pop_back();
    unread_events++;
    if (effect) effect(Effect::Event);
}

LinkResult App::on_link(const char *json, size_t len, bool authed, std::string &reply) {
    JsonDocument doc;
    if (deserializeJson(doc, json, len)) return LinkResult::Ignored;
    const char *t = doc["t"];
    if (!t) return LinkResult::Ignored;
    sys.bridge_seen = now;

    // ---- unauthenticated
    if (!strcmp(t, "hello")) {
        const char *tok = doc["token"] | "";
        if (settings.pair_token.empty() || settings.pair_token != tok) {
            reply = R"({"t":"error","code":"bad_token"})";
            return LinkResult::Rejected;
        }
        JsonDocument r;
        r["t"] = "welcome";
        r["fw"] = sys.fw;
        r["assets"] = sys.assets;
        r["name"] = pet.name;
        serializeJson(r, reply);
        return LinkResult::Authed;
    }
    if (!strcmp(t, "pair_start")) {
        open_pairing();
        return LinkResult::Ok;
    }
    if (!strcmp(t, "pair")) {
        const char *code = doc["code"] | "";
        if (sys.pair_code.empty() || sys.pair_code != code || now > sys.pair_until) {
            reply = R"({"t":"error","code":"bad_code"})";
            return LinkResult::Rejected;
        }
        settings.pair_token = random_token(24);
        settings.bridge_name = doc["name"] | "ПК";
        close_pairing();
        JsonDocument r;
        r["t"] = "paired";
        r["token"] = settings.pair_token;
        serializeJson(r, reply);
        toasts.push_back("ПК під'єднано: " + settings.bridge_name);
        saved_changed();
        return LinkResult::Authed;
    }
    if (!authed) return LinkResult::Ignored;

    // ---- authenticated
    if (!strcmp(t, "ping")) {
        reply = R"({"t":"pong"})";
        return LinkResult::Ok;
    }
    if (!strcmp(t, "limits")) {
        read_window(doc["five_hour"], limits.five_hour);
        read_window(doc["seven_day"], limits.seven_day);
        limits.at = doc["at"] | now;
    } else if (!strcmp(t, "session")) {
        std::string sid = doc["sid"] | "";
        Session *s = nullptr;
        for (auto &x : sessions)
            if (x.sid == sid) s = &x;
        if (!s) {
            sessions.push_back(Session{});
            s = &sessions.back();
            s->sid = sid;
            if (sessions.size() > 6) sessions.erase(sessions.begin());
            s = nullptr;
            for (auto &x : sessions)
                if (x.sid == sid) s = &x;
        }
        SessionState prev = s->state;
        s->project = doc["project"] | s->project.c_str();
        s->state = parse_state(doc["state"]);
        s->activity = doc["activity"] | "";
        s->updated = now;
        if (s->state == SessionState::Ended && prev != SessionState::Ended) {
            eco.on_session_end(local_day(), local.hour);
            saved_changed();
            // drop ended sessions
            for (size_t i = 0; i < sessions.size(); i++)
                if (sessions[i].sid == sid) {
                    sessions.erase(sessions.begin() + i);
                    break;
                }
        }
    } else if (!strcmp(t, "perm_request")) {
        PermRequest p;
        p.id = doc["id"] | "";
        for (auto &x : perms)
            if (x.id == p.id) return LinkResult::Ok;
        p.sid = doc["sid"] | "";
        p.project = doc["project"] | "";
        p.tool = doc["tool"] | "";
        p.summary = doc["summary"] | "";
        p.can_always = doc["can_always"] | true;
        p.at = now;
        if (perms.size() >= kMaxPerms) perms.erase(perms.begin());
        perms.push_back(p);
        if (effect) effect(Effect::Perm);
    } else if (!strcmp(t, "perm_cancel")) {
        std::string id = doc["id"] | "";
        for (size_t i = 0; i < perms.size(); i++)
            if (perms[i].id == id) {
                perms.erase(perms.begin() + i);
                break;
            }
    } else if (!strcmp(t, "event")) {
        push_event(parse_kind(doc["kind"]), doc["project"] | "", doc["text"] | "", doc["at"] | now);
    } else if (!strcmp(t, "tasks")) {
        std::string sid = doc["sid"] | "";
        std::vector<ClaudeTask> items;
        for (JsonVariantConst v : doc["items"].as<JsonArrayConst>()) {
            ClaudeTask k;
            k.id = v["id"] | "";
            k.title = v["title"] | "";
            k.status = parse_task(v["status"]);
            bool was_done = false, known = false;
            if (tasks.sid == sid)
                for (auto &o : tasks.items)
                    if (o.id == k.id) {
                        known = true;
                        was_done = o.status == TaskStatus::Completed;
                    }
            if (known && !was_done && k.status == TaskStatus::Completed) eco.on_task_completed();
            items.push_back(k);
            if (items.size() >= 16) break;
        }
        tasks.sid = sid;
        tasks.items = items;
        tasks.at = now;
    } else if (!strcmp(t, "stats")) {
        uint32_t tokens = doc["tokens"] | 0u;
        eco.on_tokens(tokens, local_day(), local.hour);
        stats.today.minutes = doc["minutes"] | stats.today.minutes;
        stats.today.lines_added = doc["lines_added"] | stats.today.lines_added;
        stats.today.lines_removed = doc["lines_removed"] | stats.today.lines_removed;
        uint32_t s = doc["sessions"] | 0u;
        if (s > stats.today.sessions) stats.today.sessions = s;
        saved_changed();
    } else if (!strcmp(t, "mode")) {
        session_stats.mode = mode_from_wire(doc["mode"]);
        if (doc["sid"].is<const char *>()) session_stats.sid = doc["sid"].as<const char *>();
    } else if (!strcmp(t, "session_stats")) {
        SessionStats &ss = session_stats;
        ss.sid = doc["sid"] | ss.sid.c_str();
        ss.project = doc["project"] | ss.project.c_str();
        ss.tokens_in = doc["tokens_in"] | (uint64_t)0;
        ss.tokens_out = doc["tokens_out"] | (uint64_t)0;
        ss.per_hour = doc["per_hour"] | (uint64_t)0;
        ss.day.clear();
        for (JsonVariantConst v : doc["day"].as<JsonArrayConst>()) {
            DaySegment sg;
            sg.from = v["from"] | (int64_t)0;
            sg.to = v["to"] | (int64_t)0;
            const char *k = v["kind"] | "work";
            sg.kind = !strcmp(k, "wait") ? 1 : !strcmp(k, "pause") ? 2 : 0;
            if (sg.to > sg.from) ss.day.push_back(sg);
            if (ss.day.size() >= 48) break;
        }
        ss.at = now;
    } else if (!strcmp(t, "git")) {
        project.valid = true;
        project.repo = doc["repo"] | "";
        project.branch = doc["branch"] | "";
        project.dirty = doc["dirty"] | 0u;
        project.ahead = doc["ahead"] | 0u;
        project.behind = doc["behind"] | 0u;
        project.commits.clear();
        for (JsonVariantConst v : doc["commits"].as<JsonArrayConst>()) {
            Commit c;
            c.sha = v["sha"] | "";
            if (c.sha.size() > 7) c.sha.resize(7);
            c.msg = v["msg"] | "";
            c.author = v["author"] | "";
            c.at = v["at"] | (int64_t)0;
            c.add = v["add"] | 0u;
            c.del = v["del"] | 0u;
            c.files = v["files"] | 0u;
            project.commits.push_back(c);
            if (project.commits.size() >= 8) break;
        }
        project.at = now;
    } else if (!strcmp(t, "ci")) {
        const char *st = doc["state"] | "none";
        CiState before = project.ci;
        project.ci = !strcmp(st, "passing") ? CiState::Passing
                     : !strcmp(st, "failing") ? CiState::Failing
                     : !strcmp(st, "running") ? CiState::Running
                                              : CiState::None;
        project.ci_passed = doc["passed"] | 0;
        project.ci_total = doc["total"] | 0;
        JsonVariantConst pr = doc["pr"];
        project.pr_number = pr["number"] | 0;
        project.pr_title = pr["title"] | "";
        project.pr_state = pr["state"] | "";
        if (project.ci == CiState::Failing && before != CiState::Failing)
            push_event(EventKind::Error, project.repo, "CI впав", now);
    } else if (!strcmp(t, "update_available")) {
        sys.update_offer = true;
        sys.update_fw = doc["fw"] | "";
        sys.update_notes = doc["notes"] | "";
    } else if (!strcmp(t, "time")) {
        // the bridge can provide time when NTP is unreachable (USB mode)
        int64_t utc = doc["utc"] | (int64_t)0;
        if (!time_valid_ && utc > 1700000000) {
            if (set_clock) set_clock(utc);
            set_time(utc, true);
        }
    } else {
        return LinkResult::Ignored;
    }
    touch();
    return LinkResult::Ok;
}

void App::on_link_state(bool connected, bool usb) {
    sys.bridge = connected;
    sys.usb_bridge = connected && usb;
    if (!connected) {
        // permission requests cannot be answered any more — the terminal still can
        perms.clear();
        sessions.clear();
    }
    touch();
}

// ================================================================ actions

void App::perm_answer(const std::string &id_ref, const char *decision) {
    const std::string id = id_ref;  // id_ref may point into perms, which we modify below
    for (size_t i = 0; i < perms.size(); i++)
        if (perms[i].id == id) {
            perms.erase(perms.begin() + i);
            break;
        }
    if (send) {
        JsonDocument d;
        d["t"] = "perm_answer";
        d["id"] = id;
        d["decision"] = decision;
        std::string s;
        serializeJson(d, s);
        send(s);
    }
    touch();
}

void App::subscribe(uint8_t topics) {
    if (!send) return;
    JsonDocument d;
    d["t"] = "subscribe";
    JsonArray a = d["topics"].to<JsonArray>();
    if (topics & kTopicProject) a.add("project");
    std::string s;
    serializeJson(d, s);
    send(s);
}

void App::accept_update() {
    if (send) {
        JsonDocument d;
        d["t"] = "update_accept";
        d["fw"] = sys.update_fw;
        std::string s;
        serializeJson(d, s);
        send(s);
    }
    sys.update_offer = false;
    toasts.push_back("Оновлення завантажується…");
    touch();
}

void App::decline_update() {
    sys.update_offer = false;
    touch();
}

void App::open_pairing() {
    char b[8];
    snprintf(b, sizeof b, "%06u", (unsigned)(rand32() % 1000000u));
    sys.pair_code = b;
    sys.pair_until = now + 120;
    touch();
}

void App::close_pairing() {
    sys.pair_code.clear();
    sys.pair_until = 0;
    touch();
}

// ---- todos

void App::todo_toggle(uint16_t id) {
    for (auto &t : todos)
        if (t.id == id) {
            t.done = !t.done;
            if (t.done && t.done_at == 0) {
                t.done_at = now;
                eco.on_todo_done(local_day());  // rewarded once per item
            }
        }
    saved_changed();
}

uint16_t App::todo_add(const std::string &title, const std::string &time) {
    if (todos.size() >= kMaxTodos || title.empty()) return 0;
    uint16_t id = 1;
    for (auto &t : todos)
        if (t.id >= id) id = t.id + 1;
    Todo t;
    t.id = id;
    t.title = title;
    t.time = time;
    todos.push_back(t);
    saved_changed();
    return id;
}

void App::todo_remove(uint16_t id) {
    for (size_t i = 0; i < todos.size(); i++)
        if (todos[i].id == id) {
            todos.erase(todos.begin() + i);
            break;
        }
    saved_changed();
}

// ---- focus

void App::focus_start() {
    pomo.start_focus(now, settings);
    touch();
}
void App::focus_pause() {
    pomo.toggle_pause(now);
    touch();
}
void App::focus_reset() {
    pomo.reset();
    touch();
}
void App::focus_break() {
    pomo.start_break(now, settings);
    touch();
}

// ---- calendar reminder

void App::reminder_ok() {
    if (const CalEvent *e = reminder()) cal.dismissed_uid = e->uid;
    touch();
}

void App::reminder_snooze() {
    if (const CalEvent *e = reminder()) {
        cal.snoozed_uid = e->uid;
        cal.snooze_until = now + 300;
    }
    touch();
}

// ---- games

void App::game_over(int cookies, int bugs) {
    int got = eco.on_game(cookies, bugs, local_day());
    if (got > 0) toasts.push_back("+" + std::to_string(got) + " печива");
    saved_changed();
}

// ================================================================ wave 2 actions

static void send_json(App &a, JsonDocument &d) {
    if (!a.send) return;
    std::string s;
    serializeJson(d, s);
    a.send(s);
}

void App::set_mode(ClaudeMode m) {
    JsonDocument d;
    d["t"] = "set_mode";
    d["mode"] = mode_wire(m);
    send_json(*this, d);
    session_stats.mode = m;  // optimistic; the bridge confirms with "mode"
    touch();
}

void App::drink(Drink k, int delta) {
    if (drink_add(drinks, k, delta, local_day())) {
        eco.on_water_goal(local_day());
        toasts.push_back("Вода на сьогодні є! +5 XP, +1 печиво");
    }
    stats.today.water = drinks.count[(int)Drink::Water];
    saved_changed();
}

void App::ttt_finished(int result, bool hard) {
    if (result == 1) {
        stats.ttt_wins++;
        game_over(hard ? 3 : 1, 0);
    } else if (result == 3) {
        game_over(hard ? 1 : 0, 0);
    } else {
        game_over(0, 0);
    }
}

}  // namespace clawd
