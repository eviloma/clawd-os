#include "extras.h"
#include <ArduinoJson.h>
#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include "fmt.h"
#include "pet.h"

namespace clawd {

// ================================================================ Claude mode

const char *mode_name(ClaudeMode m) {
    switch (m) {
        case ClaudeMode::Plan: return "План";
        case ClaudeMode::Normal: return "Звичайний";
        case ClaudeMode::Auto: return "Авто";
        default: return "—";
    }
}

const char *mode_wire(ClaudeMode m) {
    switch (m) {
        case ClaudeMode::Plan: return "plan";
        case ClaudeMode::Normal: return "normal";
        case ClaudeMode::Auto: return "auto";
        default: return "unknown";
    }
}

ClaudeMode mode_from_wire(const char *s) {
    if (!s) return ClaudeMode::Unknown;
    if (!strcmp(s, "plan")) return ClaudeMode::Plan;
    if (!strcmp(s, "normal") || !strcmp(s, "default")) return ClaudeMode::Normal;
    if (!strcmp(s, "auto") || !strcmp(s, "acceptEdits")) return ClaudeMode::Auto;
    return ClaudeMode::Unknown;
}

ClaudeMode next_mode(ClaudeMode m) {
    switch (m) {
        case ClaudeMode::Plan: return ClaudeMode::Normal;
        case ClaudeMode::Normal: return ClaudeMode::Auto;
        default: return ClaudeMode::Plan;
    }
}

int tokens_in_coffee(uint64_t tokens) { return (int)((tokens + 200000) / 400000); }

// ================================================================ tic-tac-toe

static const int kLines[8][3] = {{0, 1, 2}, {3, 4, 5}, {6, 7, 8}, {0, 3, 6}, {1, 4, 7}, {2, 5, 8}, {0, 4, 8}, {2, 4, 6}};

int ttt_result(const uint8_t b[9]) {
    for (auto &l : kLines)
        if (b[l[0]] && b[l[0]] == b[l[1]] && b[l[1]] == b[l[2]]) return b[l[0]];
    for (int i = 0; i < 9; i++)
        if (!b[i]) return 0;
    return 3;
}

// score from O's point of view: +10 win (sooner is better), -10 loss
static int minimax(uint8_t b[9], bool o_turn, int depth) {
    int r = ttt_result(b);
    if (r == 2) return 10 - depth;
    if (r == 1) return depth - 10;
    if (r == 3) return 0;
    int best = o_turn ? -100 : 100;
    for (int i = 0; i < 9; i++) {
        if (b[i]) continue;
        b[i] = o_turn ? 2 : 1;
        int s = minimax(b, !o_turn, depth + 1);
        b[i] = 0;
        if (o_turn ? s > best : s < best) best = s;
    }
    return best;
}

int ttt_move(const uint8_t board[9], bool hard, uint32_t rnd) {
    uint8_t b[9];
    memcpy(b, board, 9);
    int free_cells[9], n = 0;
    for (int i = 0; i < 9; i++)
        if (!b[i]) free_cells[n++] = i;
    if (!n) return -1;
    // easy: two moves out of three are random (but it still takes an immediate win)
    if (!hard) {
        for (int k = 0; k < n; k++) {
            b[free_cells[k]] = 2;
            bool win = ttt_result(b) == 2;
            b[free_cells[k]] = 0;
            if (win) return free_cells[k];
        }
        if (rnd % 3 != 0) return free_cells[(rnd / 3) % n];
    }
    int best = -1000, best_cell = free_cells[0], ties = 0;
    for (int k = 0; k < n; k++) {
        int i = free_cells[k];
        b[i] = 2;
        int s = minimax(b, false, 1);
        b[i] = 0;
        if (s > best) {
            best = s;
            best_cell = i;
            ties = 1;
        } else if (s == best && (rnd >> (k % 16)) % (++ties) == 0) {
            best_cell = i;  // vary between equally good moves
        }
    }
    return best_cell;
}

// ================================================================ drinks

const char *drink_name(Drink d) {
    switch (d) {
        case Drink::Water: return "Вода";
        case Drink::Tea: return "Чай";
        case Drink::Coffee: return "Кава";
        case Drink::Cola: return "Кола";
        default: return "";
    }
}

bool drink_is_limit(Drink d) { return d == Drink::Coffee || d == Drink::Cola; }

void drinks_roll(Drinks &d, int32_t local_day) {
    if (d.day == local_day) return;
    for (auto &c : d.count) c = 0;
    d.day = local_day;
}

bool drink_add(Drinks &d, Drink k, int delta, int32_t local_day) {
    drinks_roll(d, local_day);
    int i = (int)k;
    int v = d.count[i] + delta;
    d.count[i] = (uint8_t)(v < 0 ? 0 : v > 99 ? 99 : v);
    if (k == Drink::Water && delta > 0 && d.count[i] >= d.goal[i] && d.water_reward_day != local_day) {
        d.water_reward_day = local_day;
        return true;
    }
    return false;
}

const char *drinks_comment(const Drinks &d) {
    for (int side = 0; side < 2; side++) {
        Drink k = (Drink)(side ? d.right : d.left);
        int c = d.count[(int)k], g = d.goal[(int)k];
        if (drink_is_limit(k) && c > g) return k == Drink::Coffee ? "Може, водички?" : "Може, водички?";
    }
    int w = d.count[(int)Drink::Water], wg = d.goal[(int)Drink::Water];
    if (d.left == (uint8_t)Drink::Water || d.right == (uint8_t)Drink::Water) {
        if (w >= wg) return "Ціль на сьогодні є!";
        static char b[40];
        int left = wg - w;
        snprintf(b, sizeof b, "Ще %d %s!", left, plural(left, "склянка", "склянки", "склянок"));
        return b;
    }
    return "Смакує?";
}

// ================================================================ rates

bool parse_nbu_week(const char *json, size_t len, Rate &out) {
    JsonDocument filter;
    filter[0]["rate"] = true;
    JsonDocument d;
    if (deserializeJson(d, json, len, DeserializationOption::Filter(filter))) return false;
    JsonArrayConst a = d.as<JsonArrayConst>();
    int n = (int)a.size();
    if (n < 1) return false;
    float v[7];
    for (int i = 0; i < 7; i++) {
        int idx = n - 7 + i;  // right-aligned: the last entry is today
        if (idx < 0) idx = 0;
        v[i] = a[idx]["rate"] | 0.0f;
        if (v[i] <= 0) return false;
    }
    for (int i = 0; i < 7; i++) out.week[i] = v[i];
    out.value = v[6];
    out.valid = true;
    return true;
}

bool parse_coingecko_week(const char *json, size_t len, Rate &out) {
    JsonDocument d;
    if (deserializeJson(d, json, len)) return false;
    JsonArrayConst p = d["prices"];
    if (p.isNull() || p.size() < 2) return false;
    int n = (int)p.size();
    // the last point is "now"; take the 7 points before it as the week
    for (int i = 0; i < 7; i++) {
        int idx = n - 1 - (6 - i);
        if (idx < 0) idx = 0;
        out.week[i] = p[idx][1] | 0.0f;
    }
    out.value = p[n - 1][1] | 0.0f;
    out.week[6] = out.value;
    out.valid = out.value > 0;
    return out.valid;
}

std::string rate_text(const Rate &r) {
    char b[24];
    if (!r.valid) return "—";
    if (r.code == "BTC") {  // in dollars, thousands
        float k = r.value / 1000.0f;
        snprintf(b, sizeof b, k >= 100 ? "$%.0fk" : "$%.1fk", k);
    } else if (r.value >= 1000) {  // hryvnias: no kopecks for big numbers
        snprintf(b, sizeof b, "%.0f", r.value);
    } else {
        snprintf(b, sizeof b, "%.2f", r.value);
    }
    for (char *c = b; *c; c++)
        if (*c == '.') *c = ',';
    return b;
}

// ================================================================ diary

std::string diary_entry(const DayStats &d, int32_t seed) {
    std::string s;
    auto pick = [&](const char *const *v, int n, int salt) { return v[(uint32_t)(seed * 7 + salt) % n]; };
    char b[160];
    bool any = false;
    if (d.sessions || d.tokens) {
        static const char *const open[] = {"Сьогодні ми з Claude", "Цілий день ми з Claude", "Сьогодні ми разом"};
        if (d.lines_added)
            snprintf(b, sizeof b, "%s написали %u %s коду", pick(open, 3, 1), (unsigned)d.lines_added,
                     plural(d.lines_added, "рядок", "рядки", "рядків"));
        else
            snprintf(b, sizeof b, "%s провели %u %s", pick(open, 3, 1), (unsigned)(d.sessions ? d.sessions : 1),
                     plural(d.sessions ? d.sessions : 1, "сесію", "сесії", "сесій"));
        s += b;
        if (d.tokens >= 1000000) s += " і спалили понад мільйон токенів";
        s += ". ";
        any = true;
    }
    if (d.bugs) {
        snprintf(b, sizeof b, "Я впіймав %u %s у грі! ", (unsigned)d.bugs, plural(d.bugs, "баг", "баги", "багів"));
        s += b;
        any = true;
    }
    if (d.water) {
        snprintf(b, sizeof b, "Ти випив %u %s води", (unsigned)d.water, plural(d.water, "склянку", "склянки", "склянок"));
        s += b;
        s += d.water >= 8 ? " — молодець! " : ". ";
        any = true;
    }
    if (d.pomodoros) {
        snprintf(b, sizeof b, "%u %s фокусу без відволікань. ", (unsigned)d.pomodoros,
                 plural(d.pomodoros, "помодоро", "помодоро", "помодоро"));
        s += b;
        any = true;
    }
    if (d.todos) {
        snprintf(b, sizeof b, "Закрили %u %s зі списку. ", (unsigned)d.todos, plural(d.todos, "справу", "справи", "справ"));
        s += b;
        any = true;
    }
    if (!any) {
        static const char *const quiet[] = {"Тихий день. Я трохи подрімав і чекав на тебе.",
                                            "Сьогодні ми відпочивали. Теж треба!",
                                            "День без коду. Я рахував сніжинки за вікном."};
        return pick(quiet, 3, 3);
    }
    static const char *const end[] = {"Гарний був день!", "Завтра буде ще краще.", "Я пишаюсь нами.",
                                      "Ти довго сидів, але все вийшло!"};
    s += pick(end, 4, 5);
    return s;
}

std::string next_badge_hint(const Pet &p, const Stats &s) {
    struct Goal {
        int id;
        uint64_t have, need;
        const char *unit_one, *unit_few, *unit_many;
    };
    const Goal goals[] = {
        {3, s.tokens_total, 1000000ULL, "токен", "токени", "токенів"},
        {5, s.pomodoros_total, 10, "помодоро", "помодоро", "помодоро"},
        {7, s.todos_total, 25, "справа", "справи", "справ"},
        {9, s.games_total, 10, "гра", "гри", "ігор"},
        {1, s.streak, 7, "день", "дні", "днів"},
        {8, s.bugs_caught, 100, "баг", "баги", "багів"},
        {4, s.tokens_total, 10000000ULL, "токен", "токени", "токенів"},
        {6, s.pomodoros_total, 100, "помодоро", "помодоро", "помодоро"},
        {2, s.streak, 30, "день", "дні", "днів"},
    };
    for (auto &g : goals) {
        if ((p.badges >> g.id) & 1u) continue;
        uint64_t left = g.need > g.have ? g.need - g.have : 0;
        const char *name = "";
        for (auto &b : badge_catalogue())
            if (b.id == g.id) name = b.name;
        std::string amount = left >= 1000 ? big_number(left) : std::to_string((unsigned)left);
        return std::string("Наступна: «") + name + "» — ще " + amount + " " +
               plural((long)(left % 1000000), g.unit_one, g.unit_few, g.unit_many);
    }
    return "";
}

// ================================================================ randomizers

static const char *const kMagic[] = {
    "Так", "Ні", "Безперечно", "Скоріше так", "Скоріше ні", "Спитай пізніше", "Тільки після тестів", "LGTM",
    "Спитай після кави", "Зірки кажуть «так»", "Навіть не думай", "Може бути", "Сто відсотків", "Мої сенсори кажуть «ні»",
    "Спершу закоміть", "Так, але обережно", "Ні, але ти все одно спробуєш", "Відповідь у логах", "Так, якщо пройде CI",
    "Спершу поїж", "Абсолютно", "Не сьогодні", "Знаки вказують «так»", "Сумнівно", "Довірся інтуїції",
    "Тільки з код-рев'ю", "Ой, це рефакторинг", "Так, у п'ятницю ввечері — ні", "Зроби перерву і спитай знову",
    "Звісно!", "Я б не ризикував", "Без сумніву", "Спитай Claude", "Тут потрібен план", "Тільки в окремій гілці",
    "Так, і напиши тест", "Ні, це прод", "Ймовірність висока", "Ймовірність низька", "Мої клешні кажуть «так»",
    "Мої клешні кажуть «ні»", "Подивись у документацію", "Так, але завтра", "Ні, але є ідея краща", "Вже зроблено",
    "Варто спробувати", "Не варто", "Погано пахне", "Пахне успіхом", "Так-так-так!", "Ні-ні-ні", "Спершу rebase",
    "Ще трохи подумай", "Час діяти!", "Зачекай до понеділка", "Ти знаєш відповідь", "Так, з гарячим чаєм",
    "Обов'язково", "Нізащо", "На 42 відсотки", "Хвилинку… так", "Хвилинку… ні", "Спитай у качечки", "Лише з бекапом",
    "Так, мій капітане", "Це баг, а не фіча", "Це фіча, а не баг", "Ризиковано, але весело", "Кинь монетку",
    "Скоріше за все", "Навряд", "Тільки в режимі плану", "Так, але прочитай дифф", "Мрій далі", "Вірю в тебе",
    "Спершу сон", "Так! І печиво", "Ні. Але печиво", "Почни з маленького", "Отримаєш навіть більше", "Ще рано",
    "Саме час",
};

static const char *const kFortune[] = {
    "Сьогоднішній баг виявиться опечаткою. Не сварись на себе.",
    "Перш ніж дебажити, перезапусти. Іноді це все.",
    "Випий склянку води — мозок подякує.",
    "Маленький коміт краще за великий страх.",
    "Найкращий код — той, що ти видалиш.",
    "Тест, написаний сьогодні, врятує тебе завтра.",
    "Зроби перерву: рішення прийде під час прогулянки.",
    "Не бійся спитати. Розумні питання — ознака розуму.",
    "Сьогодні вдалий день для рефакторингу.",
    "Читай повідомлення про помилку до кінця.",
    "Назви змінні так, ніби читатимеш їх о третій ночі.",
    "Документація — лист собі в майбутнє.",
    "Хтось сьогодні подякує за твою допомогу.",
    "Не все треба оптимізувати. Спершу хай працює.",
    "Спи вчасно: код уранці пишеться вдвічі швидше.",
    "Подзвони комусь рідному.",
    "Розбий велику задачу на три маленькі.",
    "Твій наступний PR сподобається рецензенту.",
    "Сьогодні ти навчишся чогось нового.",
    "Посміхнись: Clawd поруч.",
    "Пиши коміти так, щоб їх було цікаво читати.",
    "Бекап зроблений сьогодні — найкращий бекап.",
    "Не кешуй те, що не повільне.",
    "Сьогодні вдалий день, щоб закрити старий тікет.",
    "Простіше — майже завжди краще.",
    "Залиш код чистішим, ніж знайшов.",
    "Розтягнись! Спина теж хоче відпочити.",
    "Якщо щось не працює, поясни це качечці.",
    "Твій план добрий. Почни з першого кроку.",
    "Помилки — це просто дані.",
    "Сьогодні тобі пощастить з першої спроби.",
    "Будь добрим у код-рев'ю.",
    "Справжня продуктивність — це відпочинок.",
    "Запиши ідею, поки не втекла.",
    "Не порівнюй свій перший день з чужим десятим роком.",
    "Довга функція просить, щоб її поділили.",
    "Подивись у вікно хвилинку. Очі скажуть дякую.",
    "Ти робиш більше, ніж думаєш.",
    "Сьогодні вийде те, що вчора не виходило.",
    "Подбай про себе так, як дбаєш про прод.",
    "Не все термінове — важливе.",
    "Почни день з найскладнішого.",
    "Закінчи день записом, що вдалося.",
    "Видали одну зайву вкладку в браузері.",
    "Чайник — найкращий колега для обдумування.",
    "Кожен експерт колись був новачком.",
    "Твоя наполегливість окупиться.",
    "Сьогодні добрий день для нової гілки.",
    "Не забудь про обід.",
    "Повертайся до коду зі свіжою головою.",
    "Скажи комусь щось приємне.",
    "Шукай просте рішення першим.",
    "Чим менше залежностей, тим спокійніше сон.",
    "Логи знають більше, ніж здається.",
    "Розв'язана задача — привід для печива.",
    "Хороше питання вже наполовину відповідь.",
    "Ти не мусиш знати все. Треба знати, де шукати.",
    "Перевір, чи збережено файл.",
    "Ранкова кава смакує краще після ранкового коміту.",
    "Не працюй на голодний шлунок.",
    "Сьогодні вдалий день для прибирання на столі.",
    "Нові ідеї приходять у душі.",
    "Твоя усмішка заразна.",
    "Кожен баг — пригода з хеппі-ендом.",
    "Іноді найкращий хід — нічого не міняти.",
    "Будь терплячим до себе.",
    "Сьогодні твій код скомпілюється з першого разу.",
    "Познайомся з новим інструментом.",
    "Подякуй собі за вчорашню роботу.",
    "Тиша — теж корисна музика.",
    "Робота зачекає, а захід сонця — ні.",
    "Пий воду, а не лише каву.",
    "Не відкладай маленьке на потім.",
    "Друзі важливіші за дедлайни.",
    "Сьогодні вдалий день, щоб спитати про зарплату.",
    "Хтось думає про тебе прямо зараз.",
    "Спробуй пояснити задачу простими словами.",
    "Відпочинок — це теж частина плану.",
    "Найважче — почати. Ти вже почав.",
    "Перевір завтрашній календар.",
    "Твоє терпіння сьогодні винагородиться.",
    "Сьогодні добрий день для довгої прогулянки.",
    "Коли все горить — спершу вдих.",
    "Код, який зрозуміло читати, — подарунок колегам.",
    "Тобі вистачить часу на все важливе.",
    "Завари чай і не поспішай.",
    "Сьогодні вдалий день вимкнути сповіщення.",
    "Зроби одну справу добре, а не п'ять погано.",
    "Твої навички ростуть щодня.",
    "Маленькі кроки теж ведуть уперед.",
    "Обійми когось сьогодні.",
    "Прибери один старий TODO з коду.",
    "Слухай тіло: воно знає, коли втомилось.",
    "Сьогодні тобі всміхнеться удача.",
    "Шукай красу в простому.",
    "Завтрашній ти скаже дякую за сьогоднішній тест.",
    "Не бійся видаляти.",
    "Сьогодні вдалий день для нової звички.",
    "Будь цікавим, а не ідеальним.",
    "Кожна помилка робить тебе досвідченішим.",
    "Добре слово відкриває будь-які двері.",
    "Зроби паузу і подивись, як далеко ти зайшов.",
    "Сьогодні ти когось надихнеш.",
    "Не зберігай паролі в коді.",
    "Найкраща оптимізація — вчасно лягти спати.",
    "Сьогодні вдалий день, щоб навчити когось.",
    "Перевір, чи не забув про обіцянку.",
    "Свіже повітря — безкоштовний апгрейд мозку.",
    "Сьогодні ти розберешся в тому, що давно відкладав.",
    "Святкуй навіть маленькі перемоги.",
    "Не пиши код, коли злишся.",
    "Довіряй, але перевіряй (і тести теж).",
    "Твоя кімната заслуговує на квітку.",
    "Пам'ятай: Clawd вірить у тебе.",
    "Сьогодні вдалий день, щоб сказати «ні» зайвому.",
    "Повільно — теж швидко, якщо без помилок.",
    "Відкрий вікно і впусти трохи зими.",
    "Пиши тести так, ніби їх читатиме Санта.",
    "Сьогодні твій кавовий ліміт — одна чашка. Ну, дві.",
    "Наступне печиво — завтра. Не підглядай!",
};

int magic_answer_count() { return (int)(sizeof kMagic / sizeof kMagic[0]); }
const char *magic_answer(int i) { return kMagic[((i % magic_answer_count()) + magic_answer_count()) % magic_answer_count()]; }
int fortune_count() { return (int)(sizeof kFortune / sizeof kFortune[0]); }
const char *fortune_text(int i) { return kFortune[((i % fortune_count()) + fortune_count()) % fortune_count()]; }

std::string gen_name(bool commit, uint32_t r) {
    auto pick = [&](const char *const *v, int n) {
        const char *x = v[r % n];
        r = r * 1103515245u + 12345u;
        r ^= r >> 13;
        return std::string(x);
    };
    if (commit) {
        static const char *const pre[] = {"fix", "feat", "chore", "refactor", "wip", "docs", "test"};
        static const char *const what[] = {"полагодив те, що зламав учора", "тепер точно працює",
                                           "прибрав console.log", "додав ще один if", "магія, не чіпати",
                                           "оновив залежності (вибачте)", "перейменував усе назад",
                                           "тимчасове рішення назавжди", "виправив опечатку в опечатці",
                                           "зробив як просили", "final_final_v2", "сам не знаю, але тести зелені",
                                           "кешування кешу", "прибрав непотрібне потрібне", "додав крабика"};
        return pick(pre, 7) + ": " + pick(what, 15);
    }
    static const char *const verb[] = {"handle", "process", "get", "do", "manage", "fetch", "make", "update",
                                       "parse", "init", "try", "fix"};
    static const char *const noun[] = {"Thing", "Stuff", "Data", "Manager", "Helper", "Util", "Service",
                                       "Factory", "Wrapper", "Handler", "Item", "Object"};
    static const char *const tail[] = {"", "2", "Final", "New", "Temp", "Old", "Real", "V2", "Impl"};
    int style = r % 4;
    r = r * 1664525u + 1013904223u;
    if (style == 0) return pick(verb, 12) + "The" + pick(noun, 12) + pick(noun, 12);
    if (style == 1) {
        std::string a = pick(noun, 12), b = pick(tail, 9);
        for (auto &c : a) c = (char)tolower(c);
        for (auto &c : b) c = (char)tolower(c);
        return a + "_" + a + (b.empty() ? "" : "_" + b);
    }
    if (style == 2) {
        std::string n = pick(noun, 12);
        n[0] = (char)tolower(n[0]);
        return n + pick(noun, 12) + pick(tail, 9);
    }
    std::string v = pick(verb, 12);
    return v + "Stuff" + std::to_string(r % 9 + 1);
}

}  // namespace clawd
