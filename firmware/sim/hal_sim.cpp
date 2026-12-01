// Simulator implementation of hal:: — records calls so scenarios can check them.
#include <stdio.h>
#include <string>
#include <vector>
#include "hal/hal.h"
#include "sim.h"

namespace sim {
HalLog hal_log;
}

namespace hal {

void set_backlight(uint8_t pct) { sim::hal_log.backlight = pct; }
void set_volume(uint8_t pct) { sim::hal_log.volume = pct; }
void beep(uint16_t freq, uint16_t ms) {
    (void)ms;
    sim::hal_log.beeps.push_back(freq);
}
void led(uint8_t r, uint8_t g, uint8_t b) { sim::hal_log.led = (r << 16) | (g << 8) | b; }
void reboot() { sim::hal_log.reboots++; }
void factory_reset() { sim::hal_log.resets++; }
void start_touch_calibration() { sim::hal_log.calibrations++; }
void request_save() { sim::hal_log.saves++; }
std::vector<std::string> list_photos() { return sim::hal_log.photos; }
std::string read_letter() { return sim::hal_log.letter; }
std::string wifi_ssid() { return "HomeNet"; }
std::string ip_address() { return "192.168.1.42"; }
std::string ap_ssid() { return "Clawd-setup"; }
std::string setup_url() { return "http://clawd.local/?k=demo1234"; }
void melody(const uint16_t *pairs, int n) {
    for (int i = 0; i < n; i++) sim::hal_log.beeps.push_back(pairs[i * 2]);
}
uint8_t light_level() { return sim::hal_log.light; }

}  // namespace hal
