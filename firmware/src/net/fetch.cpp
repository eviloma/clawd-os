// Background task: Open-Meteo weather (every 20 min), ICS calendar (every
// 15 min) and exchange rates (D-68: NBU week + CoinGecko hourly, 3 HTTPS requests). Network I/O runs outside the state lock; results are
// swapped in under the lock.
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include "core/clock.h"
#include "core/extras.h"
#include "core/parsers.h"
#include "net.h"

using namespace clawd;

namespace {
App *g_app = nullptr;
volatile bool g_refresh = true;
uint32_t g_last_weather = 0, g_last_cal = 0, g_last_rates = 0;

// A TLS session takes ~40 KB. LVGL allocates from the same heap and crashes on
// a failed malloc, so HTTPS waits for the next round when the heap is short
// instead of starving the UI (seen on the board with the SD card mounted).
bool tls_room() {
    uint32_t free_b = ESP.getFreeHeap(), largest = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    Serial.printf("# https heap %u largest %u\n", free_b, (unsigned)largest);
    if (free_b >= 80000 && largest >= 36000) return true;
    Serial.println("# https skipped: low memory");
    return false;
}

// Small HTTPS GET into a String (the rates APIs answer with a few hundred bytes).
bool https_get(const char *url, String &body) {
    if (!tls_room()) return false;
    WiFiClientSecure secure;
    secure.setInsecure();  // public read-only data; no CA bundle in flash
    HTTPClient http;
    http.setTimeout(10000);
    if (!http.begin(secure, url)) return false;
    http.addHeader("Accept", "application/json");
    int code = http.GET();
    bool ok = code == 200;
    if (ok) body = http.getString();
    http.end();
    if (!ok || body.length() >= 16 * 1024)
        Serial.printf("# https %d, %u B: %s\n", code, (unsigned)body.length(), url);
    return ok && body.length() < 16 * 1024;
}

// One NBU request per currency: the week up to today (oldest first).
bool nbu_week(Rate &x, int64_t now, const TzRule &tz) {
    DateTime a = to_local(now - 6 * 86400, tz), b = to_local(now, tz);
    char url[200];
    snprintf(url, sizeof url,
             "https://bank.gov.ua/NBU_Exchange/exchange_site?start=%04d%02d%02d&end=%04d%02d%02d&valcode=%s"
             "&sort=exchangedate&order=asc&json",
             a.year, a.mon, a.day, b.year, b.mon, b.day, x.code.c_str());
    String body;
    Rate t = x;
    if (!https_get(url, body)) return false;
    if (!parse_nbu_week(body.c_str(), body.length(), t)) {
        Serial.printf("# nbu parse failed, %u B: %.80s\n", (unsigned)body.length(), body.c_str());
        return false;
    }
    x = t;
    return true;
}

// Updates USD/EUR (NBU) and BTC (CoinGecko) in `r`: three HTTPS requests in all.
bool get_rates(Rates &r, int64_t now, const TzRule &tz) {
    bool any = false;
    for (int i = 0; i < 2; i++) any |= nbu_week(r.items[i], now, tz);
    String body;
    if (https_get("https://api.coingecko.com/api/v3/coins/bitcoin/market_chart?vs_currency=usd&days=7&interval=daily",
                  body) &&
        parse_coingecko_week(body.c_str(), body.length(), r.items[2])) {
        r.items[2].valid = true;
        any = true;
    }
    return any;
}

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
    if (https && !tls_room()) return false;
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
        if (force || !g_last_rates || now_ms - g_last_rates > 60 * 60 * 1000) {
            Rates r;
            {
                ClawdGuard g;
                r = g_app->rates;
            }
            bool ok = get_rates(r, now, tz);
            bool all = r.items[0].valid && r.items[1].valid && r.items[2].valid;
            // a skipped (low memory) or failed request is retried in 2 min, not in an hour
            g_last_rates = all ? now_ms : now_ms - 58 * 60 * 1000;
            if (ok) {
                ClawdGuard g;
                g_app->rates = r;
                g_app->rates.at = now;
                g_app->touch();
            }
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
