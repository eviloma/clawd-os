# Протокол міст ↔ пристрій (v1)

Статус: реалізовано в прошивці (`firmware/src/core/app.cpp`, `firmware/src/net/`), покрито unit-тестами. Рішення: D-44, D-53. Міст `bridge/` 0.1 реалізує ядро Claude (D-76); для ручної перевірки прошивки є `tools/fake-bridge.mjs`.

## Транспорт

- **Wi-Fi:** пристрій — WebSocket-сервер `ws://clawd.local/ws`. Міст — клієнт, перепідключається з наростаючою затримкою.
- **USB:** ті самі повідомлення JSON, по одному на рядок (`\n`), 115200 бод. Рядки, що починаються з `#`, — лог прошивки, міст їх ігнорує. Без повідомлень 45 с пристрій вважає USB-міст від'єднаним (міст шле `ping` кожні 15 с).
- Кодування UTF-8. Кожне повідомлення — об'єкт з полем `t` (тип) і, де потрібно, `id`.
- До автентифікації пристрій приймає лише `hello`, `pair_start`, `pair`; решту ігнорує.

## Спарювання (D-53)

1. Міст → `{"t":"pair_start"}` — пристрій показує 6-значний код на 2 хвилини (так само відкривається з «Налаштування → Під'єднати ПК» і з clawd.local).
2. Користувач вводить код у міст: `{"t":"pair","code":"123456","name":"DESKTOP-K7"}`.
3. Пристрій → `{"t":"paired","token":"<24 символи>"}`; міст зберігає токен. Спарений лише один міст: нове спарювання замінює токен.
4. Кожне наступне з'єднання починається з `{"t":"hello","token":"…","v":1}`; пристрій відповідає `{"t":"welcome","fw":"1.0.0","assets":"-","name":"Clawd"}`.
5. Невірний код або токен → `{"t":"error","code":"bad_code"|"bad_token"}` і закриття з'єднання.

## Міст → пристрій

| `t` | Поля | Призначення |
|---|---|---|
| `limits` | `five_hour:{pct,resets_at}`, `seven_day:{pct,resets_at}`, `at` | ліміти Claude; відсутнє вікно = «немає даних». `resets_at` — Unix-секунди |
| `session` | `sid`, `project`, `state` (`working`/`idle`/`waiting`/`ended`), `activity` | стан сесії для сцени кімнати; `ended` дає XP і печиво |
| `perm_request` | `id`, `sid`, `project`, `tool`, `summary`, `can_always` | запит дозволу (оверлей); повторний `id` ігнорується |
| `perm_cancel` | `id`, `reason` (`answered_in_terminal`/`timeout`) | прибрати запит |
| `event` | `kind` (`done`/`asks`/`error`/`limit`), `project`, `text`, `at` | історія сповіщень (до 20) |
| `tasks` | `sid`, `items:[{id,title,status}]`; `status`: `pending`/`in_progress`/`completed` | план задач Claude (вкладка «Claude»); перехід у `completed` дає +2 XP |
| `stats` | `day`, `tokens`, `sessions`, `minutes`, `lines_added`, `lines_removed` | денні агрегати; приріст `tokens` нараховує XP і печиво |
| `mode` | `sid`, `mode` (`plan`/`normal`/`auto`) | поточний режим Claude Code (D-64) |
| `session_stats` | `sid`, `project`, `tokens_in`, `tokens_out`, `per_hour`, `day:[{from,to,kind}]` (`kind`: `work`/`wait`/`pause`, час — Unix-секунди) | токени сесії і смужка дня (D-64) |
| `git` | `repo`, `branch`, `dirty` (файлів), `ahead`, `behind`, `commits:[{sha,msg,author,at,add,del,files}]` (новіші першими, до 8) | «Проєкт» (D-65) |
| `ci` | `state` (`passing`/`failing`/`running`/`none`), `passed`, `total`, `pr:{number,title,state}` (`state`: `open`/`draft`/`approved`/`changes_requested`/`merged`/`closed`) | CI і PR (D-65) |
| `update_available` | `fw`, `assets`, `notes` | запропонувати оновлення |
| `time` | `utc` | час для режиму без Wi-Fi (USB): пристрій ставить системний годинник, якщо NTP ще не дав часу |
| `ping` | — | перевірка зв'язку, відповідь `pong` |

## Пристрій → міст

| `t` | Поля | Призначення |
|---|---|---|
| `perm_answer` | `id`, `decision` (`allow`/`deny`/`always`) | відповідь людини на запит дозволу |
| `set_mode` | `mode` (`plan`/`normal`/`auto`) | змінити режим Claude Code (D-64); «Авто» лише після підтвердження людиною на пристрої |
| `subscribe` | `topics:["project"]` | які потокові дані потрібні зараз (відкритий екран); порожній масив — нічого |
| `update_accept` | `fw` | власник погодився на оновлення |
| `pong` | — | відповідь на `ping` |
| `error` | `code` | `bad_token`, `bad_code` |

## HTTP API (clawd.local, D-52)

Для телефона і моста. Автентифікація — заголовок `X-Clawd-Key: <ключ>` (ключ з QR у налаштуваннях пристрою) **або** `X-Clawd-Token: <токен моста>`. Без них — `401`.

| Метод і шлях | Тіло | Що робить |
|---|---|---|
| `GET /` | — | веб-застосунок (gzip) |
| `GET /api/state` | — | налаштування, Clawd, каталог речей і бейджів, статистика, справи, фото, стан системи |
| `POST /api/settings` | будь-яка підмножина полів `settings` + `name` | змінити налаштування |
| `POST /api/todo` | `{op:"add",title,time}` / `{op:"toggle"|"del",id}` | справи |
| `POST /api/pet` | `{op:"equip"|"buy",id}` | гардероб |
| `GET /api/wifi/scan`, `POST /api/wifi` | `{ssid,pass}` | мережі Wi-Fi |
| `POST /api/photo?name=x.jpg` | JPEG (сирі байти, ≤200 КБ) | фото 320×240 і мініатюра 200×120 (`x_t.jpg`), стискає телефон |
| `POST /api/photo/del`, `GET /photo?name=` | `{name}` | видалити / отримати фото |
| `POST /api/system` | `{op:"pair"|"unpair"|"refresh"|"reboot"|"reset"|"letter"|"first_run",text?}` | системні дії |
| `POST /update` | multipart, поле `firmware` | OTA прошивки (D-48); міст надсилає з `X-Clawd-Token` |

## Правила

- Пристрій ніколи не надсилає `perm_answer` без дії людини.
- Відповідь у терміналі хук не бачить (spike D-45) — міст сам зіставляє `PostToolUse` з відкритим запитом і шле `perm_cancel` з `reason:"answered_in_terminal"`.
- Якщо на `perm_request` немає відповіді за таймаут хука, міст шле `perm_cancel` з `reason:"timeout"`.
- Коли міст від'єднується, пристрій прибирає всі запити дозволу (відповісти можна лише в терміналі).
- Потокові дані міст шле лише на підписку. Повідомлення монітора ПК, музики, пульта і буфера обміну прибрано (D-76).
