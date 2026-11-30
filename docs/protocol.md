# Протокол міст ↔ пристрій (чернетка v0)

Статус: чернетка, до реалізації може змінитися. Рішення: D-44.

## Транспорт

- **Wi-Fi:** пристрій — WebSocket-сервер `ws://clawd.local/ws`. Міст — клієнт, перепідключається з наростаючою затримкою.
- **USB:** ті самі повідомлення JSON, по одному на рядок (`\n`), 115200 бод.
- Кодування UTF-8. Кожне повідомлення — об'єкт з полями `t` (тип) і, де потрібно, `id`.

## Спарювання

1. `setup` знаходить пристрій; пристрій показує 6-значний код.
2. Міст → `{"t":"pair","code":"123456","name":"DESKTOP-K7"}`.
3. Пристрій → `{"t":"paired","token":"<random>"}`; міст зберігає токен.
4. Кожне наступне з'єднання починається з `{"t":"hello","token":"…","v":0}`; пристрій відповідає `{"t":"welcome","fw":"1.0.0","assets":"1.0.0"}` або закриває з'єднання.

## Міст → пристрій

| `t` | Поля | Призначення |
|---|---|---|
| `limits` | `five_hour:{pct,resets_at}`, `seven_day:{pct,resets_at}`, `at` | ліміти Claude (будь-яке вікно може бути відсутнім) |
| `session` | `sid`, `project`, `state` (`working`/`idle`/`waiting`/`ended`), `activity` | стан сесії Claude Code для сцени кімнати |
| `perm_request` | `id`, `sid`, `project`, `tool`, `summary`, `can_always` | запит дозволу (оверлей) |
| `perm_cancel` | `id`, `reason` (`answered_in_terminal`/`timeout`) | прибрати запит |
| `event` | `kind` (`done`/`asks`/`error`/`limit`), `sid`, `project`, `text`, `at` | історія сповіщень |
| `tasks` | `sid`, `items:[{id,title,status}]` | план задач Claude (вкладка «Claude») |
| `stats` | `day`, `tokens`, `sessions`, `minutes`, `lines_added`, `lines_removed` | денні агрегати для XP і статистики |
| `pc` | `cpu`, `cpu_temp`, `gpu`, `gpu_temp`, `ram`, `top` | монітор ПК, раз на 1–2 с, лише коли екран відкрито |
| `media` | `state` (`playing`/`paused`/`none`), `title`, `artist`, `pos`, `dur`, `source`, `art` (URL на мості, 96×96) | музика |
| `update_available` | `fw`, `assets`, `notes` | запропонувати оновлення |
| `ping` | — | перевірка зв'язку |

## Пристрій → міст

| `t` | Поля | Призначення |
|---|---|---|
| `perm_answer` | `id`, `decision` (`allow`/`deny`/`always`) | відповідь на запит дозволу |
| `media_cmd` | `cmd` (`play_pause`/`next`/`prev`) | керування музикою |
| `subscribe` | `topics:["pc","media"]` | які потокові дані зараз потрібні (відкритий екран) |
| `update_accept` | `fw`, `assets` | власник погодився на оновлення |
| `pong` | — | відповідь на `ping` |

## Правила

- Пристрій ніколи не надсилає `perm_answer` без дії людини.
- Якщо на `perm_request` немає відповіді за таймаут хука, міст сам шле `perm_cancel` з `reason:"timeout"`.
- Потокові дані (`pc`, `media`) міст шле лише на підписку, щоб економити ефір і CPU пристрою.
