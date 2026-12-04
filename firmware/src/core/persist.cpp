// State persistence (D-47): /clawd/state.json on SD + a backup copy in flash.
// Only owner data and the pet are stored; live data from the bridge is not.
#include <ArduinoJson.h>
#include "app.h"

namespace clawd {

static constexpr int kVersion = 1;

std::string App::save_json() const {
    JsonDocument d;
    d["v"] = kVersion;
    d["saved"] = now;

    JsonObject s = d["settings"].to<JsonObject>();
    s["brightness"] = settings.brightness;
    s["dnd"] = settings.dnd;
    s["auto_night"] = settings.auto_night;
    s["night_from"] = settings.night_from;
    s["night_to"] = settings.night_to;
    JsonArray car = s["carousel"].to<JsonArray>();
    for (auto id : settings.carousel) car.add((int)id);
    s["screens"] = kScreenIdsVersion;
    s["city"] = settings.city;
    s["lat"] = settings.lat;
    s["lon"] = settings.lon;
    s["ics"] = settings.ics_url;
    s["owner"] = settings.owner;
    s["bday_d"] = settings.birthday_day;
    s["bday_m"] = settings.birthday_mon;
    s["tz_base"] = settings.tz.base_min;
    s["tz_dst"] = settings.tz.eu_dst;
    s["focus"] = settings.focus_min;
    s["sbreak"] = settings.short_break_min;
    s["lbreak"] = settings.long_break_min;
    s["first_run_done"] = settings.first_run_done;
    s["token"] = settings.pair_token;
    s["bridge"] = settings.bridge_name;
    JsonArray cal = s["cal"].to<JsonArray>();
    for (auto c : settings.cal) cal.add(c);

    JsonObject p = d["pet"].to<JsonObject>();
    p["food"] = pet.food;
    p["mood"] = pet.mood;
    p["energy"] = pet.energy;
    p["sleeping"] = pet.sleeping;
    p["xp"] = pet.xp;
    p["cookies"] = pet.cookies;
    p["game_today"] = pet.game_cookies_today;
    p["owned"] = pet.owned;
    p["seen"] = pet.seen;
    p["outfit"] = pet.outfit;
    p["room"] = pet.room_items;
    p["badges"] = pet.badges;
    p["tick"] = pet.last_tick;
    p["name"] = pet.name;
    JsonArray bd = p["badge_day"].to<JsonArray>();
    for (int i = 0; i < 32; i++) bd.add(pet.badge_day[i]);
    p["fortune_day"] = pet.fortune_day;
    p["fortune_idx"] = pet.fortune_idx;

    JsonObject st = d["stats"].to<JsonObject>();
    st["tokens"] = stats.tokens_total;
    st["sessions"] = stats.sessions_total;
    st["minutes"] = stats.minutes_total;
    st["lines"] = stats.lines_total;
    st["pomodoros"] = stats.pomodoros_total;
    st["todos"] = stats.todos_total;
    st["games"] = stats.games_total;
    st["bugs"] = stats.bugs_caught;
    st["water_days"] = stats.water_goal_days;
    st["ttt_wins"] = stats.ttt_wins;
    st["streak"] = stats.streak;
    st["best"] = stats.best_streak;
    st["active"] = stats.last_active_day;
    auto day = [](JsonObject o, const DayStats &x) {
        o["d"] = x.day;
        o["tok"] = x.tokens;
        o["ses"] = x.sessions;
        o["min"] = x.minutes;
        o["la"] = x.lines_added;
        o["lr"] = x.lines_removed;
        o["xp"] = x.xp;
        o["pom"] = x.pomodoros;
        o["todo"] = x.todos;
        if (x.bugs) o["bugs"] = x.bugs;
        if (x.water) o["water"] = x.water;
    };
    day(st["today"].to<JsonObject>(), stats.today);
    JsonArray hist = st["history"].to<JsonArray>();
    for (auto &h : stats.history) day(hist.add<JsonObject>(), h);

    JsonArray td = d["todos"].to<JsonArray>();
    for (auto &t : todos) {
        JsonObject o = td.add<JsonObject>();
        o["id"] = t.id;
        o["title"] = t.title;
        if (!t.time.empty()) o["time"] = t.time;
        o["done"] = t.done;
        if (t.done_at) o["done_at"] = t.done_at;
    }
    d["salute_year"] = salute_year;
    JsonObject dr = d["drinks"].to<JsonObject>();
    JsonArray dc = dr["count"].to<JsonArray>(), dg = dr["goal"].to<JsonArray>();
    for (int i = 0; i < kDrinkCount; i++) {
        dc.add(drinks.count[i]);
        dg.add(drinks.goal[i]);
    }
    dr["left"] = drinks.left;
    dr["right"] = drinks.right;
    dr["day"] = drinks.day;
    dr["reward_day"] = drinks.water_reward_day;

    std::string out;
    serializeJson(d, out);
    return out;
}

bool App::load_json(const char *json, size_t len) {
    JsonDocument d;
    if (deserializeJson(d, json, len)) return false;
    if ((d["v"] | 0) < 1) return false;

    JsonObject s = d["settings"];
    settings.brightness = s["brightness"] | settings.brightness;
    settings.dnd = s["dnd"] | settings.dnd;
    settings.auto_night = s["auto_night"] | settings.auto_night;
    settings.night_from = s["night_from"] | settings.night_from;
    settings.night_to = s["night_to"] | settings.night_to;
    if (s["carousel"].is<JsonArray>()) {
        std::vector<ScreenId> c;
        const int ver = s["screens"] | 1;  // numbering of the stored ids (D-76, D-77)
        for (int v : s["carousel"].as<JsonArray>()) {
            if (ver < 2) v = screen_id_from_v1(v);
            if (ver < 3) v = screen_id_from_v2(v);
            if (v >= 0 && v < kScreenCount) c.push_back((ScreenId)v);
        }
        if (!c.empty()) settings.carousel = c;
    }
    settings.city = s["city"] | settings.city.c_str();
    settings.lat = s["lat"] | settings.lat;
    settings.lon = s["lon"] | settings.lon;
    settings.ics_url = s["ics"] | settings.ics_url.c_str();
    settings.owner = s["owner"] | settings.owner.c_str();
    settings.birthday_day = s["bday_d"] | settings.birthday_day;
    settings.birthday_mon = s["bday_m"] | settings.birthday_mon;
    settings.tz.base_min = s["tz_base"] | settings.tz.base_min;
    settings.tz.eu_dst = s["tz_dst"] | settings.tz.eu_dst;
    settings.focus_min = s["focus"] | settings.focus_min;
    settings.short_break_min = s["sbreak"] | settings.short_break_min;
    settings.long_break_min = s["lbreak"] | settings.long_break_min;
    settings.first_run_done = s["first_run_done"] | settings.first_run_done;
    settings.pair_token = s["token"] | settings.pair_token.c_str();
    settings.bridge_name = s["bridge"] | settings.bridge_name.c_str();
    if (s["cal"].is<JsonArray>()) {
        int i = 0;
        for (int v : s["cal"].as<JsonArray>())
            if (i < 8) settings.cal[i++] = (uint16_t)v;
    }

    JsonObject p = d["pet"];
    pet.food = p["food"] | pet.food;
    pet.mood = p["mood"] | pet.mood;
    pet.energy = p["energy"] | pet.energy;
    pet.sleeping = p["sleeping"] | pet.sleeping;
    pet.xp = p["xp"] | pet.xp;
    pet.cookies = p["cookies"] | pet.cookies;
    pet.game_cookies_today = p["game_today"] | pet.game_cookies_today;
    pet.owned = p["owned"] | pet.owned;
    pet.seen = p["seen"] | pet.seen;
    pet.outfit = p["outfit"] | pet.outfit;
    pet.room_items = p["room"] | pet.room_items;
    pet.badges = p["badges"] | pet.badges;
    pet.last_tick = p["tick"] | pet.last_tick;
    pet.name = p["name"] | pet.name.c_str();
    if (p["badge_day"].is<JsonArray>()) {
        int i = 0;
        for (int v : p["badge_day"].as<JsonArrayConst>())
            if (i < 32) pet.badge_day[i++] = v;
    }
    pet.fortune_day = p["fortune_day"] | pet.fortune_day;
    pet.fortune_idx = p["fortune_idx"] | pet.fortune_idx;

    JsonObject st = d["stats"];
    stats.tokens_total = st["tokens"] | stats.tokens_total;
    stats.sessions_total = st["sessions"] | stats.sessions_total;
    stats.minutes_total = st["minutes"] | stats.minutes_total;
    stats.lines_total = st["lines"] | stats.lines_total;
    stats.pomodoros_total = st["pomodoros"] | stats.pomodoros_total;
    stats.todos_total = st["todos"] | stats.todos_total;
    stats.games_total = st["games"] | stats.games_total;
    stats.bugs_caught = st["bugs"] | stats.bugs_caught;
    stats.water_goal_days = st["water_days"] | stats.water_goal_days;
    stats.ttt_wins = st["ttt_wins"] | stats.ttt_wins;
    stats.streak = st["streak"] | stats.streak;
    stats.best_streak = st["best"] | stats.best_streak;
    stats.last_active_day = st["active"] | stats.last_active_day;
    auto day = [](JsonObjectConst o) {
        DayStats x;
        x.day = o["d"] | 0;
        x.tokens = o["tok"] | 0u;
        x.sessions = o["ses"] | 0u;
        x.minutes = o["min"] | 0u;
        x.lines_added = o["la"] | 0u;
        x.lines_removed = o["lr"] | 0u;
        x.xp = o["xp"] | 0;
        x.pomodoros = o["pom"] | 0;
        x.todos = o["todo"] | 0;
        x.bugs = o["bugs"] | 0;
        x.water = o["water"] | 0;
        return x;
    };
    if (st["today"].is<JsonObject>()) stats.today = day(st["today"]);
    stats.history.clear();
    for (JsonObjectConst h : st["history"].as<JsonArrayConst>()) stats.history.push_back(day(h));

    todos.clear();
    for (JsonObjectConst o : d["todos"].as<JsonArrayConst>()) {
        Todo t;
        t.id = o["id"] | 0;
        t.title = o["title"] | "";
        t.time = o["time"] | "";
        t.done = o["done"] | false;
        t.done_at = o["done_at"] | (int64_t)0;
        todos.push_back(t);
    }
    salute_year = d["salute_year"] | 0;
    JsonObjectConst dr = d["drinks"];
    if (!dr.isNull()) {
        int i = 0;
        for (int v : dr["count"].as<JsonArrayConst>())
            if (i < kDrinkCount) drinks.count[i++] = (uint8_t)v;
        i = 0;
        for (int v : dr["goal"].as<JsonArrayConst>())
            if (i < kDrinkCount) drinks.goal[i++] = (uint8_t)v;
        drinks.left = dr["left"] | drinks.left;
        drinks.right = dr["right"] | drinks.right;
        drinks.day = dr["day"] | drinks.day;
        drinks.water_reward_day = dr["reward_day"] | drinks.water_reward_day;
    }
    touch();
    return true;
}

}  // namespace clawd
