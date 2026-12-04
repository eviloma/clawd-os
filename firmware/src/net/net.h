// Networking on the device: Wi-Fi (STA + "Clawd-setup" AP with captive
// portal), mDNS clawd.local, NTP, HTTP API + web app, WebSocket /ws and USB
// serial links to the PC bridge (docs/protocol.md), weather/ICS fetching.
#pragma once
#include <stdint.h>
#include <string>
#include "core/app.h"

// Global state lock (main loop, async web task and fetch task share App).
void clawd_lock();
void clawd_unlock();
void ws_broadcast(const std::string &json);  // web.cpp
extern volatile bool g_settings_dirty;       // set by the web API, handled by the main loop
struct ClawdGuard {
    ClawdGuard() { clawd_lock(); }
    ~ClawdGuard() { clawd_unlock(); }
};

namespace net {
void begin(clawd::App &app);
void loop();                           // main loop, outside the lock
void send(const std::string &json);    // to authenticated bridge connections
bool time_synced();
int64_t utc_now();
void set_wifi(const std::string &ssid, const std::string &pass);
std::string wifi_scan_json();
void refresh_data();                   // fetch weather + calendar now
bool take_selftest();                  // "#selftest" arrived on the USB serial
std::string web_key();                 // key for clawd.local (QR on the device)
std::string setup_url();               // http://clawd.local/?k=…
// internal
void web_begin(clawd::App &app);
void web_loop();
void fetch_begin(clawd::App &app);
}  // namespace net
