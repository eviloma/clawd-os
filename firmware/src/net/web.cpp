// clawd.local: web app for the phone (D-33), JSON API, OTA upload and the
// WebSocket /ws for the PC bridge (D-44).
#include <Arduino.h>
#include <ArduinoJson.h>
#include <AsyncJson.h>
#include <ESPAsyncWebServer.h>
#include <SD.h>
#include <Update.h>
#include <WiFi.h>
#include <map>
#include "core/fmt.h"
#include "core/pet.h"
#include "hal/esp32/storage.h"
#include "hal/hal.h"
#include "net.h"
#include "web_index.h"

using namespace clawd;

namespace {
App *g_app = nullptr;
AsyncWebServer server(80);
AsyncWebSocket ws("/ws");
std::map<uint32_t, bool> g_authed;  // ws client id → authenticated (guarded by clawd_lock)
std::string g_key;
uint32_t g_reboot_ms = 0;

bool authorized(AsyncWebServerRequest *r) {
    if (r->hasHeader("X-Clawd-Key") && r->getHeader("X-Clawd-Key")->value() == g_key.c_str()) return true;
    if (r->hasParam("k") && r->getParam("k")->value() == g_key.c_str()) return true;
    if (r->hasHeader("X-Clawd-Token")) {
        ClawdGuard g;
        const std::string &t = g_app->settings.pair_token;
        return !t.empty() && r->getHeader("X-Clawd-Token")->value() == t.c_str();
    }
    return false;
}

void deny(AsyncWebServerRequest *r) { r->send(401, "application/json", "{\"error\":\"key\"}"); }

void send_json(AsyncWebServerRequest *r, const JsonDocument &d) {
    String s;
    serializeJson(d, s);
    r->send(200, "application/json", s);
}

void ok(AsyncWebServerRequest *r) { r->send(200, "application/json", "{\"ok\":true}"); }

void state_json(JsonDocument &d) {
    App &a = *g_app;
    JsonObject s = d["settings"].to<JsonObject>();
    s["brightness"] = a.settings.brightness;
    s["volume"] = a.settings.volume;
    s["dnd"] = a.settings.dnd;
    s["auto_night"] = a.settings.auto_night;
    s["night_from"] = a.settings.night_from;
    s["night_to"] = a.settings.night_to;
    JsonArray car = s["carousel"].to<JsonArray>();
    for (auto id : a.settings.carousel) car.add((int)id);
    s["city"] = a.settings.city;
    s["lat"] = a.settings.lat;
    s["lon"] = a.settings.lon;
    s["ics"] = a.settings.ics_url;
    s["owner"] = a.settings.owner;
    s["bday_d"] = a.settings.birthday_day;
    s["bday_m"] = a.settings.birthday_mon;
    s["focus"] = a.settings.focus_min;
    s["sbreak"] = a.settings.short_break_min;
    s["lbreak"] = a.settings.long_break_min;
    s["tz_base"] = a.settings.tz.base_min;
    s["tz_dst"] = a.settings.tz.eu_dst;
    s["photo_s"] = a.settings.photo_interval_s;

    JsonObject p = d["pet"].to<JsonObject>();
    p["name"] = a.pet.name;
    p["xp"] = a.pet.xp;
    p["level"] = a.eco.level();
    p["title"] = level_title(a.eco.level());
    p["next_xp"] = xp_for_level(a.eco.level() + 1);
    p["cookies"] = a.pet.cookies;
    p["food"] = (int)a.pet.food;
    p["mood"] = (int)a.pet.mood;
    p["energy"] = (int)a.pet.energy;
    p["outfit"] = a.pet.outfit;
    p["owned"] = a.pet.owned;
    p["room"] = a.pet.room_items;
    p["badges"] = a.pet.badges;
    JsonArray items = d["items"].to<JsonArray>();
    for (auto &it : item_catalogue()) {
        JsonObject o = items.add<JsonObject>();
        o["id"] = it.id;
        o["name"] = it.name;
        o["kind"] = it.kind == ItemKind::Outfit ? "outfit" : "room";
        o["price"] = it.price;
        o["level"] = it.min_level;
        o["season"] = it.season;
    }
    JsonArray badges = d["badge_list"].to<JsonArray>();
    for (auto &b : badge_catalogue()) {
        JsonObject o = badges.add<JsonObject>();
        o["id"] = b.id;
        o["name"] = b.name;
        o["hint"] = b.hint;
    }
    JsonObject st = d["stats"].to<JsonObject>();
    st["tokens"] = a.stats.tokens_total;
    st["sessions"] = a.stats.sessions_total;
    st["streak"] = a.stats.streak;
    st["best"] = a.stats.best_streak;
    st["pomodoros"] = a.stats.pomodoros_total;
    st["todos"] = a.stats.todos_total;
    st["games"] = a.stats.games_total;
    st["today_tokens"] = a.stats.today.tokens;
    st["today_xp"] = a.stats.today.xp;

    JsonArray td = d["todos"].to<JsonArray>();
    for (auto &t : a.todos) {
        JsonObject o = td.add<JsonObject>();
        o["id"] = t.id;
        o["title"] = t.title;
        o["time"] = t.time;
        o["done"] = t.done;
    }
    JsonArray al = d["alarms"].to<JsonArray>();
    for (auto &x : a.alarms) {
        JsonObject o = al.add<JsonObject>();
        o["id"] = x.id;
        o["h"] = x.hour;
        o["m"] = x.min;
        o["days"] = x.days;
        o["on"] = x.enabled;
        o["label"] = x.label;
    }
    JsonObject sys = d["sys"].to<JsonObject>();
    sys["fw"] = a.sys.fw;
    sys["assets"] = a.sys.assets;
    sys["wifi"] = a.sys.wifi;
    sys["ssid"] = a.sys.ssid;
    sys["ip"] = a.sys.ip;
    sys["rssi"] = a.sys.rssi;
    sys["sd"] = a.sys.sd;
    sys["bridge"] = a.sys.bridge;
    sys["paired"] = !a.settings.pair_token.empty();
    sys["bridge_name"] = a.settings.bridge_name;
    sys["heap"] = a.sys.free_heap;
    sys["min_heap"] = a.sys.min_free_heap;
    sys["time_valid"] = a.sys.time_valid;
    sys["cal_ok"] = a.cal.ok;
    sys["cal_events"] = (int)a.cal.events.size();
    sys["weather_ok"] = a.weather.valid;
    JsonArray ph = d["photos"].to<JsonArray>();
    for (auto &f : hal::list_photos()) {
        size_t s2 = f.rfind('/');
        ph.add(f.substr(s2 + 1));
    }
}

void apply_settings(JsonObjectConst s) {
    App &a = *g_app;
    Settings &st = a.settings;
    if (s["brightness"].is<int>()) st.brightness = s["brightness"];
    if (s["volume"].is<int>()) st.volume = s["volume"];
    if (s["dnd"].is<bool>()) st.dnd = s["dnd"];
    if (s["auto_night"].is<bool>()) st.auto_night = s["auto_night"];
    if (s["night_from"].is<int>()) st.night_from = s["night_from"];
    if (s["night_to"].is<int>()) st.night_to = s["night_to"];
    if (s["carousel"].is<JsonArrayConst>()) {
        std::vector<ScreenId> c;
        for (int v : s["carousel"].as<JsonArrayConst>())
            if (v >= 0 && v < kScreenCount) c.push_back((ScreenId)v);
        if (!c.empty()) st.carousel = c;
    }
    if (s["city"].is<const char *>()) st.city = s["city"].as<const char *>();
    if (s["lat"].is<float>()) st.lat = s["lat"];
    if (s["lon"].is<float>()) st.lon = s["lon"];
    if (s["ics"].is<const char *>()) st.ics_url = s["ics"].as<const char *>();
    if (s["owner"].is<const char *>()) st.owner = s["owner"].as<const char *>();
    if (s["bday_d"].is<int>()) st.birthday_day = s["bday_d"];
    if (s["bday_m"].is<int>()) st.birthday_mon = s["bday_m"];
    if (s["focus"].is<int>()) st.focus_min = s["focus"];
    if (s["sbreak"].is<int>()) st.short_break_min = s["sbreak"];
    if (s["lbreak"].is<int>()) st.long_break_min = s["lbreak"];
    if (s["tz_base"].is<int>()) st.tz.base_min = s["tz_base"];
    if (s["tz_dst"].is<bool>()) st.tz.eu_dst = s["tz_dst"];
    if (s["photo_s"].is<int>()) st.photo_interval_s = s["photo_s"];
    if (s["name"].is<const char *>()) a.pet.name = s["name"].as<const char *>();
    g_settings_dirty = true;  // main loop re-applies brightness/carousel and refetches data
    a.saved_changed();
}

void on_ws(AsyncWebSocket *, AsyncWebSocketClient *c, AwsEventType type, void *arg, uint8_t *data, size_t len) {
    if (type == WS_EVT_CONNECT) {
        ClawdGuard g;
        g_authed[c->id()] = false;
    } else if (type == WS_EVT_DISCONNECT) {
        ClawdGuard g;
        bool was = g_authed[c->id()];
        g_authed.erase(c->id());
        bool any = false;
        for (auto &kv : g_authed) any |= kv.second;
        if (was && !any) g_app->on_link_state(false, false);
    } else if (type == WS_EVT_DATA) {
        auto *info = static_cast<AwsFrameInfo *>(arg);
        if (!info->final || info->index != 0 || info->len != len || info->opcode != WS_TEXT) return;
        std::string reply;
        LinkResult r;
        {
            ClawdGuard g;
            r = g_app->on_link(reinterpret_cast<const char *>(data), len, g_authed[c->id()], reply);
            if (r == LinkResult::Authed) {
                g_authed[c->id()] = true;
                g_app->on_link_state(true, false);
            }
        }
        if (!reply.empty()) c->text(reply.c_str());
        if (r == LinkResult::Rejected) c->close();
    }
}

}  // namespace

volatile bool g_settings_dirty = false;

void ws_broadcast(const std::string &json) {
    std::vector<uint32_t> ids;
    {
        ClawdGuard g;
        for (auto &kv : g_authed)
            if (kv.second) ids.push_back(kv.first);
    }
    for (uint32_t id : ids) ws.text(id, json.c_str());
}

namespace net {

void web_begin(App &app) {
    g_app = &app;
    g_key = web_key();
    ws.onEvent(on_ws);
    server.addHandler(&ws);

    server.on("/", HTTP_GET, [](AsyncWebServerRequest *r) {
        AsyncWebServerResponse *res = r->beginResponse(200, "text/html; charset=utf-8", (const uint8_t *)kWebIndex,
                                                       sizeof(kWebIndex) - 1);
        r->send(res);
    });
    // captive portal probes → the setup page
    for (const char *p : {"/generate_204", "/hotspot-detect.html", "/connecttest.txt", "/ncsi.txt", "/fwlink"})
        server.on(p, HTTP_GET, [](AsyncWebServerRequest *r) { r->redirect("http://192.168.4.1/?k=" + String(g_key.c_str())); });

    server.on("/api/state", HTTP_GET, [](AsyncWebServerRequest *r) {
        if (!authorized(r)) return deny(r);
        JsonDocument d;
        {
            ClawdGuard g;
            state_json(d);
        }
        send_json(r, d);
    });

    auto *settings = new AsyncCallbackJsonWebHandler("/api/settings", [](AsyncWebServerRequest *r, JsonVariant &j) {
        if (!authorized(r)) return deny(r);
        {
            ClawdGuard g;
            apply_settings(j.as<JsonObjectConst>());
        }
        ok(r);
    });
    server.addHandler(settings);

    server.addHandler(new AsyncCallbackJsonWebHandler("/api/todo", [](AsyncWebServerRequest *r, JsonVariant &j) {
        if (!authorized(r)) return deny(r);
        ClawdGuard g;
        const char *op = j["op"] | "add";
        uint16_t id = j["id"] | 0;
        if (!strcmp(op, "add")) g_app->todo_add(j["title"] | "", j["time"] | "");
        else if (!strcmp(op, "toggle")) g_app->todo_toggle(id);
        else if (!strcmp(op, "del")) g_app->todo_remove(id);
        ok(r);
    }));

    server.addHandler(new AsyncCallbackJsonWebHandler("/api/alarm", [](AsyncWebServerRequest *r, JsonVariant &j) {
        if (!authorized(r)) return deny(r);
        ClawdGuard g;
        const char *op = j["op"] | "add";
        if (!strcmp(op, "add")) {
            g_app->alarm_add(j["h"] | 7, j["m"] | 0, j["days"] | 0x1F);
        } else if (!strcmp(op, "del")) {
            g_app->alarm_remove(j["id"] | 0);
        } else if (!strcmp(op, "set")) {
            for (auto a : g_app->alarms)
                if (a.id == (j["id"] | 0)) {
                    a.hour = j["h"] | a.hour;
                    a.min = j["m"] | a.min;
                    a.days = j["days"] | a.days;
                    a.enabled = j["on"] | a.enabled;
                    a.label = j["label"] | a.label.c_str();
                    g_app->alarm_update(a);
                }
        }
        ok(r);
    }));

    server.addHandler(new AsyncCallbackJsonWebHandler("/api/pet", [](AsyncWebServerRequest *r, JsonVariant &j) {
        if (!authorized(r)) return deny(r);
        ClawdGuard g;
        const char *op = j["op"] | "";
        int id = j["id"] | -1;
        std::string why;
        bool done = true;
        if (!strcmp(op, "equip")) done = g_app->eco.equip(id);
        else if (!strcmp(op, "buy")) done = g_app->eco.buy(id, &why);
        g_app->saved_changed();
        JsonDocument d;
        d["ok"] = done;
        if (!why.empty()) d["why"] = why;
        send_json(r, d);
    }));

    server.addHandler(new AsyncCallbackJsonWebHandler("/api/wifi", [](AsyncWebServerRequest *r, JsonVariant &j) {
        if (!authorized(r)) return deny(r);
        std::string ssid = j["ssid"] | "", pass = j["pass"] | "";
        if (ssid.empty()) return r->send(400, "application/json", "{\"error\":\"ssid\"}");
        r->send(200, "application/json", "{\"ok\":true,\"next\":\"http://clawd.local/\"}");
        set_wifi(ssid, pass);
    }));
    server.on("/api/wifi/scan", HTTP_GET, [](AsyncWebServerRequest *r) {
        if (!authorized(r)) return deny(r);
        r->send(200, "application/json", wifi_scan_json().c_str());
    });

    server.addHandler(new AsyncCallbackJsonWebHandler("/api/system", [](AsyncWebServerRequest *r, JsonVariant &j) {
        if (!authorized(r)) return deny(r);
        const char *op = j["op"] | "";
        if (!strcmp(op, "pair")) {
            ClawdGuard g;
            g_app->open_pairing();
        } else if (!strcmp(op, "unpair")) {
            ClawdGuard g;
            g_app->settings.pair_token.clear();
            g_app->settings.bridge_name.clear();
            g_app->saved_changed();
        } else if (!strcmp(op, "refresh")) {
            refresh_data();
        } else if (!strcmp(op, "reboot")) {
            g_reboot_ms = millis() + 800;
        } else if (!strcmp(op, "reset")) {
            r->send(200, "application/json", "{\"ok\":true}");
            hal::factory_reset();
            return;
        } else if (!strcmp(op, "letter")) {
            std::string t = j["text"] | "";
            storage::write_file("/clawd/letter.txt", (const uint8_t *)t.data(), t.size());
        } else if (!strcmp(op, "first_run")) {
            ClawdGuard g;
            g_app->settings.first_run_done = false;
            g_app->saved_changed();
            g_reboot_ms = millis() + 800;
        }
        ok(r);
    }));

    // Photos: the phone resizes to 320×240 and 192×112 (thumbnail) JPEGs and
    // uploads raw bytes: POST /api/photo?name=abc.jpg (and abc_t.jpg).
    server.on(
        "/api/photo", HTTP_POST,
        [](AsyncWebServerRequest *r) {
            if (!authorized(r)) return deny(r);
            r->send(storage::sd_ok() ? 200 : 507, "application/json", storage::sd_ok() ? "{\"ok\":true}" : "{\"error\":\"sd\"}");
        },
        nullptr,
        [](AsyncWebServerRequest *r, uint8_t *data, size_t len, size_t index, size_t total) {
            if (!authorized(r) || !r->hasParam("name") || total > 200 * 1024) return;
            String name = r->getParam("name")->value();
            name.replace("/", "_");
            name.replace("..", "_");
            String path = "/clawd/photos/" + name;
            static File f;
            if (index == 0) f = SD.open(path, FILE_WRITE);
            if (f) f.write(data, len);
            if (index + len == total && f) f.close();
        });
    server.addHandler(new AsyncCallbackJsonWebHandler("/api/photo/del", [](AsyncWebServerRequest *r, JsonVariant &j) {
        if (!authorized(r)) return deny(r);
        String name = j["name"] | "";
        name.replace("/", "_");
        String base = name.endsWith(".jpg") ? name.substring(0, name.length() - 4) : name;
        storage::remove_file(("/clawd/photos/" + base + ".jpg").c_str());
        storage::remove_file(("/clawd/photos/" + base + "_t.jpg").c_str());
        ok(r);
    }));
    server.on("/photo", HTTP_GET, [](AsyncWebServerRequest *r) {
        if (!authorized(r) || !r->hasParam("name")) return deny(r);
        String name = r->getParam("name")->value();
        name.replace("/", "_");
        r->send(SD, "/clawd/photos/" + name, "image/jpeg");
    });

    // OTA (D-48): POST /update, multipart "firmware" — from the web app or the bridge.
    server.on(
        "/update", HTTP_POST,
        [](AsyncWebServerRequest *r) {
            if (!authorized(r)) return deny(r);
            bool okk = !Update.hasError();
            r->send(okk ? 200 : 500, "application/json", okk ? "{\"ok\":true}" : "{\"error\":\"update\"}");
            if (okk) g_reboot_ms = millis() + 1000;
        },
        [](AsyncWebServerRequest *r, const String &, size_t index, uint8_t *data, size_t len, bool final) {
            if (!authorized(r)) return;
            if (index == 0) {
                {
                    ClawdGuard g;
                    g_app->toasts.push_back("Оновлення прошивки…");
                    g_app->touch();
                }
                Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH);
            }
            if (Update.isRunning()) Update.write(data, len);
            if (final) Update.end(true);
        });

    server.onNotFound([](AsyncWebServerRequest *r) {
        // captive portal: everything else goes to the app
        if (WiFi.getMode() & WIFI_AP) return r->redirect("http://192.168.4.1/?k=" + String(g_key.c_str()));
        r->send(404, "text/plain", "not found");
    });
    DefaultHeaders::Instance().addHeader("Cache-Control", "no-store");
    server.begin();
}

void web_loop() {
    ws.cleanupClients(3);
    if (g_reboot_ms && (int32_t)(millis() - g_reboot_ms) >= 0) hal::reboot();
}

}  // namespace net
