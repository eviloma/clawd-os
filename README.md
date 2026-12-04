# Clawd OS

[![CI](https://github.com/eviloma/clawd-os/actions/workflows/ci.yml/badge.svg)](https://github.com/eviloma/clawd-os/actions/workflows/ci.yml)
[![npm](https://img.shields.io/npm/v/@eviloma/clawd-bridge)](https://www.npmjs.com/package/@eviloma/clawd-bridge)

**[English](#english) · [Українська](#українська)**

> Unofficial fan project. Not affiliated with or endorsed by Anthropic. "Claude" and "Claude Code" are trademarks of Anthropic; Clawd is the Claude Code mascot.

---

## English

A tiny desk companion OS for the **ESP32-2432S028R** board ("Cheap Yellow Display": ILI9341 320×240, resistive touch). Clawd lives in a little room on the screen and keeps an eye on your [Claude Code](https://claude.com/claude-code) sessions: usage limits, permission requests you can answer with a tap, notifications, the task plan and daily stats. Between sessions it helps with focus, to-dos and the calendar, eats cookies, plays games and dresses for the season.

Originally built as a Secret Santa gift for someone who works with Claude Code every day. The UI is in Ukrainian.

### Features

- **Claude:** 5-hour / 7-day limits, session state and mode, permission requests (Yes / Always / No on the device or in the terminal — the first answer wins), "done / waiting / error" notifications, task plan, daily stats, project view.
- **Everyday:** clock and weather (Open-Meteo), calendar (ICS link) with reminders, focus timer, to-dos, drinks tracker, diary, exchange rates (NBU, CoinGecko).
- **Clawd:** needs, cookies and XP, wardrobe, badges, seasons and New Year, mini-games, randomizers.
- **Setup from a phone:** Wi-Fi access point with a QR code, then `clawd.local` — settings, to-dos, calendar, letter, firmware updates over Wi-Fi.
- No SD card needed: state lives in the internal flash.

### What you need

- ESP32-2432S028R ("CYD") board and a data USB cable.
- 2.4 GHz Wi-Fi.
- For the PC link: Node.js 22.4+ and Claude Code on a computer in the same network.

### Install the firmware

Prebuilt images are attached to [Releases](https://github.com/eviloma/clawd-os/releases). The first flash needs the full image; hold **BOOT** on the board while `esptool` connects:

```bash
pip install esptool
esptool.py --chip esp32 --port COM10 write_flash --erase-all 0x0 clawd-os-cyd-full.bin   # /dev/ttyUSB0 on Linux
```

Later updates: `clawd.local` → System → upload `clawd-os-cyd-update.bin` (no cable needed). Boards with an ST7789 panel (inverted colours with `cyd`) use the `cyd2usb` images.

Building from source: [firmware/README.md](firmware/README.md) (PlatformIO; `pio run -e cyd -t upload`). If the colours look inverted, your board has an ST7789 panel — use the `cyd2usb` environment.

### Connect Claude Code

```bash
npx @eviloma/clawd-bridge setup
```

The bridge adds hooks and a `statusLine` to `~/.claude/settings.json` (your existing status line keeps working) and pairs with the device using the 6-digit code on its screen. Details: [bridge/README.md](bridge/README.md).

### Repository

```
firmware/   ESP32 firmware (PlatformIO, Arduino, LVGL 9, LovyanGFX), unit tests, PC simulator, clawd.local web app
bridge/     PC bridge for Claude Code — npm package @eviloma/clawd-bridge (TypeScript, no runtime dependencies)
design/     HTML mock-ups of every screen and the combined spec (design/00-spec.html)
docs/       Decisions, architecture, protocol, hardware, design spec, work log (in Ukrainian)
tools/      check.sh (all checks), device self-test and OTA over Wi-Fi, fonts, web app build, fake bridge
spikes/     Small experiments that validated risky assumptions
```

Run every check: `bash tools/check.sh` (bridge tests, firmware unit tests, simulator with screenshots and a UI linter, web app tests, ESP32 build; QEMU when available). On a connected board: `python tools/device-test.py COM10`.

The project was built together with Claude Code; [CLAUDE.md](CLAUDE.md), [docs/decisions.md](docs/decisions.md) and [docs/worklog.md](docs/worklog.md) keep the whole history.

### License

MIT — see [LICENSE](LICENSE). Third-party components (LVGL, LovyanGFX, ArduinoJson, ESPAsyncWebServer and AsyncTCP under LGPL-3.0, Nunito and Caveat fonts under OFL-1.1): [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

---

## Українська

Міні-ОС для плати **ESP32-2432S028R** («Cheap Yellow Display», ILI9341 320×240, резистивний тач) у помаранчевому корпусі у формі Clawd. Створено як подарунок на Таємного Санту для людини, яка активно працює з Claude Code.

Пристрій показує ліміти Claude (5 год / 7 днів), сповіщення і запити дозволу Claude Code, допомагає з фокусом, справами й календарем, а між справами Clawd живе своїм життям у маленькій кімнаті: їсть печиво, грає, змінює одяг за сезоном.

### Встановлення

- **Прошивка:** готові образи — у [Releases](https://github.com/eviloma/clawd-os/releases); перша прошивка — повний образ з затиснутою BOOT (команда вище), далі — оновлення по Wi-Fi на `clawd.local`. Збирання з коду: [firmware/README.md](firmware/README.md).
- **ПК-міст:** `npx @eviloma/clawd-bridge setup` (Node.js 22.4+), докладно — [bridge/README.md](bridge/README.md).
- **Перевірка на платі:** [docs/hardware-test.md](docs/hardware-test.md).

### Стан проєкту

| Етап | Стан |
|---|---|
| Дизайн усіх екранів | ✅ [docs/design-spec.md](docs/design-spec.md) |
| Архітектура | ✅ [docs/architecture.md](docs/architecture.md) |
| Прошивка | ✅ 17 застосунків, мережа, OTA, веб-застосунок; перевірено на платі самотестом (`tools/device-test.py`) |
| Симулятор | ✅ сценарій зі скриншотами, UI-лінтер, мавпячий тест (`pio run -e sim`) |
| ПК-міст | 🟡 0.1: ядро Claude, тести з імітацією пристрою; у npm; з реальним Claude Code на платі ще не перевірено |

### Документи

- [docs/decisions.md](docs/decisions.md) — усі ухвалені рішення з причинами і відкинутими варіантами.
- [docs/design-spec.md](docs/design-spec.md) — специфікація дизайну; візуальна версія — `design/00-spec.html`.
- [docs/architecture.md](docs/architecture.md) — архітектура прошивки, моста, даних і оновлень.
- [docs/protocol.md](docs/protocol.md) — протокол міст ↔ пристрій і HTTP API.
- [docs/hardware.md](docs/hardware.md) — плата, піни, обмеження пам'яті.
- [docs/worklog.md](docs/worklog.md) — хронологія всіх дій у проєкті.

### Ліцензія

MIT — [LICENSE](LICENSE). Сторонні компоненти — [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
