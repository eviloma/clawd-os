// Background task: Open-Meteo weather (every 20 min) and ICS calendar
// (every 15 min). Network I/O runs outside the state lock; results are
// swapped in under the lock.
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include "core/parsers.h"
#include "net.h"

using namespace clawd;

namespace {
App *g_app = nullptr;
volatile bool g_refresh = true;
uint32_t g_last_weather = 0, g_last_cal = 0;

bool get_weather(float lat, float lon, Weather &out, int64_t now) {
    char url[384];
    snprintf(url, sizeof url,
             "http://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f"
             "&current=temperature_2m,apparent_temperature,weather_code,wind_speed_10m,is_day"
             "&hourly=temperature_2m,weather_code&daily=temperature_2m_max,temperature_2m_min,sunrise,sunset"
             "&timezone=auto&timeformat=unixtime&forecast_days=2",
             lat, lon);
    HTTPClient http;
    http.setTimeout(10000);
    if (!http.begin(url)) return false;
    int code = http.GET();
    bool ok = false;
    if (code == 200) {
        String body = http.getString();
        ok = parse_open_meteo(body.c_str(), body.length(), now, out);
    }
    http.end();
    return ok;
}

bool get_calendar(std::string url, int64_t now, const TzRule &tz, std::vector<CalEvent> &out) {
    if (url.compare(0, 9, "webcal://") == 0) url = "https://" + url.substr(9);
    bool https = url.compare(0, 8, "https://") == 0;
    WiFiClientSecure secure;
    WiFiClient plain;
    HTTPClient http;
    http.setTimeout(15000);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    bool begun;
    if (https) {
        secure.setInsecure();  // calendars are fetched read-only; no CA bundle in flash
        begun = http.begin(secure, url.c_str());
    } else {
        begun = http.begin(plain, url.c_str());
    }
    if (!begun) return false;
    int code = http.GET();
    if (code != 200) {
        http.end();
        return false;
    }
    IcsParser p(now - 3600, now + 2 * 86400, tz, 16);
    WiFiClient *s = http.getStreamPtr();
    uint8_t buf[512];
    int remaining = http.getSize();  // -1 for chunked
    uint32_t deadline = millis() + 30000;
    while (http.connected() && (remaining > 0 || remaining == -1) && millis() < deadline) {
        size_t avail = s->available();
        if (!avail) {
            delay(5);
            continue;
        }
        int n = s->readBytes(buf, avail > sizeof buf ? sizeof buf : avail);
        if (n <= 0) break;
        p.feed(reinterpret_cast<const char *>(buf), n);
        if (remaining > 0) remaining -= n;
    }
    http.end();
    p.finish();
    out = p.events();
    return true;
}

void task(void *) {
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(2000));
        if (!WiFi.isConnected() || !net::time_synced()) continue;
        uint32_t now_ms = millis();
        bool force = g_refresh;
        g_refresh = false;
        float lat, lon;
        std::string ics;
        TzRule tz;
        int64_t now;
        {
            ClawdGuard g;
            lat = g_app->settings.lat;
            lon = g_app->settings.lon;
            ics = g_app->settings.ics_url;
            tz = g_app->settings.tz;
            now = g_app->now;
        }
        if (force || !g_last_weather || now_ms - g_last_weather > 20 * 60 * 1000) {
            Weather w;
            bool ok = get_weather(lat, lon, w, now);
            g_last_weather = now_ms;
            if (ok) {
                ClawdGuard g;
                g_app->weather = w;
                g_app->touch();
            }
        }
        if (!ics.empty() && (force || !g_last_cal || now_ms - g_last_cal > 15 * 60 * 1000)) {
            std::vector<CalEvent> ev;
            bool ok = get_calendar(ics, now, tz, ev);
            g_last_cal = now_ms;
            ClawdGuard g;
            g_app->cal.ok = ok;
            if (ok) {
                g_app->cal.events = ev;
                g_app->cal.at = now;
            }
            g_app->touch();
        }
    }
}
}  // namespace

namespace net {
void fetch_begin(App &app) {
    g_app = &app;
    // TLS needs a deep stack
    xTaskCreatePinnedToCore(task, "fetch", 12 * 1024, nullptr, 1, nullptr, 0);
}
void refresh_data() { g_refresh = true; }
}  // namespace net
