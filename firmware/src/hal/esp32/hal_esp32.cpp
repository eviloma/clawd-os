// Device implementation of hal:: (LED, sound, light sensor, photos, letter…).
#include <Arduino.h>
#include <Preferences.h>
#include <SD.h>
#include <WiFi.h>
#include <algorithm>
#include "board.h"
#include "display.h"
#include "hal/hal.h"
#include "net/net.h"
#include "storage.h"

void request_touch_calibration();  // main.cpp

namespace {
uint8_t g_volume = 50;
uint32_t g_beep_end = 0;
bool g_save_requested = false;
bool g_ledc_ready = false;
std::vector<uint16_t> g_melody;
size_t g_melody_pos = 0;

void ledc_init() {
    if (g_ledc_ready) return;
    g_ledc_ready = true;
    ledcSetup(ledc_ch::SPEAKER, 2000, 8);
    ledcAttachPin(board::SPEAKER, ledc_ch::SPEAKER);
    ledcWrite(ledc_ch::SPEAKER, 0);
    const int pins[] = {board::LED_R, board::LED_G, board::LED_B};
    const int chs[] = {ledc_ch::LED_R, ledc_ch::LED_G, ledc_ch::LED_B};
    for (int i = 0; i < 3; i++) {
        ledcSetup(chs[i], 5000, 8);
        ledcAttachPin(pins[i], chs[i]);
        ledcWrite(chs[i], 255);  // active low: off
    }
}
}  // namespace

namespace hal {

void set_backlight(uint8_t pct) { display::set_brightness(pct); }

void set_volume(uint8_t pct) { g_volume = pct > 100 ? 100 : pct; }

void beep(uint16_t freq, uint16_t ms) {
    ledc_init();
    if (g_volume == 0 || freq == 0) return;
    ledcWriteTone(ledc_ch::SPEAKER, freq);
    // duty controls loudness on this tiny amp: 1..128
    ledcWrite(ledc_ch::SPEAKER, 1 + g_volume * 127 / 100);
    g_beep_end = millis() + ms;
}

// called from the main loop
void service() {
    if (g_beep_end && (int32_t)(millis() - g_beep_end) >= 0) {
        ledcWrite(ledc_ch::SPEAKER, 0);
        g_beep_end = 0;
        if (g_melody_pos + 1 < g_melody.size()) {
            uint16_t f = g_melody[g_melody_pos], d = g_melody[g_melody_pos + 1];
            g_melody_pos += 2;
            if (f) beep(f, d);
            else g_beep_end = millis() + d;
        } else {
            g_melody.clear();
            g_melody_pos = 0;
        }
    }
}

void led(uint8_t r, uint8_t g, uint8_t b) {
    ledc_init();
    ledcWrite(ledc_ch::LED_R, 255 - r);
    ledcWrite(ledc_ch::LED_G, 255 - g);
    ledcWrite(ledc_ch::LED_B, 255 - b);
}

void reboot() {
    delay(200);
    ESP.restart();
}

void factory_reset() {
    storage::wipe_state();
    Preferences p;
    p.begin("wifi", false);
    p.clear();
    p.end();
    WiFi.disconnect(true, true);
    reboot();
}

void start_touch_calibration() { ::request_touch_calibration(); }

void request_save() { g_save_requested = true; }

bool take_save_request() {
    bool r = g_save_requested;
    g_save_requested = false;
    return r;
}

std::vector<std::string> list_photos() {
    std::vector<std::string> out;
    if (!storage::sd_ok()) return out;
    File dir = SD.open("/clawd/photos");
    if (!dir) return out;
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
        std::string n = f.name();
        // full-size photos only; thumbnails end with _t.jpg
        if (n.size() > 4 && n.compare(n.size() - 4, 4, ".jpg") == 0 &&
            !(n.size() > 6 && n.compare(n.size() - 6, 6, "_t.jpg") == 0)) {
            size_t slash = n.rfind('/');
            out.push_back("S:/clawd/photos/" + (slash == std::string::npos ? n : n.substr(slash + 1)));
        }
        f.close();
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::string read_letter() { return storage::read_text("/clawd/letter.txt", 1200); }

std::string wifi_ssid() { return WiFi.isConnected() ? std::string(WiFi.SSID().c_str()) : std::string(); }
std::string ip_address() {
    if (WiFi.isConnected()) return WiFi.localIP().toString().c_str();
    if (WiFi.getMode() & WIFI_AP) return WiFi.softAPIP().toString().c_str();
    return "";
}
std::string ap_ssid() { return "Clawd-setup"; }
std::string setup_url() { return net::setup_url(); }

void melody(const uint16_t *pairs, int n) {
    g_melody.assign(pairs, pairs + n * 2);
    g_melody_pos = 0;
    g_beep_end = millis();  // start on the next service() call
}

uint8_t light_level() {
    // CYD LDR: higher ADC reading = darker (verify on hardware). Smooth a bit.
#ifdef CLAWD_QEMU
    return 80;  // the emulator has no ADC (analogRead would hang)
#endif
    static float avg = -1;
    int raw = analogRead(board::LDR);
    if (avg < 0) avg = raw;
    avg = avg * 0.9f + raw * 0.1f;
    int lvl = 100 - (int)(avg * 100 / 1500);
    return (uint8_t)(lvl < 0 ? 0 : lvl > 100 ? 100 : lvl);
}

}  // namespace hal
