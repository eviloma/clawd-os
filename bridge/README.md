# @eviloma/clawd-bridge

Bridge between [Claude Code](https://claude.com/claude-code) and **Clawd OS** — a desk companion on an ESP32 "Cheap Yellow Display" ([repository](https://github.com/eviloma/clawd-os)). Unofficial fan project, not affiliated with Anthropic.

```
npx @eviloma/clawd-bridge setup       # pair with the device (6-digit code on its screen), add hooks + statusLine
npx @eviloma/clawd-bridge status
npx @eviloma/clawd-bridge uninstall   # remove the hooks, restore your statusLine
```

The device shows your Claude limits (5 h / 7 days), session state and mode, permission requests (answer on the device or in the terminal — the first answer wins; questions from Claude only notify), notifications, the task plan and daily stats. Node.js 22.4+, the PC and the device on the same Wi-Fi. No runtime dependencies. Docs below are in Ukrainian.

---

Міст між [Claude Code](https://claude.com/claude-code) і Clawd — настільним компаньйоном на ESP32 (Clawd OS).

Що бачить Clawd:
- ліміти Claude (5 годин і 7 днів) — з `statusLine`;
- стан сесій: працює, чекає, вільний, режим (план / звичайний / авто);
- запити дозволу — відповісти можна на Clawd або в терміналі, діє перша відповідь;
- сповіщення «готово» / «чекаю на тебе» / «помилка»;
- план задач Claude;
- статистика дня: токени, сесії, хвилини, змінені рядки (з журналів Claude Code, best-effort).

## Встановлення

Потрібен Node.js 22.4+. Clawd і ПК — в одній мережі Wi-Fi.

```
npx @eviloma/clawd-bridge setup
```

Setup знаходить Clawd на `clawd.local` (або спитає адресу), просить 6-значний код з екрана, копіює себе в `~/.clawd-bridge/app`, дописує хуки і `statusLine` у `~/.claude/settings.json` (резервна копія — `settings.json.clawd-bridge.bak`). Якщо `statusLine` уже був, він працює як і раніше: міст запускає його і віддає його вивід без змін.

Фоновий процес стартує сам з першою дією Claude Code; окремий автозапуск не потрібен.

```
npx @eviloma/clawd-bridge status      # чи Clawd на зв'язку
npx @eviloma/clawd-bridge uninstall   # прибрати хуки, повернути statusLine, забути пристрій
```

## Як це працює

- `hook <подія>` і `statusline` — короткі процеси, які запускає Claude Code; передають JSON фоновому процесу на `127.0.0.1:47821`.
- `daemon` — одне WebSocket-з'єднання з `ws://clawd.local/ws` (протокол Clawd OS v1), перепідключення з наростаючою затримкою.
- Запит дозволу чекає відповіді до 110 с. Якщо Clawd не на зв'язку — хук одразу виходить без рішення, і діє звичайний діалог у терміналі. Відповідь у терміналі міст помічає за `PostToolUse` і прибирає запит з екрана.
- «Завжди» додає правило в `.claude/settings.local.json` проєкту: для `Bash` — точну команду, для `WebFetch` — домен, для MCP — інструмент. Для інших інструментів кнопки «Завжди» немає.
- Clawd ніколи нічого не дозволяє сам.

Лог: `~/.clawd-bridge/daemon.log`.

## Розробка

```
npm install
npm test        # tsc + unit-тести + наскрізний тест з імітацією пристрою
```

Рішення проєкту: D-41…D-45, D-75, D-76 у `docs/decisions.md` репозиторію Clawd OS.
