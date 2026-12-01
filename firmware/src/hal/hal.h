// Platform services used by the UI. Implemented in hal/esp32/ (device) and
// sim/hal_sim.cpp (simulator).
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

namespace hal {

void set_backlight(uint8_t pct);           // 0..100, applied immediately
void set_volume(uint8_t pct);
void beep(uint16_t freq, uint16_t ms);     // short UI sound (respects volume / DND in caller)
void led(uint8_t r, uint8_t g, uint8_t b); // RGB LED, 0..255
void reboot();
void factory_reset();                      // wipes state + Wi-Fi credentials
void start_touch_calibration();
void request_save();                       // persist state soon (debounced)

// Photos for the frame (D-26): paths usable by lv_image ("S:/clawd/photos/a.jpg").
std::vector<std::string> list_photos();
// Letter from the Secret Santa (first run, D-15). Empty if missing.
std::string read_letter();

// Network info for settings / first run.
std::string wifi_ssid();
std::string ip_address();
std::string ap_ssid();                     // "Clawd-setup"
std::string setup_url();                   // http://clawd.local/?k=<web key> (QR in settings)
// Short melody: pairs of (frequency Hz, duration ms); 0 Hz = pause.
void melody(const uint16_t *pairs, int n_pairs);
uint8_t light_level();                     // 0..100 from LDR (100 = bright)

}  // namespace hal
