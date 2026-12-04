#include "net.h"
#include <Arduino.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_random.h>
#include <time.h>

namespace {
clawd::App *g_app = nullptr;
DNSServer dns;
bool g_dns = false, g_mdns = false, g_ntp = false;
std::string g_ssid, g_pass;
uint32_t g_sta_started = 0, g_last_retry = 0;
enum class WState { Idle, Connecting, Connected, ApOnly } g_state = WState::Idle;

// ---- USB serial link (same JSON messages, one per line)
std::string g_line;
bool g_serial_authed = false;
volatile bool g_selftest = false;  // "#selftest" line on the USB serial (tools/device-test.py)
uint32_t g_serial_seen = 0;

void start_ap() {
    if (WiFi.getMode() & WIFI_AP) return;
    WiFi.mode(WIFI_AP_STA);  // STA is needed for the network scan even before any Wi-Fi is set
    WiFi.softAP("Clawd-setup");
    dns.start(53, "*", WiFi.softAPIP());
    g_dns = true;
}

void stop_ap() {
    if (!(WiFi.getMode() & WIFI_AP)) return;
    if (g_dns) dns.stop();
    g_dns = false;
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
}

void start_sta() {
    if (g_ssid.empty()) return;
    WiFi.mode((WiFi.getMode() & WIFI_AP) ? WIFI_AP_STA : WIFI_STA);
    WiFi.setHostname("clawd");
    WiFi.begin(g_ssid.c_str(), g_pass.c_str());
    g_sta_started = millis();
    g_state = WState::Connecting;
}

void on_connected() {
    g_state = WState::Connected;
    if (!g_mdns) {
        g_mdns = MDNS.begin("clawd");
        if (g_mdns) {
            MDNS.addService("http", "tcp", 80);
            MDNS.addService("clawd", "tcp", 80);
        }
    }
    if (!g_ntp) {
        configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
        g_ntp = true;
    }
    stop_ap();
    net::refresh_data();
}

void serial_loop() {
    while (Serial.available()) {
        char c = (char)Serial.read();
        if (c == '\r') continue;
        if (c != '\n') {
            if (g_line.size() < 4096) g_line += c;
            continue;
        }
        if (g_line == "#selftest") g_selftest = true;
        // "#net": address and key of clawd.local for tools/ota.py (USB = physical access)
        if (g_line == "#net")
            Serial.printf("# net %s %s\n", WiFi.isConnected() ? WiFi.localIP().toString().c_str() : "-", net::web_key().c_str());
        if (!g_line.empty() && g_line[0] == '{') {
            std::string reply;
            clawd::LinkResult r;
            {
                ClawdGuard g;
                r = g_app->on_link(g_line.c_str(), g_line.size(), g_serial_authed, reply);
                if (r == clawd::LinkResult::Authed) {
                    g_serial_authed = true;
                    g_app->on_link_state(true, true);
                } else if (r == clawd::LinkResult::Rejected) {
                    g_serial_authed = false;
                }
            }
            g_serial_seen = millis();
            if (!reply.empty()) Serial.println(reply.c_str());
        }
        g_line.clear();
    }
    // the bridge pings every 15 s; consider the USB link gone after 45 s
    if (g_serial_authed && millis() - g_serial_seen > 45000) {
        g_serial_authed = false;
        ClawdGuard g;
        g_app->on_link_state(false, true);
    }
}
}  // namespace

namespace net {

void begin(clawd::App &app) {
    g_app = &app;
#ifdef CLAWD_QEMU
    // QEMU has no Wi-Fi radio: only the USB-serial link runs (tools/qemu-test.mjs).
    g_state = WState::Idle;
    return;
#endif
    Preferences p;
    p.begin("wifi", true);
    g_ssid = p.getString("ssid", "").c_str();
    g_pass = p.getString("pass", "").c_str();
    p.end();
    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);
    // Mains-powered over USB: no modem sleep. With it the board dropped off the
    // network now and then (bridge: "device disconnected", back in ~10 s).
    WiFi.setSleep(false);
    // why the link drops, for the serial log (tools/device-test.py, worklog 55)
    WiFi.onEvent(
        [](arduino_event_id_t, arduino_event_info_t info) {
            Serial.printf("# wifi: disconnected, reason %d, uptime %lu s\n", (int)info.wifi_sta_disconnected.reason,
                          (unsigned long)(millis() / 1000));
        },
        ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t) { Serial.println("# wifi: got ip"); },
                 ARDUINO_EVENT_WIFI_STA_GOT_IP);
    if (g_ssid.empty()) {
        start_ap();
        g_state = WState::ApOnly;
    } else {
        start_sta();
    }
    web_begin(app);
    fetch_begin(app);
}

void loop() {
#ifdef CLAWD_QEMU
    serial_loop();
    return;
#endif
    if (g_dns) dns.processNextRequest();
    bool up = WiFi.isConnected();
    switch (g_state) {
        case WState::Connecting:
            if (up) on_connected();
            else if (millis() - g_sta_started > 20000) {
                start_ap();  // keep trying STA in the background
                g_state = WState::ApOnly;
                g_last_retry = millis();
            }
            break;
        case WState::Connected:
            if (!up && millis() - g_last_retry > 30000) {
                g_last_retry = millis();
                WiFi.reconnect();
            }
            break;
        case WState::ApOnly:
            if (up) on_connected();
            else if (!g_ssid.empty() && millis() - g_last_retry > 60000) {
                g_last_retry = millis();
                WiFi.begin(g_ssid.c_str(), g_pass.c_str());
            }
            break;
        default:
            break;
    }
    {
        ClawdGuard g;
        auto &s = g_app->sys;
        s.wifi = up;
        s.ap_mode = (WiFi.getMode() & WIFI_AP) != 0;
        s.rssi = up ? WiFi.RSSI() : 0;
        if (up) {
            s.ip = WiFi.localIP().toString().c_str();
            s.ssid = WiFi.SSID().c_str();
        } else if (s.ap_mode) {
            s.ip = WiFi.softAPIP().toString().c_str();
        }
    }
    serial_loop();
    web_loop();
}

void send(const std::string &json) {
    ws_broadcast(json);
    if (g_serial_authed) Serial.println(json.c_str());
}

bool time_synced() { return time(nullptr) > 1700000000; }
int64_t utc_now() { return (int64_t)time(nullptr); }

void set_wifi(const std::string &ssid, const std::string &pass) {
    Preferences p;
    p.begin("wifi", false);
    p.putString("ssid", ssid.c_str());
    p.putString("pass", pass.c_str());
    p.end();
    g_ssid = ssid;
    g_pass = pass;
    WiFi.disconnect(false, false);
    start_sta();
}

// Non-blocking: the first call starts an async scan and answers {"scanning":true};
// the page polls until the list is ready (a blocking scan stalls the web server).
std::string wifi_scan_json() {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return "{\"scanning\":true}";
    if (n < 0) {
        WiFi.scanNetworks(true, false);
        return "{\"scanning\":true}";
    }
    std::string out = "[";
    for (int i = 0; i < n && i < 20; i++) {
        if (i) out += ",";
        std::string ss = WiFi.SSID(i).c_str();
        std::string esc;
        for (char c : ss) {
            if (c == '"' || c == '\\') esc += '\\';
            esc += c;
        }
        out += "{\"ssid\":\"" + esc + "\",\"rssi\":" + std::to_string(WiFi.RSSI(i)) +
               ",\"open\":" + (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false") + "}";
    }
    WiFi.scanDelete();
    return out + "]";
}

bool take_selftest() {
    bool v = g_selftest;
    g_selftest = false;
    return v;
}

std::string web_key() {
    Preferences p;
    p.begin("clawd", false);
    String k = p.getString("webkey", "");
    if (k.isEmpty()) {
        static const char a[] = "abcdefghjkmnpqrstuvwxyz23456789";
        for (int i = 0; i < 8; i++) k += a[esp_random() % (sizeof a - 1)];
        p.putString("webkey", k);
    }
    p.end();
    return k.c_str();
}

std::string setup_url() {
    bool ap = (WiFi.getMode() & WIFI_AP) && !WiFi.isConnected();
    std::string host = ap ? "192.168.4.1" : "clawd.local";
    return "http://" + host + "/?k=" + web_key();
}

}  // namespace net
