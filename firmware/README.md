# firmware/ — прошивка Clawd OS

ESP32-2432S028R (CYD, ILI9341 320×240, тач XPT2046). Стек: PlatformIO + Arduino core + LVGL 9.2 + LovyanGFX (D-40). Плата і піни: [docs/hardware.md](../docs/hardware.md), архітектура: [docs/architecture.md](../docs/architecture.md), протокол з мостом: [docs/protocol.md](../docs/protocol.md).

## Структура

```
firmware/
  platformio.ini      середовища: cyd (пристрій), sim (симулятор), test (unit-тести)
  partitions.csv      2 × 1.875 МБ OTA + 128 КБ LittleFS + coredump (D-54)
  include/lv_conf.h   конфіг LVGL (спільний для пристрою і симулятора)
  src/core/           логіка без Arduino/LVGL: час і пояси, економіка Clawd, помодоро, ліміти,
                      сезони і свята, ICS, Open-Meteo, протокол моста, збереження
  src/ui/             LVGL: тема і шрифти, Clawd, кімната, оболонка (карусель, оверлеї, нічний
                      режим), усі екрани (screens_*.cpp), реєстр застосунків
  src/ui/fonts/       Nunito 12/14/16/20/30/54 і Caveat 20 з кирилицею (tools/fonts)
  src/hal/hal.h       сервіси платформи для UI; src/hal/esp32/ — реалізація на пристрої
  src/net/            Wi-Fi, mDNS, NTP, HTTP API + веб-застосунок, WebSocket, USB-serial, OTA,
                      погода і календар у фоні
  src/main.cpp        точка входу пристрою
  web/index.html      веб-застосунок clawd.local (пакується в src/net/web_index.h)
  sim/                headless-симулятор: справжній UI + core на ПК, сценарій дій, PNG-скриншоти
  test/test_core/     unit-тести core (Unity)
```

## Інструменти

- [PlatformIO Core](https://platformio.org/install/cli) (`pio`).
- Для `sim` і `test` — компілятор C++ для ПК (на Windows — MinGW-w64, напр. winlibs GCC 14).
- Node.js 18+ — лише для перегенерації шрифтів (`tools/fonts`) і веб-сторінки (`tools/web/build.mjs`).

Усе разом: `bash tools/check.sh` (з кореня репозиторію) — тести, симулятор, веб, збірка під ESP32.

## Збирання і прошивка

```bash
cd firmware
pio run -e cyd                 # зібрати
pio run -e cyd -t upload       # прошити по USB
pio device monitor             # лог (рядки з "#" — службові, JSON — протокол моста)
```

Ревізії плати: на звичайній (ILI9341, один micro-USB) — `-e cyd`; на «2USB» (micro-USB + USB-C, контролер ST7789) — `-e cyd2usb`. Якщо на `cyd` кольори інвертовані — додати `-DCLAWD_PANEL_INVERT` у `build_flags`.

## Симулятор і тести

```bash
cd firmware
pio test -e test                                   # 22 unit-тести core
pio run -e sim && .pio/build/sim/program build/sim  # сценарій: свайпи, тапи, оверлеї, ігри, перший запуск
```

Симулятор пише кожен кадр у `build/sim/NN-*.png` і зведені аркуші `build/sim/sheet-N.png` (4×3), перевіряє 17 тверджень (відповіді на дозвіл, нагадування, гра, перший запуск…) і пам'ять LVGL. Диск `S:` симулятора — `sim/sdcard/` (тестові фото).

## Вікно-симулятор (мишка = тач)

`tools/simulator.cmd` або `pio run -e sim_window && .pio/build/sim_window/program` — той самий UI у вікні SDL2 (×3), клавіші запускають події (дозвіл, нагадування, ніч…). Інструкція: [docs/emulator-test.md](../docs/emulator-test.md).

## Справжня прошивка в емуляторі ESP32

`node tools/qemu-test.mjs` збирає середовище `qemu` (це `cyd` без Wi-Fi: QEMU не емулює радіо і АЦП), запускає справжній xtensa-бінарник у [Espressif QEMU](https://github.com/espressif/qemu/releases) і через UART проходить протокол моста: старт і перший запуск, відмова на чужий токен і неправильний код, спарювання, `hello`/`welcome`, 30 повідомлень пачкою, час від моста, запит дозволу і його скасування, стабільність пам'яті 20+ с, перезапуск з тим самим флешем (стан і токен зберігаються). Шлях до QEMU — змінна `QEMU`. `VERBOSE=1` друкує весь лог.

## Підготовка подарунка

1. Прошити (`pio run -e cyd -t upload`).
2. Лист Таємного Санти: пройти перший запуск у своїй Wi-Fi, на clawd.local → «Система» вписати лист і зберегти, потім «Скинути все» — стан і Wi-Fi зітруться, лист лишиться (D-77, SD-картки немає).
3. Увімкнути: при першому старті Clawd попросить відкалібрувати тач (торкнутися 4 кутів), потім почнеться знайомство: привітання → лист → QR точки «Clawd-setup» → QR сторінки clawd.local → підказка про `npx @eviloma/clawd-bridge setup`.

## Перевірка на залізі

Покрокова інструкція для тебе: [docs/hardware-test.md](../docs/hardware-test.md). Без плати перевірено: логіку (unit-тести), увесь UI (симулятор) і запуск справжньої прошивки в емуляторі ESP32 (QEMU: старт, LittleFS/NVS, LVGL, USB-протокол, пам'ять). Не перевірено те, чого емулятор не має — периферію і радіо. На реальному CYD треба перевірити (і за потреби поправити `src/hal/esp32/`):

- ~~орієнтацію екрана і кольори, напрям тачу~~ — перевірено 2026-12-04: `setRotation(3)`, ILI9341 без `invert`, тач після калібрування точний;
- датчик світла: напрям і діапазон `analogRead(34)` (`hal::light_level`); поки не перевірено, нічний режим за ним вмикається лише з 19:00 до 9:00;
- RGB-світлодіод (активний низький). Звуку немає (D-63): GPIO26 / `SPEAK` не використовується;
- Wi-Fi AP «Clawd-setup» + captive portal, mDNS `clawd.local`, OTA через `/update`;
- вільну пам'ять у роботі (`/api/state` → `sys.heap`, `sys.min_heap`), особливо під час HTTPS-запиту календаря.

Для перевірки зв'язку з ПК без справжнього моста: `node tools/fake-bridge.mjs [clawd.local]` — спарювання кодом з екрана, демо-дані, запити дозволу з клавіатури.
