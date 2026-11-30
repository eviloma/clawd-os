# firmware/ — прошивка Clawd OS (план)

Стек: PlatformIO + Arduino core для ESP32 + LVGL 9 + LovyanGFX (D-40). Плата і піни: [docs/hardware.md](../docs/hardware.md). Архітектура і модулі: [docs/architecture.md](../docs/architecture.md#2-прошивка-firmware).

Коду ще немає. Перші кроки:
1. `platformio.ini` для ESP32-2432S028R, таблиця розділів з двома OTA-розділами і LittleFS.
2. LovyanGFX: дисплей + тач XPT2046, калібрування.
3. LVGL 9 з частковими буферами, базовий кириличний шрифт Nunito.
4. Карусель з двома порожніми екранами і кнопкою списку — перевірка жестів на резистивному тачі.
5. SD-драйвер для LVGL і перший спрайт Clawd з картки.

`ui/` і `state/` пишуться без залежностей від Arduino, щоб збиратися в [simulator/](../simulator/README.md).
