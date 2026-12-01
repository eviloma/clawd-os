// ESP32-2432S028R ("Cheap Yellow Display") pins — docs/hardware.md.
// Typical revision with ILI9341; verify against the actual board.
#pragma once

namespace board {
// display (HSPI)
constexpr int TFT_SCLK = 14, TFT_MOSI = 13, TFT_MISO = 12, TFT_CS = 15, TFT_DC = 2, TFT_BL = 21;
// touch XPT2046 (own pins → software SPI)
constexpr int TOUCH_SCLK = 25, TOUCH_MOSI = 32, TOUCH_MISO = 39, TOUCH_CS = 33, TOUCH_IRQ = 36;
// microSD (VSPI)
constexpr int SD_SCLK = 18, SD_MISO = 19, SD_MOSI = 23, SD_CS = 5;
// RGB LED, active low
constexpr int LED_R = 4, LED_G = 16, LED_B = 17;
constexpr int LDR = 34;      // light sensor (ADC1)
// GPIO26 (DAC, "SPEAK" connector) is unused: no speaker in the case (D-63)
}  // namespace board

// LEDC channels (backlight uses 7 inside LovyanGFX)
namespace ledc_ch {
constexpr int LED_R = 1, LED_G = 2, LED_B = 3;
}
