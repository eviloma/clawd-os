# Third-party notices

Clawd OS is MIT-licensed (see [LICENSE](LICENSE)). The firmware image links the
components below; their licenses apply to those parts. Versions are pinned in
`firmware/platformio.ini`; the license texts ship with each library (PlatformIO
downloads them into `firmware/.pio/libdeps/`).

| Component | Version | License | Source |
|---|---|---|---|
| LVGL | 9.2.2 | MIT | https://github.com/lvgl/lvgl |
| LovyanGFX | 1.2.0 | FreeBSD (BSD-2-Clause) | https://github.com/lovyan03/LovyanGFX |
| ArduinoJson | 7.2.1 | MIT | https://github.com/bblanchon/ArduinoJson |
| ESPAsyncWebServer (mathieucarbou) | 3.3.23 | LGPL-3.0 | https://github.com/mathieucarbou/ESPAsyncWebServer |
| AsyncTCP (mathieucarbou) | 3.3.2 | LGPL-3.0 | https://github.com/mathieucarbou/AsyncTCP |
| Arduino core for ESP32 (espressif32 platform 6.9.0) | 2.0.17 | LGPL-2.1 / Apache-2.0 (ESP-IDF) | https://github.com/espressif/arduino-esp32 |
| Unity (unit tests only, not in the firmware) | 2.6.1 | MIT | https://github.com/ThrowTheSwitch/Unity |
| Nunito font | — | SIL OFL 1.1 | https://github.com/googlefonts/nunito |
| Caveat font | — | SIL OFL 1.1 | https://github.com/googlefonts/caveat |

**Fonts.** `firmware/src/ui/fonts/clawd_*.c` are bitmap subsets generated from
Nunito and Caveat (`tools/fonts`); the OFL text is in
[firmware/src/ui/fonts/OFL.txt](firmware/src/ui/fonts/OFL.txt).

**LGPL-3.0 libraries.** ESPAsyncWebServer and AsyncTCP are used unmodified. The
complete source of Clawd OS and the exact library versions are in this
repository, so anyone can rebuild the firmware with a modified version of these
libraries (`pio run -e cyd`) and install it over Wi-Fi (`clawd.local` → System)
or USB.

**Build/test tools** (not shipped in the firmware): PlatformIO, TypeScript,
jsdom, lv_font_conv, Fontsource packages — under their own licenses.

The PC bridge (`bridge/`, npm `@eviloma/clawd-bridge`) has no runtime
dependencies.
