#pragma once
#include <stdint.h>
#include <string>
#include <vector>

namespace sim {
struct HalLog {
    uint8_t backlight = 0, volume = 0, light = 80;
    uint32_t led = 0;
    int reboots = 0, resets = 0, calibrations = 0, saves = 0;
    std::vector<uint16_t> beeps;
    std::vector<std::string> photos;
    std::string letter;
};
extern HalLog hal_log;
}  // namespace sim
