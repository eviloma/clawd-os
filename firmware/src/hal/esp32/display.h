// LovyanGFX panel + touch and the LVGL display / input glue.
#pragma once
#include <stdint.h>

namespace display {
void begin();                      // panel, backlight, LVGL display + touch input
void set_brightness(uint8_t pct);  // 0..100
// Touch calibration: 8 raw values as returned by LovyanGFX calibrateTouch().
void apply_calibration(const uint16_t cal[8]);
bool run_calibration(uint16_t out[8]);  // blocking, draws its own UI
bool touched_recently(uint32_t ms);
void set_touch_hook(void (*hook)());
}  // namespace display
